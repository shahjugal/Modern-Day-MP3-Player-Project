#pragma once

#include <array>
#include <cstddef>
#include <cstdint>

#include "application/events/SystemEvent.hpp"

namespace player::core::events {

// Zero-heap, priority-ordered pub/sub bus with bitmask topic filtering, severity-based FIFO
// preemption for Critical events, and a retained SystemStateSnapshot (zbus style).
// All DispatchPending() calls run on the UI thread to keep LVGL single-threaded and race-free.
class SystemBus {
public:
    static constexpr std::size_t kMaxListeners = 24U;
    static constexpr std::size_t kMaxQueueDepth = 32U;

    using ListenerHandle = uint32_t;
    // Return true to veto/consume the event (stops lower-priority listeners for this event).
    using ListenerFn = bool (*)(const SystemEvent& ev, void* userCtx);

    ListenerHandle Subscribe(EventPriority priority, uint32_t eventMask, ListenerFn fn,
                             void* userCtx);
    ListenerHandle Subscribe(EventPriority priority, ListenerFn fn, void* userCtx) {
        return Subscribe(priority, kEventMaskAll, fn, userCtx);
    }
    void Unsubscribe(ListenerHandle handle);

    // Enqueues an event (coalescing pending BatteryChanged entries).
    // Critical events are pushed to the front and evict the newest non-Critical entry when full.
    bool Publish(const SystemEvent& ev);

    // Immediately updates retained state and invokes matching listeners synchronously (for ordered
    // two-phase teardown like SdRemoving -> Unmount -> SdRemoved).
    void PublishImmediate(const SystemEvent& ev);

    // Drains queued events in FIFO order, returning how many events were dispatched.
    std::size_t DispatchPending();

    const SystemStateSnapshot& State() const { return state_; }
    void SeedState(const SystemStateSnapshot& initial) { state_ = initial; }
    void SetDisplayAwake(bool awake) { state_.displayAwake = awake; }
    uint32_t DroppedEventCount() const { return droppedCount_; }
    uint32_t EvictedEventCount() const { return evictedCount_; }
    std::size_t PendingCount() const { return count_; }
    std::size_t ListenerCount() const { return listenerCount_; }

private:
    struct ListenerEntry {
        ListenerHandle handle = 0U;
        EventPriority priority = EventPriority::Ui;
        uint32_t eventMask = kEventMaskAll;
        ListenerFn fn = nullptr;
        void* userCtx = nullptr;
    };

    void UpdateStateFromEvent(const SystemEvent& event);
    void DispatchOne(const SystemEvent& event);
    bool TryCoalesceBatteryEvent(const SystemEvent& event);
    bool EvictNewestNonCritical();

    std::array<ListenerEntry, kMaxListeners> listeners_{};
    std::size_t listenerCount_ = 0U;
    ListenerHandle nextHandle_ = 1U;

    std::array<SystemEvent, kMaxQueueDepth> queue_{};
    std::size_t head_ = 0U;
    std::size_t tail_ = 0U;
    std::size_t count_ = 0U;
    uint32_t droppedCount_ = 0U;
    uint32_t evictedCount_ = 0U;

    SystemStateSnapshot state_{};
};

}  // namespace player::core::events
