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

    std::size_t ItemCount() const { return items_.size(); }
    std::size_t WidgetPoolCount() const { return pool_.size(); }
    std::size_t FocusedIndex() const;
    void FocusIndex(std::size_t index);
    void SetActiveIndex(std::size_t index, bool enabled);

    lv_obj_t* Root() const { return list_; }

    void HandleRowClicked(std::size_t slotOrIndex);
    void HandleRowFocused(std::size_t index);
    void HandleSentinelFocus(int direction);
    void HandleSentinelActivate();

private:
    struct RowRef {
        lv_obj_t* row = nullptr;
        lv_obj_t* iconLabel = nullptr;
        lv_obj_t* titleLabel = nullptr;
        lv_obj_t* trailingLabel = nullptr;
        int32_t boundLogicalRow = -1;
    };

    void ApplyLayout(core::LayoutClass layout);
    RowRef CreateRow(const FocusListItem& item, std::size_t index);
    void BindPoolWindow();
    void ClearRows();

    Theme& theme_;
    lv_group_t* group_ = nullptr;
    lv_obj_t* list_ = nullptr;
    std::vector<FocusListItem> items_;
    std::vector<RowRef> pool_;
    lv_obj_t* prevSentinel_ = nullptr;
    lv_obj_t* anchorSentinel_ = nullptr;
    lv_obj_t* nextSentinel_ = nullptr;
    bool windowed_ = false;
    bool suppressSentinel_ = false;
    bool poolHasFocus_ = false;
    int32_t selectedRow_ = 0;
    int32_t topRow_ = 0;
    std::size_t activeIndex_ = 0;
    bool hasActive_ = false;
    core::LayoutClass layout_ = core::LayoutClass::Standard;

    ItemCallback onActivate_;
    ItemCallback onFocusChange_;
};

}  // namespace player::presentation
