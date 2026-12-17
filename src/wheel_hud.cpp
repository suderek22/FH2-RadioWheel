#include "wheel_hud.hpp"

#include "fh2mod_hud.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <string>
#include <string_view>

namespace radio_wheel {
namespace {

std::string text(std::string value, const char* size = "HudMedium") {
    return "<local:FZTextBlock HorizontalAlignment=\"Center\" VerticalAlignment=\"Center\" "
           "Style=\"{StaticResource A_Style_FZTextBlock_" + std::string(size) + "}\" Color=\"#FFFFFFFF\" Text=\"" +
           value + "\" />";
}

constexpr const char* logo_names[stock_station_count] = {
    "Off", "Pulse", "Bass", "XS", "Levante", "Hospital", "Ninja_Tune", "Innovative_Leisure"
};
constexpr const char* station_labels[stock_station_count] = {
    "OFF", "PULSE", "BASS", "XS", "RL", "HOSP", "NINJA", "IL"
};

constexpr auto opacity_index = 0;
constexpr auto first_custom_text = 3;
constexpr auto xbox_logo_offset_index = 1 + max_stations * 2;
float canvas_numbers[xbox_logo_offset_index + 1]{};

std::size_t number_count(const FH2HudInterface& hud) {
    return hud.version >= 4 ? std::size(canvas_numbers) : 1 + stock_station_count * 2;
}

std::size_t capacity(const FH2HudInterface& hud) {
    return hud.version >= 4 ? max_stations : stock_station_count;
}

std::size_t custom_text(std::size_t badge) {
    return first_custom_text + badge - stock_station_count;
}

std::string logo(std::size_t index, const std::string& layout) {
    const auto source = index < stock_station_count
        ? "/ForzaUI;component/Textures/Anthem/HUD/HUD_RadioIcon_" +
          std::string(logo_names[index]) + ".png"
        : "{Binding T" + std::to_string(custom_text(index)) + "}";
    return "<local:FZMaterial Stretch=\"Fill\" ImageSource=\"" + source + "\" " + layout + " />";
}

struct ArtworkBounds {
    int left;
    int top;
    int right;
    int bottom;
};

// Visible alpha bounds within the game's 196 x 96 stock radio textures.
constexpr ArtworkBounds ring_artwork[stock_station_count] = {
    {118, 19, 191, 92}, // Off
    {18, 2, 194, 83},   // Pulse
    {28, 2, 194, 93},   // Bass
    {52, 2, 194, 84},   // XS
    {32, 2, 193, 96},   // Levante
    {4, 41, 192, 93},   // Hospital
    {3, 39, 196, 96},   // Ninja Tune
    {4, 36, 192, 93},   // Innovative Leisure
};

std::string ring_icon(std::size_t index) {
    constexpr double center = 54.0;
    constexpr double artwork_radius = 37.0;
    const auto bounds = index < stock_station_count ? ring_artwork[index] : ArtworkBounds{0, 0, 196, 96};
    const auto half_diagonal = std::hypot((bounds.right - bounds.left) / 2.0,
                                          (bounds.bottom - bounds.top) / 2.0);
    const auto scale = (std::min)(0.72, artwork_radius / half_diagonal);
    // The mute glyph has an asymmetric shadow in the stock texture.
    const double center_x = center + (index == 0 ? 2.0 : 0.0);
    const double center_y = center + (index == 0 ? 5.0 : 0.0);
    const auto position = [](double value) { return std::to_string(std::lround(value)); };
    std::string canvas = "<Canvas Width=\"108\" Height=\"108\" ClipToBounds=\"True\">";
    // Xbox Music occupies the first custom slot when present.
    if (index == stock_station_count) {
        canvas += "<Canvas.RenderTransform><TranslateTransform Y=\"{Binding N" +
                  std::to_string(xbox_logo_offset_index) + "}\" /></Canvas.RenderTransform>";
    }
    return canvas + logo(index, "Width=\"" + position(196 * scale) +
                       "\" Height=\"" + position(96 * scale) +
                       "\" Canvas.Left=\"" + position(center_x - (bounds.left + bounds.right) * scale / 2) +
                       "\" Canvas.Top=\"" + position(center_y - (bounds.top + bounds.bottom) * scale / 2) +
                       "\"") + "</Canvas>";
}

} // namespace

bool register_hud(const FH2HudInterface& hud, FH2Mod* mod) {
    FH2HudLayer layer{};
    layer.size = sizeof layer;
    layer.parts = FH2_HUD_PART_CANVAS;
    if (!hud.add_hud_layer(mod, &layer)) return false;

    std::string xaml = "<Grid><local:FZMaterial "
                       "Preset=\"{DynamicResource A_FZMaterialPresetGlass_ScreenBlur}\" "
                       "Color=\"#00000000\" /><local:FZMaterial "
                       "Preset=\"{DynamicResource A_FZMaterialPresetRoundtangle_HudItem}\" "
                       "Color=\"#58081019\" />";
    xaml += "<Grid Width=\"1920\" Height=\"1080\" HorizontalAlignment=\"Center\" "
            "VerticalAlignment=\"Center\">";
    xaml += "<Ellipse Width=\"580\" Height=\"580\" Fill=\"#2705101A\" />";
    const bool native_images = hud.version >= 4;
    const auto slots = capacity(hud);
    for (std::size_t i = 0; i < slots; ++i) {
        const auto n = std::to_string(i);
        xaml += "<Grid Width=\"108\" Height=\"108\" Visibility=\"{Binding B" + n +
                ", Converter={StaticResource A_FZBooleanToVisibilityConverter}}\">"
                "<Grid.RenderTransform><TranslateTransform X=\"{Binding N" + std::to_string(i * 2 + 1) +
                "}\" Y=\"{Binding N" + std::to_string(i * 2 + 2) + "}\" /></Grid.RenderTransform>"
                "<Ellipse Fill=\"#F01B2837\" /><Ellipse Fill=\"#FFFFFF4B\" "
                "Visibility=\"{Binding B" + std::to_string(i + slots) +
                ", Converter={StaticResource A_FZBooleanToVisibilityConverter}}\" />"
                "<Ellipse Width=\"94\" Height=\"94\" Fill=\"#FF111B28\" />" +
                (native_images ? ring_icon(i) : text(station_labels[i])) + "</Grid>";
    }
    xaml += "<Canvas Width=\"580\" Height=\"232\">"
            "<Grid Width=\"580\" Height=\"144\" Canvas.Top=\"0\">";
    if (native_images) {
        for (std::size_t i = 1; i < slots; ++i) {
            xaml += logo(i, "Width=\"294\" Height=\"144\" Visibility=\"{Binding B" +
                            std::to_string(i + slots) +
                            ", Converter={StaticResource A_FZBooleanToVisibilityConverter}}\"");
        }
    } else {
        xaml += text("{Binding T0}", "HudLarge");
    }
    xaml += "</Grid><Canvas Width=\"580\" Height=\"80\" Canvas.Top=\"148\" Opacity=\"{Binding N0}\">"
            "<Grid Width=\"580\" Height=\"42\" Canvas.Top=\"0\">" +
            text("{Binding T1}", "HudMediumLarge") +
            "</Grid><Grid Width=\"580\" Height=\"30\" Canvas.Top=\"43\">" +
            text("{Binding T2}", "HudSmall") + "</Grid></Canvas></Canvas></Grid></Grid>";

    FH2HudCanvas canvas{};
    canvas.size = FH2_HUD_CANVAS_SIZE_V1;
    canvas.xaml = xaml.c_str();
    canvas.numbers = number_count(hud);
    canvas.texts = first_custom_text + slots - stock_station_count;
    canvas.switches = slots * 2;
    return hud.add_hud_canvas(mod, &canvas) != 0;
}

void set_metadata_opacity(const FH2HudInterface& hud, FH2Mod* mod, float opacity) {
    if (canvas_numbers[opacity_index] == opacity) return;
    canvas_numbers[opacity_index] = opacity;
    hud.set_hud_canvas_numbers(mod, canvas_numbers, number_count(hud));
}

void highlight(const FH2HudInterface& hud, FH2Mod* mod,
               const Stations& stations, std::size_t selected) {
    std::uint32_t visible = 0;
    for (std::size_t i = 0; i < stations.size() && stations[i].name; ++i) {
        visible |= 1u << stations[i].badge;
    }
    hud.set_hud_canvas_switches(mod, visible | (1u << (stations[selected].badge + capacity(hud))));
    if (hud.version < 4) {
        const auto& station = stations[selected];
        hud.set_hud_canvas_text(mod, station_text, station.badge == 0 ? "" : station.name);
    }
    set_metadata_opacity(hud, mod, 0.0f);
    hud.set_hud_canvas_text(mod, track_text, "");
    hud.set_hud_canvas_text(mod, artist_text, "");
}

bool show_hud(const FH2HudInterface& hud, FH2Mod* mod,
              const Stations& stations, std::size_t count, std::size_t selected) {
    canvas_numbers[opacity_index] = 0.0f;
    canvas_numbers[xbox_logo_offset_index] = 0.0f;
    for (std::size_t i = 0; i < count; ++i) {
        const double angle = 6.28318530718 * i / count;
        const auto badge = stations[i].badge;
        canvas_numbers[badge * 2 + 1] = static_cast<float>(std::round(-290 * std::sin(angle)));
        canvas_numbers[badge * 2 + 2] = static_cast<float>(std::round(290 * std::cos(angle)));
        if (badge == stock_station_count && std::string_view(stations[i].key) == "Xbox Music") {
            canvas_numbers[xbox_logo_offset_index] = -9.0f;
        }
        if (badge >= stock_station_count) hud.set_hud_canvas_text(mod, custom_text(badge), stations[i].logo);
    }
    hud.set_hud_canvas_numbers(mod, canvas_numbers, number_count(hud));
    highlight(hud, mod, stations, selected);
    return hud.show_hud_layer(mod, FH2_HUD_PART_CANVAS) != 0;
}

} // namespace radio_wheel
