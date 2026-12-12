#include "selection.hpp"

#include <cmath>

namespace radio_wheel {
namespace {
constexpr auto hold_duration = std::chrono::milliseconds(200);
constexpr float dead_zone = 0.30f;
constexpr float angular_margin_ratio = 0.12f;
constexpr float full_circle = 6.28318530718f;
}

Update Selection::tick(const Input& input) {
    if (!input.available || input.station_count == 0 ||
        (phase_ == Phase::open && input.station_count != station_count_)) {
        const bool was_open = phase_ == Phase::open;
        phase_ = Phase::rearm;
        if (was_open) return {Action::cancel, entry_station_};
        return {};
    }

    switch (phase_) {
    case Phase::rearm:
        if (!input.held) phase_ = Phase::idle;
        return {};
    case Phase::idle:
        if (input.held) {
            pressed_at_ = input.now;
            phase_ = Phase::pending;
        }
        return {};
    case Phase::pending:
        if (!input.held) {
            phase_ = Phase::idle;
            return {Action::tap, std::nullopt};
        }
        if (input.now - pressed_at_ < hold_duration ||
            input.active_station >= input.station_count) return {};
        entry_station_ = highlighted_ = input.active_station;
        station_count_ = input.station_count;
        phase_ = Phase::open;
        return {Action::open, highlighted_};
    case Phase::open:
        if (!input.held) {
            phase_ = Phase::idle;
            return {Action::keep, highlighted_};
        }
        break;
    }

    if (std::hypot(input.stick_x, input.stick_y) < dead_zone) return {};
    const float sector_width = full_circle / static_cast<float>(station_count_);
    const float angle = std::atan2(-input.stick_x, -input.stick_y);
    const float highlight_angle = sector_width * static_cast<float>(highlighted_);
    const float difference = std::remainder(angle - highlight_angle, full_circle);
    if (std::abs(difference) <= sector_width * (0.5f + angular_margin_ratio)) return {};

    const auto index = std::lround((angle + full_circle) / sector_width);
    const auto next = static_cast<std::size_t>(index) % station_count_;
    if (next == highlighted_) return {};
    highlighted_ = next;
    return {Action::preview, highlighted_};
}

} // namespace radio_wheel
