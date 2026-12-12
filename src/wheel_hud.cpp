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

constexpr const char* logo_names[max_stations] = {
    "Off", "Pulse", "Bass", "XS", "Levante", "Hospital", "Ninja_Tune", "Innovative_Leisure"
};
constexpr const char* station_labels[max_stations] = {
    "OFF", "PULSE", "BASS", "XS", "RL", "HOSP", "NINJA", "IL"
};

constexpr auto opacity_index = max_stations * 2;
float canvas_numbers[opacity_index + 1]{};

std::string logo(std::size_t index, const std::string& layout) {
    return "<local:FZMaterial Stretch=\"Fill\" ImageSource=\""
           "/ForzaUI;component/Textures/Anthem/HUD/HUD_RadioIcon_" +
           std::string(logo_names[index]) + ".png\" " + layout + " />";
}

std::string ring_icon(std::size_t index) {
    if (index != 0) return logo(index, "Width=\"92\" Height=\"45\"");
    // The stock Off art occupies the right side of its wide texture.
    return "<Grid Width=\"88\" Height=\"88\" ClipToBounds=\"True\">"
           "<Canvas Width=\"88\" Height=\"88\">" +
           logo(0, "Width=\"154\" Height=\"75\" Canvas.Left=\"-75\" Canvas.Top=\"6\"") +
           "</Canvas></Grid>";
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
                (native_images ? ring_icon(i) : text(station_labels[i])) + "</Grid>";
    }
    xaml += "<Canvas Width=\"580\" Height=\"232\">"
            "<Grid Width=\"580\" Height=\"144\" Canvas.Top=\"0\">";
    if (native_images) {
        for (std::size_t i = 1; i < max_stations; ++i) {
            xaml += logo(i, "Width=\"294\" Height=\"144\" Visibility=\"{Binding B" +
                            std::to_string(i + max_stations) +
                            ", Converter={StaticResource A_FZBooleanToVisibilityConverter}}\"");
        }
    } else {
        xaml += text("{Binding T8}", "HudLarge");
    }
    xaml += "</Grid><Canvas Width=\"580\" Height=\"80\" Canvas.Top=\"148\" Opacity=\"{Binding N16}\">"
            "<Grid Width=\"580\" Height=\"42\" Canvas.Top=\"0\">" +
            text("{Binding T9}", "HudMediumLarge") +
            "</Grid><Grid Width=\"580\" Height=\"30\" Canvas.Top=\"43\">" +
            text("{Binding T10}", "HudSmall") + "</Grid></Canvas></Canvas></Grid></Grid>";

    FH2HudCanvas canvas{};
    canvas.size = FH2_HUD_CANVAS_SIZE_V1;
    canvas.xaml = xaml.c_str();
    canvas.numbers = opacity_index + 1;
    canvas.texts = max_stations + 3;
    canvas.switches = max_stations * 2;
    return hud.add_hud_canvas(mod, &canvas) != 0;
}

void set_metadata_opacity(const FH2HudInterface& hud, FH2Mod* mod, float opacity) {
    if (canvas_numbers[opacity_index] == opacity) return;
    canvas_numbers[opacity_index] = opacity;
    hud.set_hud_canvas_numbers(mod, canvas_numbers, opacity_index + 1);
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
    set_metadata_opacity(hud, mod, 0.0f);
    hud.set_hud_canvas_text(mod, max_stations + 1, "");
    hud.set_hud_canvas_text(mod, max_stations + 2, "");
}

bool show_hud(const FH2HudInterface& hud, FH2Mod* mod,
              const Stations& stations, std::size_t count, std::size_t selected) {
    canvas_numbers[opacity_index] = 0.0f;
    for (std::size_t i = 0; i < count; ++i) {
        const double angle = 6.28318530718 * i / count;
        const auto badge = stations[i].badge;
        canvas_numbers[badge * 2] = static_cast<float>(std::round(-290 * std::sin(angle)));
        canvas_numbers[badge * 2 + 1] = static_cast<float>(std::round(290 * std::cos(angle)));
    }
    hud.set_hud_canvas_numbers(mod, canvas_numbers, opacity_index + 1);
    highlight(hud, mod, stations, selected);
    return hud.show_hud_layer(mod, FH2_HUD_PART_CANVAS) != 0;
}

} // namespace radio_wheel
