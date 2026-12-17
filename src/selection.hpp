#pragma once

#include <chrono>
#include <cstddef>
#include <optional>

namespace radio_wheel {

struct Input {
    std::chrono::steady_clock::time_point now;
    bool available;
    bool held;
    float stick_x;
    float stick_y;
    std::size_t active_station;
    std::size_t station_count;
};

enum class Action { none, tap, open, preview, keep, cancel };

struct Update {
    Action action = Action::none;
    std::optional<std::size_t> station;
};

class Selection {
public:
    Update tick(const Input& input);

private:
    enum class Phase { rearm, idle, pending, open };

    Phase phase_ = Phase::rearm;
    std::chrono::steady_clock::time_point pressed_at_{};
    std::size_t entry_station_ = 0;
    std::size_t highlighted_ = 0;
    std::size_t station_count_ = 0;
};

} // namespace radio_wheel
