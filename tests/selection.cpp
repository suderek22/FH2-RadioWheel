#include "selection.hpp"

#ifdef NDEBUG
#undef NDEBUG
#endif
#include <cassert>

using namespace std::chrono_literals;
using radio_wheel::Action;
using radio_wheel::Input;
using radio_wheel::Selection;

int main() {
    Selection wheel;
    Input input{{}, true, true, 0, 0, 0, 4};
    assert(wheel.tick(input).action == Action::none);
    input.held = false;
    assert(wheel.tick(input).action == Action::none);
    input.held = true;
    assert(wheel.tick(input).action == Action::none);
    input.now += 199ms;
    assert(wheel.tick(input).action == Action::none);
    input.held = false;
    assert(wheel.tick(input).action == Action::tap);

    input.held = true;
    assert(wheel.tick(input).action == Action::none);
    input.now += 200ms;
    auto opened = wheel.tick(input);
    assert(opened.action == Action::open && opened.station == 0);
    input.stick_x = 0.2f;
    assert(wheel.tick(input).action == Action::none);
    input.stick_x = -0.75f;
    input.stick_y = -0.65f;
    assert(wheel.tick(input).action == Action::none);
    input.stick_x = -1;
    input.stick_y = 0;
    auto preview = wheel.tick(input);
    assert(preview.action == Action::preview && preview.station == 1);
    assert(wheel.tick(input).action == Action::none);
    input.stick_x = 0;
    assert(wheel.tick(input).action == Action::none);
    input.held = false;
    auto kept = wheel.tick(input);
    assert(kept.action == Action::keep && kept.station == 1);

    input.active_station = 1;
    input.held = true;
    assert(wheel.tick(input).action == Action::none);
    input.now += 200ms;
    assert(wheel.tick(input).action == Action::open);
    input.stick_x = 0;
    input.stick_y = -1;
    preview = wheel.tick(input);
    assert(preview.action == Action::preview && preview.station == 0);
    input.available = false;
    auto cancelled = wheel.tick(input);
    assert(cancelled.action == Action::cancel && cancelled.station == 1);
    input.available = true;
    input.now += 200ms;
    assert(wheel.tick(input).action == Action::none);
}
