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
                text("{Binding T" + n + "}") + "</Grid>";
    }
    xaml += text("{Binding T8}", "HudLarge") + "</Grid></Grid>";

    FH2HudCanvas canvas{};
    canvas.size = FH2_HUD_CANVAS_SIZE_V1;
    canvas.xaml = xaml.c_str();
    canvas.numbers = max_stations * 2;
    canvas.texts = max_stations + 1;
    canvas.switches = max_stations * 2;
    return hud.add_hud_canvas(mod, &canvas) != 0;
}

void highlight(const FH2HudInterface& hud, FH2Mod* mod,
               const Stations& stations, std::size_t selected) {
    std::uint32_t visible = 0;
    for (std::size_t i = 0; i < stations.size() && stations[i].name; ++i) {
        visible |= 1u << i;
    }
    hud.set_hud_canvas_switches(mod, visible | (1u << (selected + max_stations)));
    hud.set_hud_canvas_text(mod, max_stations, stations[selected].name);
}

bool show_hud(const FH2HudInterface& hud, FH2Mod* mod,
              const Stations& stations, std::size_t count, std::size_t selected) {
    float coordinates[max_stations * 2]{};
    for (std::size_t i = 0; i < count; ++i) {
        const double angle = 6.28318530718 * i / count;
        coordinates[i * 2] = static_cast<float>(std::round(290 * std::sin(angle)));
        coordinates[i * 2 + 1] = static_cast<float>(std::round(-290 * std::cos(angle)));
        hud.set_hud_canvas_text(mod, static_cast<std::uint32_t>(i), stations[i].initials);
    }
    hud.set_hud_canvas_numbers(mod, coordinates, max_stations * 2);
    highlight(hud, mod, stations, selected);
    return hud.show_hud_layer(mod, FH2_HUD_PART_CANVAS) != 0;
}

} // namespace radio_wheel
