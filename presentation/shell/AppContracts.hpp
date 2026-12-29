#pragma once

#include <cstddef>
#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <vector>

#include "common/navigation/IScreen.hpp"
#include "core/App.hpp"
#include "core/DisplayProfile.hpp"
#include "domain/settings/UserSettings.hpp"

typedef struct _lv_obj_t lv_obj_t;
typedef struct _lv_group_t lv_group_t;

namespace player::presentation {

struct IAppHost;

struct AppBadgeColors {
    static constexpr uint32_t kMusic = 0xFF375FU;
    static constexpr uint32_t kWorkout = 0x30D158U;
    static constexpr uint32_t kSettings = 0x0A84FFU;
    static constexpr uint32_t kSystem = 0x0A84FFU;
};

enum class HomeSlotSize : uint8_t {
    PillSmall = 0,     // Wide bottom-left chip (info or micro-action)
    PillWide = 1,      // QVGA / Compact / Standard bottom capsule bar
    WidgetMedium = 2,  // Backend-reserved medium card (not mounted on Wide yet)
    WidgetLarge = 3,   // Wide 300px right-hand hero card
};

constexpr uint8_t SlotSizeBit(HomeSlotSize s) {
    return static_cast<uint8_t>(1U << static_cast<uint8_t>(s));
}

enum class HomeSlotKey : uint8_t {
    PillWide0 = 0,
    WidgetLarge0 = 1,
    WidgetMedium0 = 2,  // Backend-reserved
    PillSmall0 = 3,
    PillSmall1 = 4,
};

struct HomeSlotDef {
    HomeSlotKey key = HomeSlotKey::PillWide0;
    HomeSlotSize size = HomeSlotSize::PillWide;
    const char* displayTitle = "";
};

struct HomeSlotPlan {
    uint8_t count = 0;
    HomeSlotDef slots[4]{};

    static constexpr HomeSlotPlan ForLayout(core::LayoutClass layout) {
        HomeSlotPlan plan{};
        switch (layout) {
            case core::LayoutClass::Qvga:
            case core::LayoutClass::Compact:
            case core::LayoutClass::Standard:
                plan.count = 1U;
                plan.slots[0] = {HomeSlotKey::PillWide0, HomeSlotSize::PillWide, "Bottom Slot"};
                return plan;
            case core::LayoutClass::Wide:
                plan.count = 4U;
                plan.slots[0] = {HomeSlotKey::PillSmall0, HomeSlotSize::PillSmall, "Left Pill 1"};
                plan.slots[1] = {HomeSlotKey::PillSmall1, HomeSlotSize::PillSmall, "Left Pill 2"};
                plan.slots[2] = {HomeSlotKey::WidgetLarge0, HomeSlotSize::WidgetLarge, "Hero Slot"};
                plan.slots[3] = {HomeSlotKey::WidgetMedium0, HomeSlotSize::WidgetMedium,
                                 "Medium Slot"};
                return plan;
        }
        return plan;
    }
};

enum class SlotWireframeKind : uint8_t {
    Empty = 0,
    MediaControls = 1,
    ActionPill = 2,
    MetricBar = 3,
    ClockReadout = 4,
    PulseSummary = 5,
    ListLines = 6,
};

struct HomeTelemetrySnapshot {
    bool sdAvailable = true;
    uint8_t batteryPercent = 100;
    bool batteryCharging = false;
    std::string clockText = "--:--";
    std::string dateText;
    uint32_t internalUsedKb = 0;
    uint32_t internalTotalKb = 16U * 1024U;
    uint32_t sdUsedKb = 0;
    uint32_t sdTotalKb = 0;
};

struct HomeSlotRenderContext {
    core::DisplayProfile profile = core::DisplayProfile::FromDimensions(480, 320);
    bool sdAvailable = true;
    bool previewMode = false;   // True inside P1 picker: zero controls & deferred art.
    bool deferArtwork = false;  // True during rapid P1 scrolling (100 ms debounce).
    const HomeTelemetrySnapshot* telemetry = nullptr;
    // Null when the shell's outerBtn is already registered for Gaussian blur (no duplicate patch).
    std::vector<lv_obj_t*>* gaussianTargets = nullptr;
};

struct IHomeSlotInstance {
    virtual ~IHomeSlotInstance() = default;
    virtual void Sync(const HomeTelemetrySnapshot* telemetry) = 0;
    virtual lv_obj_t* RootObject() const = 0;
    // Must remain empty when ctx.previewMode == true.
    virtual const std::vector<lv_obj_t*>& Controls() const = 0;
    virtual uint32_t ControlsVersion() const { return 0U; }
    virtual void SetAllControlsClickable(bool clickable) { (void)clickable; }
    virtual std::size_t DefaultControlIndex() const { return 0U; }
    virtual void LoadDeferredArtwork() {}
};

struct HomeSlotDescriptor {
    std::string id;
    std::string title;
    std::string ownerName;
    uint32_t ownerColorHex = 0x0A84FFU;
    uint8_t supportedSizesMask = 0U;
    bool isInteractive = false;
    bool requiresRemovableStorage = false;
    SlotWireframeKind wireframe = SlotWireframeKind::MetricBar;

    bool SupportsSize(HomeSlotSize size) const {
        return (supportedSizesMask & SlotSizeBit(size)) != 0U;
    }
};

struct IHomeSlotProvider {
    virtual ~IHomeSlotProvider() = default;
    virtual const HomeSlotDescriptor& Describe() const = 0;
    virtual std::unique_ptr<IHomeSlotInstance> Build(lv_obj_t* parent, HomeSlotSize size,
                                                     HomeSlotRenderContext& ctx) = 0;
};

struct IMediaSession {
    virtual ~IMediaSession() = default;
    virtual const char* SessionId() const = 0;
    virtual bool IsActive() const = 0;
    virtual bool IsPlaying() const = 0;
    virtual void HandlePlayPause() = 0;
    virtual void HandleNext() = 0;
    virtual void HandlePrev() = 0;
    virtual void HandleSeekRelativeMs(int64_t deltaMs) = 0;
    // Optional OS lifecycle hooks (default no-ops keep simple sessions minimal).
    // Returns true when playback was actively paused because the audio route was lost.
    virtual bool OnAudioRouteLost(bool pauseIfPlaying) {
        (void)pauseIfPlaying;
        return false;
    }
    virtual void OnAudioRouteRestored(bool autoPlay) { (void)autoPlay; }
    virtual void OnStorageMounted() {}
    virtual void OnStorageRemoved() {}
};

struct AppTileDescriptor {
    std::string id;
    std::string title;
    std::string symbol;
    uint32_t badgeColorHex = 0x0A84FFU;
    // Optional MediaIcon index (>= 0 draws crisp A8 vector icon instead of symbol text).
    int vectorIcon = -1;
};

struct IAppModule {
    virtual ~IAppModule() = default;
    virtual const AppTileDescriptor& Describe() const = 0;
    virtual std::string SubtitleForLayout(core::LayoutClass layout) const = 0;
    virtual std::unique_ptr<IScreen> MakeRootScreen(core::UiStyle style,
                                                    std::function<void()> onBack) = 0;
    virtual void Launch(IAppHost& host);
    virtual std::vector<IHomeSlotProvider*> SlotProviders() { return {}; }
    virtual IMediaSession* MediaSession() { return nullptr; }
};

inline const char* ShellEntryToAppId(core::ShellEntry entry) {
    switch (entry) {
        case core::ShellEntry::Music:
            return "music";
        case core::ShellEntry::Workout:
            return "workout";
        case core::ShellEntry::Settings:
            return "settings";
    }
    return "music";
}

inline const char* HomeSlotKeyLabel(HomeSlotKey key) {
    switch (key) {
        case HomeSlotKey::PillWide0:
            return "Bottom Slot";
        case HomeSlotKey::WidgetLarge0:
            return "Hero Slot";
        case HomeSlotKey::WidgetMedium0:
            return "Medium Slot";
        case HomeSlotKey::PillSmall0:
            return "Left Pill 1";
        case HomeSlotKey::PillSmall1:
            return "Left Pill 2";
    }
    return "Slot";
}

inline const char* HomeSlotSizeLabel(HomeSlotSize size) {
    switch (size) {
        case HomeSlotSize::PillSmall:
            return "Pill";
        case HomeSlotSize::PillWide:
            return "Pill";
        case HomeSlotSize::WidgetMedium:
            return "Widget";
        case HomeSlotSize::WidgetLarge:
            return "Hero";
    }
    return "Slot";
}

inline const std::string& GetConfiguredSlotId(const core::UserSettings& settings,
                                              HomeSlotKey key) {
    switch (key) {
        case HomeSlotKey::PillWide0:
            return settings.home_slot_pill_wide_0;
        case HomeSlotKey::WidgetLarge0:
            return settings.home_slot_widget_large_0;
        case HomeSlotKey::WidgetMedium0:
            return settings.home_slot_widget_medium_0;
        case HomeSlotKey::PillSmall0:
            return settings.home_slot_pill_small_0;
        case HomeSlotKey::PillSmall1:
            return settings.home_slot_pill_small_1;
    }
    return settings.home_slot_pill_wide_0;
}

inline void SetConfiguredSlotId(core::UserSettings& settings, HomeSlotKey key,
                                const std::string& providerId) {
    switch (key) {
        case HomeSlotKey::PillWide0:
            settings.home_slot_pill_wide_0 = providerId;
            return;
        case HomeSlotKey::WidgetLarge0:
            settings.home_slot_widget_large_0 = providerId;
            return;
        case HomeSlotKey::WidgetMedium0:
            settings.home_slot_widget_medium_0 = providerId;
            return;
        case HomeSlotKey::PillSmall0:
            settings.home_slot_pill_small_0 = providerId;
            return;
        case HomeSlotKey::PillSmall1:
            settings.home_slot_pill_small_1 = providerId;
            return;
    }
}

}  // namespace player::presentation
