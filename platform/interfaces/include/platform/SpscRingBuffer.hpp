#pragma once

#include <algorithm>
#include <atomic>
#include <cstddef>
#include <vector>

namespace player::platform {

// Fixed-capacity lock-free single-producer single-consumer ring buffer.
// Allocates once on construction; Read/Write perform zero locks and zero heap allocations.
template <typename T>
class SpscRingBuffer {
public:
    explicit SpscRingBuffer(std::size_t capacity)
        : buffer_(capacity == static_cast<std::size_t>(-1) ? 1U : capacity + 1U),
          capacity_(capacity == static_cast<std::size_t>(-1) ? 1U : capacity + 1U) {}

    std::size_t Capacity() const { return capacity_ > 0U ? capacity_ - 1U : 0U; }

    bool Empty() const {
        return head_.load(std::memory_order_acquire) == tail_.load(std::memory_order_acquire);
    }

    // Note: SPSC-only observers. Accurate only when called by the respective single side
    // (or externally synchronized); Writable() clamps to prevent unsigned underflow.
    std::size_t Readable() const {
        const std::size_t head = head_.load(std::memory_order_acquire);
        const std::size_t tail = tail_.load(std::memory_order_acquire);
        return (head >= tail) ? (head - tail) : (capacity_ - tail + head);
    }

    std::size_t Writable() const {
        const std::size_t cap = Capacity();
        return cap - std::min(Readable(), cap);
    }

    std::size_t Write(const T* data, std::size_t count) {
        if (data == nullptr || count == 0U || capacity_ <= 1U) {
            return 0U;
        }
        const std::size_t head = head_.load(std::memory_order_relaxed);
        const std::size_t tail = tail_.load(std::memory_order_acquire);
        const std::size_t used = (head >= tail) ? (head - tail) : (capacity_ - tail + head);
        const std::size_t to_write = std::min(count, Capacity() - used);
        if (to_write == 0U) {
            return 0U;
        }

        const std::size_t first = std::min(to_write, capacity_ - head);
        std::copy_n(data, first, buffer_.data() + head);
        if (to_write > first) {
            std::copy_n(data + first, to_write - first, buffer_.data());
        }
        const std::size_t next_head = (head + to_write) % capacity_;
        head_.store(next_head, std::memory_order_release);
        return to_write;
    }

    std::size_t Read(T* out, std::size_t count) {
        if (out == nullptr || count == 0U || capacity_ <= 1U) {
            return 0U;
        }
        const std::size_t tail = tail_.load(std::memory_order_relaxed);
        const std::size_t head = head_.load(std::memory_order_acquire);
        const std::size_t avail = (head >= tail) ? (head - tail) : (capacity_ - tail + head);
        const std::size_t to_read = std::min(count, avail);
        if (to_read == 0U) {
            return 0U;
        }

        const std::size_t first = std::min(to_read, capacity_ - tail);
        std::copy_n(buffer_.data() + tail, first, out);
        if (to_read > first) {
            std::copy_n(buffer_.data(), to_read - first, out + first);
        }
        const std::size_t next_tail = (tail + to_read) % capacity_;
        tail_.store(next_tail, std::memory_order_release);
        return to_read;
    }

    // Call only when producer and consumer are quiescent (e.g., audio device locked/paused).
    void Reset() {
        head_.store(0U, std::memory_order_release);
        tail_.store(0U, std::memory_order_release);
    }

private:
    std::vector<T> buffer_;
    std::size_t capacity_ = 1U;
    std::atomic<std::size_t> head_{0U};
    std::atomic<std::size_t> tail_{0U};
};

}  // namespace player::platform
