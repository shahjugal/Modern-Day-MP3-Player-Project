#include "shell/SystemSlotProviders.hpp"

#include <lvgl.h>

#include <algorithm>
#include <cstdio>
#include <string>

#include "workbench/WorkbenchMediaIcons.hpp"

namespace player::presentation {
namespace {

constexpr uint32_t kSystemBadgeHex = 0x0A84FFU;

lv_obj_t* MakeTransparentCol(lv_obj_t* parent, int32_t gap, lv_flex_align_t mainAlign,
                             lv_flex_align_t crossAlign) {
    lv_obj_t* col = lv_obj_create(parent);
    lv_obj_set_style_bg_opa(col, LV_OPA_TRANSP, LV_PART_MAIN);
    lv_obj_set_style_border_width(col, 0, LV_PART_MAIN);
    lv_obj_set_style_pad_all(col, 0, LV_PART_MAIN);
    lv_obj_set_style_pad_row(col, gap, LV_PART_MAIN);
    lv_obj_set_flex_flow(col, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_flex_align(col, mainAlign, crossAlign, crossAlign);
    lv_obj_set_scrollable(col, false);
    lv_obj_set_clickable(col, false);
    return col;
}

void SetTruncatedLine(lv_obj_t* lbl, const lv_font_t* font, lv_text_align_t align = LV_TEXT_ALIGN_LEFT) {
    lv_label_set_long_mode(lbl, LV_LABEL_LONG_DOT);
    lv_obj_set_size(lbl, LV_PCT(100), lv_font_get_line_height(font) + 2);
    lv_obj_set_style_text_font(lbl, font, LV_PART_MAIN);
    lv_obj_set_style_text_align(lbl, align, LV_PART_MAIN);
}

std::string FormatStorageUsage(uint32_t usedKb, uint32_t totalKb) {
    char buf[48]{};
    if (totalKb >= 1024U * 1024U) {
        const double uGb = static_cast<double>(usedKb) / (1024.0 * 1024.0);
        const double tGb = static_cast<double>(totalKb) / (1024.0 * 1024.0);
        std::snprintf(buf, sizeof(buf), "%.1f / %.0f GB", uGb, tGb);
    } else if (totalKb > 0U) {
        const double uMb = static_cast<double>(usedKb) / 1024.0;
        const double tMb = static_cast<double>(totalKb) / 1024.0;
        std::snprintf(buf, sizeof(buf), "%.1f / %.0f MB", uMb, tMb);
    } else {
        std::snprintf(buf, sizeof(buf), "N/A");
    }
    return buf;
}

class InfoSlotInstance final : public IHomeSlotInstance {
public:
    enum class Kind { Storage, Battery, Clock };

    InfoSlotInstance(lv_obj_t* parent, WorkbenchTheme& theme, HomeSlotSize size, Kind kind,
                     const HomeSlotRenderContext& ctx)
        : theme_(theme), size_(size), kind_(kind) {
        root_ = lv_obj_create(parent);
        lv_obj_set_size(root_, LV_PCT(100), LV_PCT(100));
        lv_obj_set_style_bg_opa(root_, LV_OPA_TRANSP, LV_PART_MAIN);
        lv_obj_set_style_border_width(root_, 0, LV_PART_MAIN);
        lv_obj_set_style_pad_all(root_, 0, LV_PART_MAIN);
        lv_obj_set_scrollable(root_, false);
        lv_obj_set_clickable(root_, false);

        if (size == HomeSlotSize::PillSmall) {
            BuildPillSmall();
        } else if (size == HomeSlotSize::WidgetLarge) {
            BuildLargeCard();
        } else {
            BuildWidePill();
        }
        Sync(ctx.telemetry);
    }

    void Sync(const HomeTelemetrySnapshot* telemetry) override {
        if (root_ == nullptr) {
            return;
        }
        HomeTelemetrySnapshot fallback{};
        const HomeTelemetrySnapshot& t = (telemetry != nullptr) ? *telemetry : fallback;

        if (kind_ == Kind::Storage) {
            const std::string primary = (size_ == HomeSlotSize::PillSmall)
                                            ? (t.sdAvailable ? "SD Ready" : "Int Only")
                                            : (t.sdAvailable ? "Internal + microSD"
                                                             : "Internal Flash Only");
            const uint32_t pct = (t.sdAvailable && t.sdTotalKb > 0U)
                                     ? std::min<uint32_t>(100U, (t.sdUsedKb * 100U) / t.sdTotalKb)
                                     : (t.internalTotalKb > 0U
                                            ? std::min<uint32_t>(100U, (t.internalUsedKb * 100U) /
                                                                           t.internalTotalKb)
                                            : 0U);
            const std::string detail = t.sdAvailable
                                           ? ("SD " + FormatStorageUsage(t.sdUsedKb, t.sdTotalKb))
                                           : ("Int " + FormatStorageUsage(t.internalUsedKb,
                                                                          t.internalTotalKb));
            SetLabelIfChanged(valueLbl_, primary);
            SetLabelIfChanged(subLbl_, detail);
            if (bar_ != nullptr) {
                lv_bar_set_value(bar_, static_cast<int32_t>(pct), LV_ANIM_OFF);
            }
            if (icon_ != nullptr) {
                SetMediaIcon(icon_, MediaIcon::InfoCircle,
                             t.sdAvailable ? theme_.AccentTextHex() : WorkbenchColors::kDanger);
            }
            return;
        }

        if (kind_ == Kind::Battery) {
            const std::string pctStr =
                std::to_string(t.batteryPercent) + "%" + (t.batteryCharging ? " +" : "");
            const std::string detail = t.batteryCharging ? "Charging" : "On Battery";
            const uint32_t barColor = (t.batteryPercent < 20U && !t.batteryCharging)
                                          ? WorkbenchColors::kDanger
                                          : (t.batteryCharging || t.batteryPercent >= 50U
                                                 ? WorkbenchColors::kSuccess
                                                 : WorkbenchColors::kWarning);
            SetLabelIfChanged(valueLbl_, pctStr);
            SetLabelIfChanged(subLbl_, detail);
            if (bar_ != nullptr) {
                lv_bar_set_value(bar_, static_cast<int32_t>(std::min<uint8_t>(t.batteryPercent, 100U)),
                                 LV_ANIM_OFF);
                lv_obj_set_style_bg_color(bar_, lv_color_hex(barColor), LV_PART_INDICATOR);
            }
            return;
        }

        SetLabelIfChanged(valueLbl_, t.clockText.empty() ? "--:--" : t.clockText);
        SetLabelIfChanged(subLbl_, t.dateText.empty() ? "Local Time" : t.dateText);
    }

    lv_obj_t* RootObject() const override { return root_; }
    const std::vector<lv_obj_t*>& Controls() const override { return emptyControls_; }

private:
    static void SetLabelIfChanged(lv_obj_t* lbl, const std::string& text) {
        if (lbl == nullptr) {
            return;
        }
        const char* cur = lv_label_get_text(lbl);
        if (cur == nullptr || text != cur) {
            lv_label_set_text(lbl, text.c_str());
        }
    }

    void BuildPillSmall() {
        // Stack heading above value so Large Text never clips on Wide's 208px pill.
        lv_obj_set_flex_flow(root_, LV_FLEX_FLOW_COLUMN);
        lv_obj_set_flex_align(root_, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_START,
                              LV_FLEX_ALIGN_START);
        lv_obj_set_style_pad_row(root_, 1, LV_PART_MAIN);

        const char* hdr = (kind_ == Kind::Storage)
                              ? "STORAGE"
                              : (kind_ == Kind::Battery ? "BATTERY" : "CLOCK");
        lv_obj_t* h = lv_label_create(root_);
        lv_label_set_text(h, hdr);
        lv_obj_add_style(h, theme_.LabelMuted(), LV_PART_MAIN);
        SetTruncatedLine(h, theme_.ScaleFont(&lv_font_montserrat_10));

        valueLbl_ = lv_label_create(root_);
        lv_obj_add_style(valueLbl_, theme_.LabelPrimary(), LV_PART_MAIN);
        SetTruncatedLine(valueLbl_, theme_.ScaleFont(&lv_font_montserrat_12));
    }

    void BuildWidePill() {
        lv_obj_set_flex_flow(root_, LV_FLEX_FLOW_ROW);
        lv_obj_set_flex_align(root_, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER,
                              LV_FLEX_ALIGN_CENTER);
        lv_obj_set_style_pad_column(root_, 8, LV_PART_MAIN);

        const MediaIcon mi = (kind_ == Kind::Clock) ? MediaIcon::Clock : MediaIcon::InfoCircle;
        icon_ = CreateMediaIcon(root_, mi, theme_.AccentTextHex(), 18);

        lv_obj_t* col = MakeTransparentCol(root_, 1, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_START);
        lv_obj_set_height(col, LV_SIZE_CONTENT);
        lv_obj_set_flex_grow(col, 1);

        valueLbl_ = lv_label_create(col);
        lv_obj_add_style(valueLbl_, theme_.LabelPrimary(), LV_PART_MAIN);
        SetTruncatedLine(valueLbl_, theme_.ScaleFont(&lv_font_montserrat_12));

        subLbl_ = lv_label_create(col);
        lv_obj_add_style(subLbl_, theme_.LabelMuted(), LV_PART_MAIN);
        SetTruncatedLine(subLbl_, theme_.ScaleFont(&lv_font_montserrat_10));

        if (kind_ != Kind::Clock) {
            bar_ = lv_bar_create(root_);
            lv_obj_set_size(bar_, 64, 5);
            lv_obj_add_style(bar_, theme_.ProgressTrack(), LV_PART_MAIN);
            lv_obj_add_style(bar_, theme_.ProgressFill(), LV_PART_INDICATOR);
            lv_bar_set_range(bar_, 0, 100);
        }
    }

    void BuildLargeCard() {
        lv_obj_set_flex_flow(root_, LV_FLEX_FLOW_COLUMN);
        lv_obj_set_flex_align(root_, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER,
                              LV_FLEX_ALIGN_CENTER);
        lv_obj_set_style_pad_row(root_, 10, LV_PART_MAIN);

        const MediaIcon mi = (kind_ == Kind::Clock) ? MediaIcon::Clock : MediaIcon::InfoCircle;
        icon_ = CreateMediaIcon(root_, mi, theme_.AccentTextHex(), 32);

        const char* hdr = (kind_ == Kind::Storage) ? "STORAGE" : "SYSTEM CLOCK";
        lv_obj_t* h = lv_label_create(root_);
        lv_label_set_text(h, hdr);
        lv_obj_add_style(h, theme_.LabelAccent(), LV_PART_MAIN);
        SetTruncatedLine(h, theme_.ScaleFont(&lv_font_montserrat_12), LV_TEXT_ALIGN_CENTER);

        valueLbl_ = lv_label_create(root_);
        lv_obj_add_style(valueLbl_, theme_.LabelPrimary(), LV_PART_MAIN);
        SetTruncatedLine(valueLbl_,
                         theme_.ScaleFont(kind_ == Kind::Clock ? &lv_font_montserrat_24
                                                               : &lv_font_montserrat_16),
                         LV_TEXT_ALIGN_CENTER);

        subLbl_ = lv_label_create(root_);
        lv_obj_add_style(subLbl_, theme_.LabelMuted(), LV_PART_MAIN);
        SetTruncatedLine(subLbl_, theme_.ScaleFont(&lv_font_montserrat_12), LV_TEXT_ALIGN_CENTER);

        if (kind_ == Kind::Storage) {
            bar_ = lv_bar_create(root_);
            lv_obj_set_size(bar_, LV_PCT(85), 6);
            lv_obj_add_style(bar_, theme_.ProgressTrack(), LV_PART_MAIN);
            lv_obj_add_style(bar_, theme_.ProgressFill(), LV_PART_INDICATOR);
            lv_bar_set_range(bar_, 0, 100);
        }
    }

    WorkbenchTheme& theme_;
    HomeSlotSize size_;
    Kind kind_;
    lv_obj_t* root_ = nullptr;
    lv_obj_t* icon_ = nullptr;
    lv_obj_t* valueLbl_ = nullptr;
    lv_obj_t* subLbl_ = nullptr;
    lv_obj_t* bar_ = nullptr;
    std::vector<lv_obj_t*> emptyControls_;
};

class SystemProvider final : public IHomeSlotProvider {
public:
    SystemProvider(WorkbenchTheme& theme, HomeSlotDescriptor desc, InfoSlotInstance::Kind kind)
        : theme_(theme), desc_(std::move(desc)), kind_(kind) {}

    const HomeSlotDescriptor& Describe() const override { return desc_; }

    std::unique_ptr<IHomeSlotInstance> Build(lv_obj_t* parent, HomeSlotSize size,
                                             HomeSlotRenderContext& ctx) override {
        return std::make_unique<InfoSlotInstance>(parent, theme_, size, kind_, ctx);
    }

private:
    WorkbenchTheme& theme_;
    HomeSlotDescriptor desc_;
    InfoSlotInstance::Kind kind_;
};

}  // namespace

struct SystemSlotProviders::Impl {
    SystemProvider storage;
    SystemProvider battery;
    SystemProvider clock;

    explicit Impl(WorkbenchTheme& theme)
        : storage(theme,
                  HomeSlotDescriptor{"system.storage",
                                     "Storage",
                                     "System",
                                     kSystemBadgeHex,
                                     static_cast<uint8_t>(SlotSizeBit(HomeSlotSize::PillSmall) |
                                                          SlotSizeBit(HomeSlotSize::PillWide) |
                                                          SlotSizeBit(HomeSlotSize::WidgetMedium) |
                                                          SlotSizeBit(HomeSlotSize::WidgetLarge)),
                                     /*isInteractive=*/false,
                                     /*requiresRemovableStorage=*/false,
                                     SlotWireframeKind::MetricBar},
                  InfoSlotInstance::Kind::Storage),
          battery(theme,
                  HomeSlotDescriptor{"system.battery",
                                     "Battery",
                                     "System",
                                     kSystemBadgeHex,
                                     static_cast<uint8_t>(SlotSizeBit(HomeSlotSize::PillSmall) |
                                                          SlotSizeBit(HomeSlotSize::PillWide)),
                                     /*isInteractive=*/false,
                                     /*requiresRemovableStorage=*/false,
                                     SlotWireframeKind::MetricBar},
                  InfoSlotInstance::Kind::Battery),
          clock(theme,
                HomeSlotDescriptor{"system.clock",
                                   "Clock & Date",
                                   "System",
                                   kSystemBadgeHex,
                                   static_cast<uint8_t>(SlotSizeBit(HomeSlotSize::PillSmall) |
                                                        SlotSizeBit(HomeSlotSize::PillWide) |
                                                        SlotSizeBit(HomeSlotSize::WidgetMedium) |
                                                        SlotSizeBit(HomeSlotSize::WidgetLarge)),
                                   /*isInteractive=*/false,
                                   /*requiresRemovableStorage=*/false,
                                   SlotWireframeKind::ClockReadout},
                InfoSlotInstance::Kind::Clock) {}
};

SystemSlotProviders::SystemSlotProviders(WorkbenchTheme& theme)
    : impl_(std::make_unique<Impl>(theme)) {}

SystemSlotProviders::~SystemSlotProviders() = default;

std::vector<IHomeSlotProvider*> SystemSlotProviders::All() {
    return {&impl_->storage, &impl_->battery, &impl_->clock};
}

}  // namespace player::presentation
