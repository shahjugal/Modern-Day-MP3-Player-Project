#pragma once

#include <cstddef>
#include <functional>
#include <string>
#include <vector>

#include "common/theme/Theme.hpp"
#include "core/DisplayProfile.hpp"

typedef struct _lv_obj_t lv_obj_t;
typedef struct _lv_group_t lv_group_t;

namespace player::presentation {

struct FocusListItem {
    std::string icon;
    std::string label;
    std::string trailing;
    bool accentIcon = true;
};

// Reusable encoder-navigable vertical row list sharing Theme focus styling.
class FocusList {
public:
    using ItemCallback = std::function<void(std::size_t index)>;

    FocusList(lv_obj_t* parent, Theme& theme, lv_group_t* group);
    ~FocusList();

    FocusList(const FocusList&) = delete;
    FocusList& operator=(const FocusList&) = delete;

    void SetItems(const std::vector<FocusListItem>& items);
    void SetActivateCallback(ItemCallback cb) { onActivate_ = std::move(cb); }
    void SetFocusChangeCallback(ItemCallback cb) { onFocusChange_ = std::move(cb); }
    void ApplyProfile(const core::DisplayProfile& profile);

    std::size_t ItemCount() const { return rows_.size(); }
    std::size_t FocusedIndex() const;
    void FocusIndex(std::size_t index);
    void SetActiveIndex(std::size_t index, bool enabled);

    lv_obj_t* Root() const { return list_; }

    void HandleRowClicked(std::size_t index);
    void HandleRowFocused(std::size_t index);

private:
    struct RowRef {
        lv_obj_t* row = nullptr;
        lv_obj_t* titleLabel = nullptr;
    };

    void ApplyLayout(core::LayoutClass layout);
    RowRef CreateRow(const FocusListItem& item, std::size_t index);
    void ClearRows();

    Theme& theme_;
    lv_group_t* group_ = nullptr;
    lv_obj_t* list_ = nullptr;
    std::vector<RowRef> rows_;
    std::size_t activeIndex_ = 0;
    bool hasActive_ = false;
    core::LayoutClass layout_ = core::LayoutClass::Standard;

    ItemCallback onActivate_;
    ItemCallback onFocusChange_;
};

}  // namespace player::presentation
