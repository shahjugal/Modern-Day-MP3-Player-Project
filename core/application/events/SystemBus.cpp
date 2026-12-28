#include "application/events/SystemBus.hpp"

namespace player::core::events {

SystemBus::ListenerHandle SystemBus::Subscribe(const EventPriority priority,
                                               const uint32_t eventMask, ListenerFn fn,
                                               void* userCtx) {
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

void SystemBus::Unsubscribe(const ListenerHandle handle) {
    if (handle == 0U) {
        return;
    }
    std::size_t foundIndex = listenerCount_;
    for (std::size_t listenerIndex = 0U; listenerIndex < listenerCount_; ++listenerIndex) {
        if (listeners_[listenerIndex].handle == handle) {
            foundIndex = listenerIndex;
            break;
        }
    }
    if (foundIndex >= listenerCount_) {
        return;
    }
    for (std::size_t shiftIndex = foundIndex + 1U; shiftIndex < listenerCount_; ++shiftIndex) {
        listeners_[shiftIndex - 1U] = listeners_[shiftIndex];
    }
    listeners_[listenerCount_ - 1U] = ListenerEntry{};
    --listenerCount_;
}

bool SystemBus::EvictNewestNonCritical() {
    std::size_t victimLogical = count_;
    for (std::size_t reverseOffset = 0U; reverseOffset < count_; ++reverseOffset) {
        const std::size_t logicalIndex = (count_ - 1U) - reverseOffset;
        const std::size_t slotIndex = (head_ + logicalIndex) % kMaxQueueDepth;
        if (queue_[slotIndex].severity != EventSeverity::Critical) {
            victimLogical = logicalIndex;
            break;
        }
    }
    if (victimLogical >= count_) {
        return false;
    }
    // Shift subsequent items left to preserve FIFO order.
    for (std::size_t shiftOffset = victimLogical; shiftOffset + 1U < count_; ++shiftOffset) {
        const std::size_t dstSlot = (head_ + shiftOffset) % kMaxQueueDepth;
        const std::size_t srcSlot = (head_ + shiftOffset + 1U) % kMaxQueueDepth;
        queue_[dstSlot] = queue_[srcSlot];
    }
    tail_ = (tail_ + kMaxQueueDepth - 1U) % kMaxQueueDepth;
    --count_;
    ++evictedCount_;
    return true;
}

bool SystemBus::TryCoalesceBatteryEvent(const SystemEvent& event) {
    if (event.kind != SystemEventKind::BatteryChanged) {
        return false;
    }
    for (std::size_t queueOffset = 0U; queueOffset < count_; ++queueOffset) {
        const std::size_t slotIndex = (head_ + queueOffset) % kMaxQueueDepth;
        if (queue_[slotIndex].kind == SystemEventKind::BatteryChanged) {
            queue_[slotIndex].data.battery.percent = event.data.battery.percent;
            queue_[slotIndex].timestampMs = event.timestampMs;
            return true;
        }
    }
    return false;
}

bool SystemBus::Publish(const SystemEvent& event) {
    if (TryCoalesceBatteryEvent(event)) {
        return true;
    }
    if (event.severity == EventSeverity::Critical) {
        if (count_ >= kMaxQueueDepth && !EvictNewestNonCritical()) {
            ++droppedCount_;
            return false;
        }
        // Push Critical event to the front so storms of Info events never starve it.
        head_ = (head_ + kMaxQueueDepth - 1U) % kMaxQueueDepth;
        queue_[head_] = event;
        ++count_;
        return true;
    }
    if (count_ >= kMaxQueueDepth) {
        ++droppedCount_;
        return false;
    }
    queue_[tail_] = event;
    tail_ = (tail_ + 1U) % kMaxQueueDepth;
    ++count_;
    return true;
}

void SystemBus::UpdateStateFromEvent(const SystemEvent& event) {
    switch (event.kind) {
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
            state_.batteryPercent = event.data.battery.percent;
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
            state_.sdReadOnly = event.data.sdStatus.readOnly;
            state_.sdFull = event.data.sdStatus.full;
            break;
        case SystemEventKind::ClockSynced:
            state_.hasWallClock = (event.data.clock.epochSecUtc > 1700000000LL);
            state_.localTzOffsetMin = event.data.clock.tzOffsetMin;
            break;
        case SystemEventKind::Input:
        case SystemEventKind::SdRemoving:
            break;
    }
}

void SystemBus::DispatchOne(const SystemEvent& event) {
    UpdateStateFromEvent(event);
    const uint32_t eventBit = EventBit(event.kind);
    // Snapshot count/entries by copy so a listener calling Unsubscribe inside callback is safe.
    const std::size_t snapshotCount = listenerCount_;
    const std::array<ListenerEntry, kMaxListeners> snapshot = listeners_;
    for (std::size_t listenerIndex = 0U; listenerIndex < snapshotCount; ++listenerIndex) {
        const ListenerEntry& entry = snapshot[listenerIndex];
        if (entry.fn != nullptr && (entry.eventMask & eventBit) != 0U &&
            entry.fn(event, entry.userCtx)) {
            return;
        }
    }
}

void SystemBus::PublishImmediate(const SystemEvent& event) {
    DispatchOne(event);
}

std::size_t SystemBus::DispatchPending() {
    std::size_t dispatchedCount = 0U;
    while (count_ > 0U) {
        const SystemEvent event = queue_[head_];
        head_ = (head_ + 1U) % kMaxQueueDepth;
        --count_;
        DispatchOne(event);
        ++dispatchedCount;
    }
    return dispatchedCount;
}

}  // namespace player::core::events
