#pragma once

#include <array>
#include <cstddef>


struct FH2HudInterface;
struct FH2Mod;

namespace radio_wheel {

constexpr std::size_t stock_station_count = 8;
constexpr std::size_t max_stations = 16;
constexpr std::size_t station_text = 0;
constexpr std::size_t track_text = 1;
constexpr std::size_t artist_text = 2;

struct Station {
    const char* name;
    const char* key;
    std::size_t badge;
    const char* logo = nullptr;
};

using Stations = std::array<Station, max_stations>;

bool register_hud(const FH2HudInterface& hud, FH2Mod* mod);
bool show_hud(const FH2HudInterface& hud, FH2Mod* mod,
              const Stations& stations, std::size_t count, std::size_t selected);
void set_metadata_opacity(const FH2HudInterface& hud, FH2Mod* mod, float opacity);
void highlight(const FH2HudInterface& hud, FH2Mod* mod,
               const Stations& stations, std::size_t selected);

} // namespace radio_wheel
