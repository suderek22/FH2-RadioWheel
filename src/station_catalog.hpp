#pragma once

#include <filesystem>
#include <string>
#include <vector>

namespace radio_wheel {

struct StationLogo {
    std::string name;
    std::string path;
};

std::vector<StationLogo> read_station_logos(const std::filesystem::path& mount);

} // namespace radio_wheel
