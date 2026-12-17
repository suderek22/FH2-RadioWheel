#pragma once

struct FH2ModApi;
struct FH2Mod;

namespace radio_wheel {

void install_slow_audio(const FH2ModApi* api, FH2Mod* mod, char* game);
void set_slow_audio(float speed);

} // namespace radio_wheel
