#include "application/events/SystemBus.hpp"

namespace player::core::events {

SystemBus::ListenerHandle SystemBus::Subscribe(EventPriority priority, uint32_t eventMask,
                                               ListenerFn fn, void* userCtx) {
    if (fn == nullptr || eventMask == 0U || listenerCount_ >= kMaxListeners) {
        return 0U;
    }
    const ListenerHandle handle = nextHandle_++;
    if (nextHandle_ == 0U) {
        nextHandle_ = 1U;
    }
    // Keep table sorted by ascending EventPriority (Safety -> Service -> Ui), preserving
    // registration order within each priority tier.
    std::size_t insertPos = listenerCount_;
    while (insertPos > 0U &&
           static_cast<uint8_t>(listeners_[insertPos - 1U].priority) >
               static_cast<uint8_t>(priority)) {
        listeners_[insertPos] = listeners_[insertPos - 1U];
        --insertPos;
    }
    listeners_[insertPos] = ListenerEntry{handle, priority, eventMask, fn, userCtx};
    ++listenerCount_;
    return handle;
}

void SystemBus::Unsubscribe(ListenerHandle handle) {
    if (handle == 0U) {
        return;
    }
    for (std::size_t i = 0U; i < listenerCount_; ++i) {
        if (listeners_[i].handle == handle) {
            for (std::size_t j = i + 1U; j < listenerCount_; ++j) {
                listeners_[j - 1U] = listeners_[j];
            }
            listeners_[listenerCount_ - 1U] = ListenerEntry{};
            --listenerCount_;
            return;
        }
    }
}

bool SystemBus::EvictNewestNonCritical() {
    for (std::size_t rev = 0U; rev < count_; ++rev) {
        const std::size_t logical = (count_ - 1U) - rev;
        const std::size_t idx = (head_ + logical) % kMaxQueueDepth;
        if (queue_[idx].severity != EventSeverity::Critical) {
            // Shift subsequent items left to preserve FIFO order.
            for (std::size_t k = logical; k + 1U < count_; ++k) {
                const std::size_t dst = (head_ + k) % kMaxQueueDepth;
                const std::size_t src = (head_ + k + 1U) % kMaxQueueDepth;
                queue_[dst] = queue_[src];
            }
            tail_ = (tail_ + kMaxQueueDepth - 1U) % kMaxQueueDepth;
            --count_;
            ++evictedCount_;
            return true;
        }
    }
    return false;
}

bool SystemBus::Publish(const SystemEvent& ev) {
    if (ev.kind == SystemEventKind::BatteryChanged) {
        for (std::size_t n = 0U; n < count_; ++n) {
            const std::size_t idx = (head_ + n) % kMaxQueueDepth;
            if (queue_[idx].kind == SystemEventKind::BatteryChanged) {
                queue_[idx].data.battery.percent = ev.data.battery.percent;
                queue_[idx].timestampMs = ev.timestampMs;
                return true;
            }
        }
    }
    if (ev.severity == EventSeverity::Critical) {
        if (count_ >= kMaxQueueDepth && !EvictNewestNonCritical()) {
            ++droppedCount_;
            return false;
        }
        // Push Critical event to the front so storms of Info events never starve it.
        head_ = (head_ + kMaxQueueDepth - 1U) % kMaxQueueDepth;
        queue_[head_] = ev;
        ++count_;
        return true;
    }
    if (count_ >= kMaxQueueDepth) {
        ++droppedCount_;
        return false;
    }
    queue_[tail_] = ev;
    tail_ = (tail_ + 1U) % kMaxQueueDepth;
    ++count_;
    return true;
}

void SystemBus::UpdateStateFromEvent(const SystemEvent& ev) {
    switch (ev.kind) {
        case SystemEventKind::HeadphonesInserted:
            state_.headphonesConnected = true;
            break;
        case SystemEventKind::HeadphonesRemoved:
            state_.headphonesConnected = false;
            break;
        case SystemEventKind::ChargingStarted:
            state_.charging = true;
            break;
        case SystemEventKind::ChargingStopped:
            state_.charging = false;
            break;
        case SystemEventKind::BatteryChanged:
        case SystemEventKind::LowBattery:
            state_.batteryPercent = ev.data.battery.percent;
            break;
        case SystemEventKind::SdInserted:
            state_.sdMounted = true;
            break;
        case SystemEventKind::SdRemoved:
            state_.sdMounted = false;
            state_.sdReadOnly = false;
            state_.sdFull = false;
            break;
        case SystemEventKind::SdStatusChanged:
            state_.sdReadOnly = ev.data.sdStatus.readOnly;
            state_.sdFull = ev.data.sdStatus.full;
            break;
        case SystemEventKind::ClockSynced:
            state_.hasWallClock = (ev.data.clock.epochSecUtc > 1700000000LL);
            state_.localTzOffsetMin = ev.data.clock.tzOffsetMin;
            break;
        case SystemEventKind::Input:
        case SystemEventKind::SdRemoving:
            break;
    }
}

void SystemBus::DispatchOne(const SystemEvent& ev) {
    UpdateStateFromEvent(ev);
    const uint32_t bit = EventBit(ev.kind);
    // Snapshot count/entries by copy so a listener calling Unsubscribe inside callback is safe.
    const std::size_t n = listenerCount_;
    std::array<ListenerEntry, kMaxListeners> snapshot = listeners_;
    for (std::size_t i = 0U; i < n; ++i) {
        if (snapshot[i].fn != nullptr && (snapshot[i].eventMask & bit) != 0U &&
            snapshot[i].fn(ev, snapshot[i].userCtx)) {
            return;
        }
    }
}

void SystemBus::PublishImmediate(const SystemEvent& ev) {
    DispatchOne(ev);
}

std::size_t SystemBus::DispatchPending() {
    std::size_t dispatched = 0U;
    while (count_ > 0U) {
        const SystemEvent ev = queue_[head_];
        head_ = (head_ + 1U) % kMaxQueueDepth;
        --count_;
        DispatchOne(ev);
        ++dispatched;
    }
    return dispatched;
}

}  // namespace player::core::events
