#pragma once

#include <array>
#include <cstddef>


struct FH2HudInterface;
struct FH2Mod;

namespace radio_wheel {

constexpr std::size_t max_stations = 8;

struct Station {
    const char* name;
    const char* initials;
    const char* key;
};

using Stations = std::array<Station, max_stations>;

bool register_hud(const FH2HudInterface& hud, FH2Mod* mod);
bool show_hud(const FH2HudInterface& hud, FH2Mod* mod,
              const Stations& stations, std::size_t count, std::size_t selected);
void highlight(const FH2HudInterface& hud, FH2Mod* mod,
               const Stations& stations, std::size_t selected);

} // namespace radio_wheel
