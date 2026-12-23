#pragma once

#include <cstddef>
#include <utility>
#include <vector>

namespace player::presentation {

template <typename ScreenHandle>
struct StackEntry {
    ScreenHandle screen;
    std::size_t savedFocusIndex = 0;
};

// Pure non-LVGL stack managing screen depth and per-screen focus restoration.
template <typename ScreenHandle>
class NavigationStack {
public:
    bool Empty() const { return entries_.empty(); }
    std::size_t Depth() const { return entries_.size(); }
    bool CanPop() const { return entries_.size() > 1; }

    StackEntry<ScreenHandle>* Top() { return entries_.empty() ? nullptr : &entries_.back(); }
    const StackEntry<ScreenHandle>* Top() const {
        return entries_.empty() ? nullptr : &entries_.back();
    }
    const StackEntry<ScreenHandle>* Parent() const {
        return entries_.size() >= 2 ? &entries_[entries_.size() - 2] : nullptr;
    }

    void Push(ScreenHandle screen, std::size_t currentFocusToSave = 0) {
        if (!entries_.empty()) {
            entries_.back().savedFocusIndex = currentFocusToSave;
        }
        entries_.push_back(StackEntry<ScreenHandle>{std::move(screen), 0});
    }

    bool Pop(StackEntry<ScreenHandle>& outRemoved) {
        if (!CanPop()) {
            return false;
        }
        outRemoved = std::move(entries_.back());
        entries_.pop_back();
        return true;
    }

    std::vector<StackEntry<ScreenHandle>> PopToRoot() {
        std::vector<StackEntry<ScreenHandle>> removed;
        while (entries_.size() > 1) {
            removed.push_back(std::move(entries_.back()));
            entries_.pop_back();
        }
        return removed;
    }

    void Clear() { entries_.clear(); }

private:
    std::vector<StackEntry<ScreenHandle>> entries_;
};

}  // namespace player::presentation
