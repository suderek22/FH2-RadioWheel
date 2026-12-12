#include "wheel_hud.hpp"

#include "fh2mod_hud.h"

#include <cmath>
#include <cstdint>
#include <string>

namespace radio_wheel {
namespace {

std::string text(std::string value, const char* size = "HudMedium") {
    return "<local:FZTextBlock HorizontalAlignment=\"Center\" VerticalAlignment=\"Center\" "
           "Style=\"{StaticResource A_Style_FZTextBlock_" + std::string(size) + "}\" Color=\"#FFFFFFFF\" Text=\"" +
           value + "\" />";
}

struct Badge {
    const char* color;
    const char* strokes;
};

constexpr Badge badges[max_stations] = {
    {"#FFD8DEE8", ""},
    {"#FFE867E5", "M 3 26 L 16 26 L 22 15 L 29 35 L 37 7 L 45 39 L 52 21 L 58 26 L 70 26"},
    {"#FFFFBD35", "M 12 35 L 12 27 M 24 35 L 24 19 M 36 35 L 36 10 M 48 35 L 48 23 M 60 35 L 60 16"},
    {"#FF47D8FF", "M 11 11 L 32 35 M 32 11 L 11 35 M 59 12 L 43 12 L 43 23 L 59 23 L 59 34 L 43 34"},
    {"#FFF6AB76", "M 9 23 L 23 23 L 38 11 L 38 35 L 23 23 M 45 16 L 53 16 L 62 23 L 53 30 L 45 30"},
    {"#FFEAF4FF", "M 23 9 L 23 36 M 49 9 L 49 36 M 23 23 L 49 23"},
    {"#FFFF7843", "M 36 5 L 42 17 L 59 13 L 48 25 L 54 38 L 36 32 L 18 38 L 24 25 L 13 13 L 30 17 L 36 5"},
    {"#FF8DDE9A", "M 21 9 L 21 37 M 36 9 L 36 37 L 55 37"},
};

std::string badge_markup(std::size_t index) {
    if (index == 0) return "<Ellipse Width=\"31\" Height=\"31\" Fill=\"#FFD8DEE8\" />";
    const auto& badge = badges[index];
    return "<Grid Width=\"72\" Height=\"46\"><Path StrokeThickness=\"5\" Stroke=\"" +
           std::string(badge.color) + "\" Data=\"" + badge.strokes + "\" /></Grid>";
}

constexpr const char* logo_names[max_stations] = {
    nullptr, "Pulse", "Bass", "XS", "Levante", "Hospital", "Ninja_Tune", "Innovative_Leisure"
};

} // namespace

bool register_hud(const FH2HudInterface& hud, FH2Mod* mod) {
    FH2HudLayer layer{};
    layer.size = sizeof layer;
    layer.parts = FH2_HUD_PART_CANVAS;
    if (!hud.add_hud_layer(mod, &layer)) return false;

    std::string xaml = "<Grid><local:FZMaterial "
                       "Preset=\"{DynamicResource A_FZMaterialPresetRoundtangle_HudItem}\" "
                       "Color=\"#58081019\" />";
    xaml += "<Grid Width=\"1920\" Height=\"1080\" HorizontalAlignment=\"Center\" "
            "VerticalAlignment=\"Center\">";
    xaml += "<Ellipse Width=\"580\" Height=\"580\" Fill=\"#2705101A\" />";
    const bool native_images = hud.version >= 4;
    for (std::size_t i = 0; i < max_stations; ++i) {
        const auto n = std::to_string(i);
        xaml += "<Grid Width=\"108\" Height=\"108\" Visibility=\"{Binding B" + n +
                ", Converter={StaticResource A_FZBooleanToVisibilityConverter}}\">"
                "<Grid.RenderTransform><TranslateTransform X=\"{Binding N" + std::to_string(i * 2) +
                "}\" Y=\"{Binding N" + std::to_string(i * 2 + 1) + "}\" /></Grid.RenderTransform>"
                "<Ellipse Fill=\"#F01B2837\" /><Ellipse Fill=\"#FF68DAFF\" "
                "Visibility=\"{Binding B" + std::to_string(i + max_stations) +
                ", Converter={StaticResource A_FZBooleanToVisibilityConverter}}\" />"
                "<Ellipse Width=\"94\" Height=\"94\" Fill=\"#FF111B28\" />" +
                badge_markup(i) + "</Grid>";
    }
    xaml += "<StackPanel Width=\"580\" HorizontalAlignment=\"Center\" VerticalAlignment=\"Center\">";
    if (native_images) {
        xaml += "<Grid Width=\"294\" Height=\"144\">";
        for (std::size_t i = 1; i < max_stations; ++i) {
            xaml += "<local:FZMaterial Stretch=\"Fill\" ImageSource=\""
                    "/ForzaUI;component/Textures/Anthem/HUD/HUD_RadioIcon_" +
                    std::string(logo_names[i]) +
                    ".png\" Visibility=\"{Binding B" + std::to_string(i + max_stations) +
                    ", Converter={StaticResource A_FZBooleanToVisibilityConverter}}\" />";
        }
        xaml += "</Grid>";
    } else {
        xaml += text("{Binding T8}", "HudLarge");
    }
    xaml += text("{Binding T9}", "HudMediumLarge") + text("{Binding T10}", "HudSmall") +
            "</StackPanel></Grid></Grid>";

    FH2HudCanvas canvas{};
    canvas.size = FH2_HUD_CANVAS_SIZE_V1;
    canvas.xaml = xaml.c_str();
    canvas.numbers = max_stations * 2;
    canvas.texts = max_stations + 3;
    canvas.switches = max_stations * 2;
    return hud.add_hud_canvas(mod, &canvas) != 0;
}

void highlight(const FH2HudInterface& hud, FH2Mod* mod,
               const Stations& stations, std::size_t selected) {
    std::uint32_t visible = 0;
    for (std::size_t i = 0; i < stations.size() && stations[i].name; ++i) {
        visible |= 1u << stations[i].badge;
    }
    hud.set_hud_canvas_switches(mod, visible | (1u << (stations[selected].badge + max_stations)));
    if (hud.version < 4) {
        const auto& station = stations[selected];
        hud.set_hud_canvas_text(mod, max_stations, station.badge == 0 ? "" : station.name);
    }
    hud.set_hud_canvas_text(mod, max_stations + 1, "");
    hud.set_hud_canvas_text(mod, max_stations + 2, "");
}

bool show_hud(const FH2HudInterface& hud, FH2Mod* mod,
              const Stations& stations, std::size_t count, std::size_t selected) {
    float coordinates[max_stations * 2]{};
    for (std::size_t i = 0; i < count; ++i) {
        const double angle = 6.28318530718 * i / count;
        const auto badge = stations[i].badge;
        coordinates[badge * 2] = static_cast<float>(std::round(-290 * std::sin(angle)));
        coordinates[badge * 2 + 1] = static_cast<float>(std::round(290 * std::cos(angle)));
    }
    hud.set_hud_canvas_numbers(mod, coordinates, max_stations * 2);
    highlight(hud, mod, stations, selected);
    return hud.show_hud_layer(mod, FH2_HUD_PART_CANVAS) != 0;
}

} // namespace radio_wheel
