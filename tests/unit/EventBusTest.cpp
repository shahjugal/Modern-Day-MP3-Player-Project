#include <gtest/gtest.h>

#include <string>
#include <vector>

#include "application/events/HardwareEventTranslator.hpp"
#include "application/events/SystemBus.hpp"

namespace {

using namespace player::core::events;
using player::platform::InputEvent;

struct Recorder {
    std::vector<SystemEvent> events;
    std::vector<std::string> order;
    bool vetoInputs = false;
    bool* sdUnmountedFlag = nullptr;
    SystemBus* bus = nullptr;
};

bool SafetyListener(const SystemEvent& ev, void* ctx) {
    auto* rec = static_cast<Recorder*>(ctx);
    rec->order.push_back(std::string("Safety:") + ToString(ev.kind));
    if (ev.kind == SystemEventKind::Input && rec->vetoInputs) {
        return true;
    }
    if (ev.kind == SystemEventKind::SdRemoving && rec->sdUnmountedFlag != nullptr) {
        EXPECT_FALSE(*rec->sdUnmountedFlag) << "Safety must run before Unmount()";
    }
    return false;
}

bool ServiceListener(const SystemEvent& ev, void* ctx) {
    auto* rec = static_cast<Recorder*>(ctx);
    rec->order.push_back(std::string("Service:") + ToString(ev.kind));
    rec->events.push_back(ev);
    return false;
}

bool UiListener(const SystemEvent& ev, void* ctx) {
    auto* rec = static_cast<Recorder*>(ctx);
    rec->order.push_back(std::string("Ui:") + ToString(ev.kind));
    if (ev.kind == SystemEventKind::SdRemoved && rec->sdUnmountedFlag != nullptr) {
        EXPECT_TRUE(*rec->sdUnmountedFlag) << "Ui must see SdRemoved after Unmount()";
    }
    return false;
}

TEST(EventBusTest, ButtonBounceProducesSingleShortPress) {
    HardwareEventTranslator tx;
    SystemBus bus;
    Recorder rec;
    bus.Subscribe(EventPriority::Service, kEventMaskInput, &ServiceListener, &rec);

    tx.Ingest({RawHwSource::BtnSelect, 1, 0, 0, 100}, bus);
    tx.Tick(110, bus);
    tx.Ingest({RawHwSource::BtnSelect, 0, 0, 0, 112}, bus);
    tx.Ingest({RawHwSource::BtnSelect, 1, 0, 0, 115}, bus);
    tx.Tick(134, bus);
    EXPECT_EQ(bus.DispatchPending(), 0U);

    tx.Tick(140, bus);  // Stable pressed past 20 ms debounce
    tx.Ingest({RawHwSource::BtnSelect, 0, 0, 0, 200}, bus);
    tx.Tick(219, bus);
    EXPECT_EQ(bus.DispatchPending(), 0U);

    tx.Tick(221, bus);  // Stable release
    EXPECT_EQ(bus.DispatchPending(), 1U);
    ASSERT_EQ(rec.events.size(), 1U);
    EXPECT_EQ(rec.events[0].kind, SystemEventKind::Input);
    EXPECT_EQ(rec.events[0].data.input.event, InputEvent::Select);
}

TEST(EventBusTest, LongPressSuppressesShortPressOnRelease) {
    HardwareEventTranslator tx;
    SystemBus bus;
    Recorder rec;
    tx.SetLongPressThresholdMs(600U);
    bus.Subscribe(EventPriority::Service, kEventMaskInput, &ServiceListener, &rec);

    tx.Ingest({RawHwSource::BtnBack, 1, 0, 0, 10}, bus);
    tx.Tick(35, bus);
    tx.Tick(634, bus);
    EXPECT_EQ(bus.DispatchPending(), 0U);

    tx.Tick(635, bus);
    EXPECT_EQ(bus.DispatchPending(), 1U);
    tx.Ingest({RawHwSource::BtnBack, 0, 0, 0, 700}, bus);
    tx.Tick(725, bus);
    EXPECT_EQ(bus.DispatchPending(), 0U);

    ASSERT_EQ(rec.events.size(), 1U);
    EXPECT_EQ(rec.events[0].data.input.event, InputEvent::BackLong);
}

TEST(EventBusTest, PowerHeldAtBootIgnoredUntilFirstRelease) {
    HardwareEventTranslator tx;
    SystemBus bus;
    Recorder rec;
    tx.SeedPowerHeldAtBoot(true);
    bus.Subscribe(EventPriority::Service, kEventMaskInput, &ServiceListener, &rec);

    tx.Tick(1000, bus);
    EXPECT_EQ(bus.DispatchPending(), 0U);
    tx.Ingest({RawHwSource::BtnPower, 0, 0, 0, 1100}, bus);
    tx.Tick(1130, bus);
    EXPECT_EQ(bus.DispatchPending(), 0U);

    tx.Ingest({RawHwSource::BtnPower, 1, 0, 0, 1200}, bus);
    tx.Tick(1230, bus);
    tx.Ingest({RawHwSource::BtnPower, 0, 0, 0, 1300}, bus);
    tx.Tick(1330, bus);
    EXPECT_EQ(bus.DispatchPending(), 1U);
    ASSERT_EQ(rec.events.size(), 1U);
    EXPECT_EQ(rec.events[0].data.input.event, InputEvent::PowerShort);
}

TEST(EventBusTest, RotaryDeltaAccumulatesIntoDetentSteps) {
    HardwareEventTranslator tx;
    SystemBus bus;
    Recorder rec;
    tx.SetRotaryCountsPerStep(2);
    bus.Subscribe(EventPriority::Service, kEventMaskInput, &ServiceListener, &rec);

    tx.Ingest({RawHwSource::RotaryDelta, 1, 0, 0, 10}, bus);
    EXPECT_EQ(bus.DispatchPending(), 0U);
    tx.Ingest({RawHwSource::RotaryDelta, 4, 0, 0, 11}, bus);
    EXPECT_EQ(bus.DispatchPending(), 2U);
    tx.Ingest({RawHwSource::RotaryDelta, -3, 0, 0, 12}, bus);
    EXPECT_EQ(bus.DispatchPending(), 1U);

    ASSERT_EQ(rec.events.size(), 3U);
    EXPECT_EQ(rec.events[0].data.input.event, InputEvent::RotateCW);
    EXPECT_EQ(rec.events[1].data.input.event, InputEvent::RotateCW);
    EXPECT_EQ(rec.events[2].data.input.event, InputEvent::RotateCCW);
}

TEST(EventBusTest, BatteryCoalescesAndFiresSingleLowBatteryEdgeWithSeverity) {
    HardwareEventTranslator tx;
    SystemBus bus;
    Recorder rec;
    tx.SeedDetectStates(true, false, false, 20U);
    bus.Subscribe(EventPriority::Service, kEventMaskPower, &ServiceListener, &rec);

    tx.Ingest({RawHwSource::BatteryPercent, 18, 0, 0, 100}, bus);
    tx.Ingest({RawHwSource::BatteryPercent, 15, 0, 0, 101}, bus);
    tx.Tick(102, bus);
    EXPECT_EQ(bus.DispatchPending(), 2U);
    EXPECT_EQ(rec.events[1].kind, SystemEventKind::LowBattery);
    EXPECT_EQ(rec.events[1].severity, EventSeverity::Warning);

    // Further drop while still low must not re-fire LowBattery.
    tx.Ingest({RawHwSource::BatteryPercent, 14, 0, 0, 200}, bus);
    tx.Tick(201, bus);
    EXPECT_EQ(bus.DispatchPending(), 1U);
    EXPECT_EQ(rec.events.back().kind, SystemEventKind::BatteryChanged);
    EXPECT_EQ(rec.events.back().data.battery.percent, 14U);

    // Charging resets latch; unplugging and dropping to <=5% fires Critical LowBattery.
    tx.Ingest({RawHwSource::ChargeDetect, 1, 0, 0, 300}, bus);
    tx.Tick(460, bus);
    tx.Ingest({RawHwSource::ChargeDetect, 0, 0, 0, 500}, bus);
    tx.Tick(660, bus);
    tx.Ingest({RawHwSource::BatteryPercent, 5, 0, 0, 700}, bus);
    tx.Tick(701, bus);
    EXPECT_EQ(bus.DispatchPending(), 4U);
    // Critical LowBattery preempts queue ahead of Info events.
    bool sawCriticalLow = false;
    for (const auto& e : rec.events) {
        if (e.kind == SystemEventKind::LowBattery && e.data.battery.percent == 5U) {
            EXPECT_EQ(e.severity, EventSeverity::Critical);
            sawCriticalLow = true;
        }
    }
    EXPECT_TRUE(sawCriticalLow);
}

TEST(EventBusTest, TwoPhaseSdRemovalOrdersSafetyBeforeUnmountAndUiAfter) {
    SystemBus bus;
    bool unmounted = false;
    Recorder rec;
    rec.sdUnmountedFlag = &unmounted;
    rec.bus = &bus;

    SystemStateSnapshot init{};
    init.sdMounted = true;
    bus.SeedState(init);

    bus.Subscribe(EventPriority::Ui, kEventMaskSd, &UiListener, &rec);
    bus.Subscribe(EventPriority::Service, kEventMaskSd, &ServiceListener, &rec);
    bus.Subscribe(EventPriority::Safety, kEventMaskSd, &SafetyListener, &rec);

    bus.PublishImmediate(SystemEvent::MakeSimple(SystemEventKind::SdRemoving,
                                                 EventSeverity::Critical));
    unmounted = true;
    bus.PublishImmediate(SystemEvent::MakeSimple(SystemEventKind::SdRemoved));

    ASSERT_EQ(rec.order.size(), 6U);
    EXPECT_EQ(rec.order[0], "Safety:SdRemoving");
    EXPECT_EQ(rec.order[1], "Service:SdRemoving");
    EXPECT_EQ(rec.order[2], "Ui:SdRemoving");
    EXPECT_EQ(rec.order[3], "Safety:SdRemoved");
    EXPECT_EQ(rec.order[4], "Service:SdRemoved");
    EXPECT_EQ(rec.order[5], "Ui:SdRemoved");
    EXPECT_FALSE(bus.State().sdMounted);
}

TEST(EventBusTest, RetainedStateSnapshotAndTypedPayloadsWorkCleanly) {
    SystemBus bus;
    bus.Publish(SystemEvent::MakeSimple(SystemEventKind::HeadphonesInserted));
    bus.Publish(SystemEvent::MakeSimple(SystemEventKind::ChargingStarted));
    bus.Publish(SystemEvent::MakeSimple(SystemEventKind::SdInserted));
    bus.Publish(SystemEvent::MakeSdStatus(/*readOnly=*/true, /*full=*/true));
    bus.Publish(SystemEvent::MakeClockSync(1766910000LL, 330));
    bus.DispatchPending();

    const SystemStateSnapshot& st = bus.State();
    EXPECT_TRUE(st.headphonesConnected);
    EXPECT_TRUE(st.charging);
    EXPECT_TRUE(st.sdMounted);
    EXPECT_TRUE(st.sdReadOnly);
    EXPECT_TRUE(st.sdFull);
    EXPECT_TRUE(st.hasWallClock);
    EXPECT_EQ(st.localTzOffsetMin, 330);
}

TEST(EventBusTest, TopicBitmaskFiltersUnrelatedEvents) {
    SystemBus bus;
    Recorder sdOnly;
    Recorder hpOnly;
    bus.Subscribe(EventPriority::Service, kEventMaskSd, &ServiceListener, &sdOnly);
    bus.Subscribe(EventPriority::Service, kEventMaskHeadphones, &ServiceListener, &hpOnly);

    bus.Publish(SystemEvent::MakeInput(InputEvent::VolUp));
    bus.Publish(SystemEvent::MakeSimple(SystemEventKind::SdInserted));
    bus.Publish(SystemEvent::MakeSimple(SystemEventKind::HeadphonesInserted));
    bus.DispatchPending();

    ASSERT_EQ(sdOnly.events.size(), 1U);
    EXPECT_EQ(sdOnly.events[0].kind, SystemEventKind::SdInserted);
    ASSERT_EQ(hpOnly.events.size(), 1U);
    EXPECT_EQ(hpOnly.events[0].kind, SystemEventKind::HeadphonesInserted);
}

TEST(EventBusTest, SafetyVetoStopsLowerPriorityInputListeners) {
    SystemBus bus;
    Recorder rec;
    rec.vetoInputs = true;
    bus.Subscribe(EventPriority::Safety, kEventMaskInput, &SafetyListener, &rec);
    bus.Subscribe(EventPriority::Service, kEventMaskInput, &ServiceListener, &rec);
    bus.Subscribe(EventPriority::Ui, kEventMaskInput, &UiListener, &rec);

    bus.Publish(SystemEvent::MakeInput(InputEvent::VolUp));
    EXPECT_EQ(bus.DispatchPending(), 1U);
    ASSERT_EQ(rec.order.size(), 1U);
    EXPECT_EQ(rec.order[0], "Safety:Input");
    EXPECT_TRUE(rec.events.empty());
}

TEST(EventBusTest, CriticalEventPreemptsFullQueueByEvictingNonCritical) {
    SystemBus bus;
    Recorder rec;
    bus.Subscribe(EventPriority::Service, kEventMaskAll, &ServiceListener, &rec);

    for (std::size_t i = 0U; i < SystemBus::kMaxQueueDepth; ++i) {
        EXPECT_TRUE(bus.Publish(SystemEvent::MakeInput(InputEvent::RotateCW)));
    }
    EXPECT_FALSE(bus.Publish(SystemEvent::MakeInput(InputEvent::RotateCW)));
    EXPECT_EQ(bus.DroppedEventCount(), 1U);

    // Critical SdRemoving evicts one Info entry and lands at the very front.
    EXPECT_TRUE(bus.Publish(
        SystemEvent::MakeSimple(SystemEventKind::SdRemoving, EventSeverity::Critical)));
    EXPECT_EQ(bus.EvictedEventCount(), 1U);
    EXPECT_EQ(bus.PendingCount(), SystemBus::kMaxQueueDepth);

    EXPECT_EQ(bus.DispatchPending(), SystemBus::kMaxQueueDepth);
    ASSERT_FALSE(rec.events.empty());
    EXPECT_EQ(rec.events[0].kind, SystemEventKind::SdRemoving);
    EXPECT_EQ(rec.events[0].severity, EventSeverity::Critical);

    // Multiple queued BatteryChanged events coalesce into one slot.
    EXPECT_TRUE(bus.Publish(SystemEvent::MakeBattery(SystemEventKind::BatteryChanged, 90U)));
    EXPECT_TRUE(bus.Publish(SystemEvent::MakeBattery(SystemEventKind::BatteryChanged, 70U)));
    EXPECT_EQ(bus.PendingCount(), 1U);
    EXPECT_EQ(bus.DispatchPending(), 1U);
    EXPECT_EQ(bus.State().batteryPercent, 70U);
}

TEST(EventBusTest, SubscribeRejectsZeroMask) {
    SystemBus bus;
    Recorder rec;
    EXPECT_EQ(bus.Subscribe(EventPriority::Ui, 0U, &UiListener, &rec), 0U);
    EXPECT_EQ(bus.ListenerCount(), 0U);
}

}  // namespace
