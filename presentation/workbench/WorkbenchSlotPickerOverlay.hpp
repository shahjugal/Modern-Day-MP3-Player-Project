#pragma once

#include <cstddef>
#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <vector>

#include "common/components/SentinelRing.hpp"
#include "core/DisplayProfile.hpp"
#include "shell/AppRegistry.hpp"
#include "workbench/WorkbenchTheme.hpp"

typedef struct _lv_obj_t lv_obj_t;
typedef struct _lv_group_t lv_group_t;
typedef struct _lv_timer_t lv_timer_t;

namespace player::presentation {

struct SlotPickerOptions {
    HomeSlotKey slotKey = HomeSlotKey::PillWide0;
    HomeSlotSize slotSize = HomeSlotSize::PillWide;
    std::string currentProviderId;
    bool sdAvailable = true;
    const HomeTelemetrySnapshot* telemetry = nullptr;
    const uint8_t* wallpaperPixels = nullptr;
    uint16_t wallpaperW = 0U;
    uint16_t wallpaperH = 0U;
    int32_t rootPadLeft = 0;
    int32_t rootPadTop = 0;
    std::function<void(HomeSlotKey, const std::string&)> onConfirm;
    std::function<void()> onCancel;
};

// Hybrid Hold-Enter Home Slot Picker overlay:
// - QVGA & Compact -> P1: 1 live preview (100 ms cover debounce) + windowed SentinelRing list.
// - Standard & Wide -> P3: 3-card horizontal static wireframe carousel (zero JPEG decode).
class WorkbenchSlotPickerOverlay {
public:
    WorkbenchSlotPickerOverlay(lv_obj_t* root, lv_group_t* group, WorkbenchTheme& theme,
                               const AppRegistry& registry, const core::DisplayProfile& profile,
                               SlotPickerOptions opts);
    ~WorkbenchSlotPickerOverlay();

    WorkbenchSlotPickerOverlay(const WorkbenchSlotPickerOverlay&) = delete;
    WorkbenchSlotPickerOverlay& operator=(const WorkbenchSlotPickerOverlay&) = delete;

    bool IsP1Mode() const { return p1Mode_; }
    bool IsP3Mode() const { return !p1Mode_; }
    bool HasLivePreview() const { return preview_ != nullptr; }
    std::size_t CandidateCount() const { return candidates_.size(); }
    std::size_t SelectedIndex() const { return selectedIndex_; }
    std::size_t VisibleListPoolCount() const { return p1Pool_.size(); }
    std::size_t VisibleWireframeCardCount() const;
    bool HasBlurBackdrop() const { return backdrop_ != nullptr; }

    void SelectIndex(std::size_t index);
    void ConfirmSelected();
    void Sync(const HomeTelemetrySnapshot* telemetry);
    lv_obj_t* OverlayRoot() const { return overlay_; }

private:
    struct Candidate {
        std::string id;  // "none" at index 0
        std::string title;
        std::string ownerName;
        uint32_t ownerColorHex = 0x64748BU;
        bool isInteractive = false;
        bool requiresSd = false;
        SlotWireframeKind wireframe = SlotWireframeKind::Empty;
        IHomeSlotProvider* provider = nullptr;
    };

    struct P1Row {
        lv_obj_t* btn = nullptr;
        lv_obj_t* dot = nullptr;
        lv_obj_t* titleLbl = nullptr;
        lv_obj_t* tagLbl = nullptr;
    };

    struct P3Card {
        lv_obj_t* card = nullptr;
        lv_obj_t* wireBox = nullptr;
        lv_obj_t* titleLbl = nullptr;
        lv_obj_t* ownerDot = nullptr;
        lv_obj_t* ownerLbl = nullptr;
        lv_obj_t* tagLbl = nullptr;
        int role = 3;  // 0=left, 1=center, 2=right, 3=spare offscreen
    };

    void BuildBackdrop();
    void BuildHeader(lv_obj_t* parent, bool isQvga);
    void BuildP1Layout(bool isQvga);
    void BuildP3Layout();
    void BindP1List();
    void RebuildP1Preview(std::size_t index);
    void BindP3CardContent(P3Card& pc, std::size_t idx, bool focused);
    void PlaceP3CardAtRect(P3Card& pc, int32_t x, int32_t y, int32_t w, int32_t h, int32_t wireH);
    void GetP3SlotRect(int pos, int32_t& outX, int32_t& outY, int32_t& outW, int32_t& outH,
                       int32_t& outWireH) const;
    void BindP3Carousel();
    void StartP3Transition(std::size_t prevIdx, std::size_t nextIdx, int dir);
    void CancelP3Transition();
    void UpdateP3Dots();
    void BuildWireframe(lv_obj_t* box, SlotWireframeKind kind, uint32_t colorHex, bool focused);
    void CancelDebounceTimer();
    void CancelP1SwapTimer();
    static void DebounceTimerCb(lv_timer_t* timer);
    static void P1SwapTimerCb(lv_timer_t* timer);
    static void P3AnimExecCb(void* var, int32_t p);
    static void P3AnimDoneCb(lv_anim_t* anim);

    lv_obj_t* root_ = nullptr;
    lv_group_t* group_ = nullptr;
    WorkbenchTheme& theme_;
    core::DisplayProfile profile_;
    SlotPickerOptions opts_;
    // Owned copy prevents dangling stack pointers from OpenSlotPicker() / SyncFromState().
    HomeTelemetrySnapshot telemetry_{};
    bool p1Mode_ = false;
    bool hasBlur_ = false;

    std::vector<Candidate> candidates_;
    std::size_t selectedIndex_ = 0U;
    int32_t p1TopRow_ = 0;

    lv_obj_t* overlay_ = nullptr;
    lv_obj_t* hdrMetaLbl_ = nullptr;
    lv_obj_t* previewHost_ = nullptr;
    lv_obj_t* previewMetaLbl_ = nullptr;
    lv_obj_t* scrollTrack_ = nullptr;
    lv_obj_t* scrollThumb_ = nullptr;
    std::vector<P1Row> p1Pool_;
    std::unique_ptr<IHomeSlotInstance> preview_;
    lv_timer_t* debounceTimer_ = nullptr;
    lv_timer_t* p1SwapTimer_ = nullptr;
    int p1SwapDir_ = 0;

    struct P3Rect {
        int32_t x = 0;
        int32_t y = 0;
        int32_t w = 0;
        int32_t h = 0;
        int32_t wireH = 0;
    };
    P3Card p3Cards_[4]{};
    P3Rect p3From_[4]{};
    P3Rect p3To_[4]{};
    bool p3AnimActive_ = false;
    int p3AnimDir_ = 0;
    int p3AnimOrder_[4]{0, 1, 2, 3};  // card index per slot role (left, center, right, spare)
    lv_obj_t* p3Row_ = nullptr;
    lv_obj_t* dotsRow_ = nullptr;
    lv_obj_t* pageCountLbl_ = nullptr;
    SentinelRing ring_;

    struct ImageHolder;
    std::unique_ptr<ImageHolder> backdrop_;
};

}  // namespace player::presentation
