#pragma once

#include <lvgl.h>

#include <cstdint>
#include <functional>
#include <vector>

#include "apps/WorkoutAppModule.hpp"
#include "apps/WorkoutSlotUiHelpers.hpp"

namespace player::presentation::workout_slot {

class WorkoutLivePillInstance final : public IHomeSlotInstance {
public:
    enum class Mode : uint8_t { Idle, Active, Rest };

    WorkoutLivePillInstance(lv_obj_t* parent, WorkbenchTheme& theme,
                            const SettingsViewState& settings,
                            const std::function<int16_t()>& getLocalTzOffset,
                            core::WorkoutService* svc, WorkoutModuleCallbacks& callbacks,
                            HomeSlotSize size, const HomeSlotRenderContext& ctx);
    ~WorkoutLivePillInstance() override;

    void Sync(const HomeTelemetrySnapshot*) override;
    lv_obj_t* RootObject() const override { return root_; }
    const std::vector<lv_obj_t*>& Controls() const override;
    uint32_t ControlsVersion() const override { return controlsVersion_; }
    void SetAllControlsClickable(bool clickable) override;

private:
    int16_t EffectiveTzOffsetMin() const;
    uint16_t CurrentRestStep() const;
    Mode ComputeMode() const;
    void ApplyMode(Mode next, bool force);

    WorkbenchTheme& theme_;
    const SettingsViewState& settings_;
    std::function<int16_t()> getLocalTzOffset_;
    core::WorkoutService* svc_ = nullptr;
    WorkoutModuleCallbacks& callbacks_;
    HomeSlotSize size_;
    core::DisplayProfile profile_;
    bool previewMode_ = false;
    bool controlsInteractive_ = false;
    Mode mode_ = Mode::Idle;
    uint32_t controlsVersion_ = 1U;
    uint16_t lastStep_ = 0U;
    bool lastPaused_ = false;
    std::size_t lastChipsSig_ = 0U;
    uint32_t lastCalSig_ = 0xFFFFFFFFU;

    lv_obj_t* root_ = nullptr;
    lv_obj_t* restRow_ = nullptr;
    lv_obj_t* activeRow_ = nullptr;
    lv_obj_t* idleRow_ = nullptr;
    lv_obj_t* restTimeLbl_ = nullptr;
    lv_obj_t* restExLbl_ = nullptr;
    lv_obj_t* restHeroElapsed_ = nullptr;
    lv_obj_t* restSetBadgeLbl_ = nullptr;
    lv_obj_t* restMinusLbl_ = nullptr;
    lv_obj_t* restPlusLbl_ = nullptr;
    lv_obj_t* restArc_ = nullptr;
    lv_obj_t* activeElapsedLbl_ = nullptr;
    lv_obj_t* activeExLbl_ = nullptr;
    lv_obj_t* activeSubLbl_ = nullptr;
    lv_obj_t* heroPrLbl_ = nullptr;
    lv_obj_t* heroSetChipsHost_ = nullptr;
    lv_obj_t* pillPauseImg_ = nullptr;
    lv_obj_t* heroPauseImg_ = nullptr;
    lv_obj_t* idleStreakLbl_ = nullptr;
    lv_obj_t* heroStreakLbl_ = nullptr;
    lv_obj_t* heroCalHost_ = nullptr;
    lv_obj_t* heroWeekLbl_ = nullptr;
    lv_obj_t* heroLastLbl_ = nullptr;

    std::vector<lv_obj_t*> restControls_;
    std::vector<lv_obj_t*> activeControls_;
    std::vector<lv_obj_t*> idleControls_;
    std::vector<PillActionBinding*> bindings_;
};

}  // namespace player::presentation::workout_slot
