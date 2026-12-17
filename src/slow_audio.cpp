#include "slow_audio.hpp"

#include "fh2mod.h"

#include <windows.h>

#include <array>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <cstring>

namespace radio_wheel {
namespace {

using Update = int (*)(void*);
using LookupId = int (*)(void*, const char*, GUID*);
using GetBus = int (*)(void*, const GUID*, bool, void**);
using GetObject = int (*)(void*, void**);
using GetPitch = int (*)(void*, float*);
using SetPitch = int (*)(void*, float);
using MakeDsp = int (*)(void*, int, void**);
using SetParameter = int (*)(void*, int, float);
using AddDsp = int (*)(void*, int, void*);
using RemoveDsp = int (*)(void*, void*);
using ReleaseDsp = int (*)(void*);

constexpr auto studio_update = 0x1A9C7B0;
constexpr int lowpass = 3;
constexpr int cutoff_parameter = 0;
constexpr int dsp_head = 0;

// The stock master bank routes radio separately, including its 3D emitters and LFE.
// Leave the master mix and the shared reverb returns alone.
constexpr const char* effects_buses[] = {
    "bus:/ANTHEM/01_PLAYER_CAR", "bus:/ANTHEM/02_PLAYER_ROLL",
    "bus:/ANTHEM/03_PLAYER_SKID", "bus:/ANTHEM/04_PLAYER_KICKUP",
    "bus:/ANTHEM/05_PLAYER_IMPACT", "bus:/ANTHEM/06_WORLD_IMPACT",
    "bus:/ANTHEM/07_SMASHABLES", "bus:/ANTHEM/08_AI_CAR",
    "bus:/ANTHEM/09_AI_SURFACE", "bus:/ANTHEM/10_AI_IMPACT",
    "bus:/ANTHEM/11_TRAFFIC", "bus:/ANTHEM/12_WEATHER",
    "bus:/ANTHEM/13_SENSE_OF_SPEED", "bus:/ANTHEM/14_VFX",
    "bus:/ANTHEM/15_ANIMATED_OBJECTS", "bus:/ANTHEM/16_CROWD",
    "bus:/ANTHEM/17_2D_AMBIENCE", "bus:/ANTHEM/18_3D_AMBIENCE",
    "bus:/ANTHEM/24_LFE/Car_LFE", "bus:/ANTHEM/24_LFE/Collisions_LFE",
    "bus:/ANTHEM/24_LFE/AnimatedObjects_LFE", "bus:/ANTHEM/24_LFE/Landings_LFE",
    "bus:/ANTHEM/24_LFE/Thunder_LFE", "bus:/ANTHEM/24_LFE/SOS_LFE",
    "bus:/ANTHEM/24_LFE/Festival_LFE", "bus:/ANTHEM/24_LFE/ConfettiCannon_LFE",
    "bus:/ANTHEM/24_LFE/UI_LFE", "bus:/ANTHEM/25_UI_TRANSITION",
    "bus:/ANTHEM/26_UI_HUD", "bus:/ANTHEM/27_UI_NAVIGATION",
    "bus:/ANTHEM/30_SATNAV", "bus:/ANTHEM/31_VO",
};

struct BusEffect {
    GUID id{};
    bool resolved = false;
    void* group = nullptr;
    void* filter = nullptr;
    float original_pitch = 1.0f;
    float applied_pitch = 1.0f;
};

std::array<BusEffect, std::size(effects_buses)> effects;
std::atomic<float> requested_speed{1.0f};
Update original_update;
char* game_base;
void* active_studio;
float mixed_speed = 1.0f;
ULONGLONG next_scan;
const FH2ModApi* platform;
FH2Mod* owner;
bool reported_effect;

template<class Fn>
Fn game_function(std::uintptr_t rva) {
    return reinterpret_cast<Fn>(game_base + rva);
}

bool contains_group(void* parent, void* target, unsigned depth = 0) {
    if (depth >= 16) return false;
    int count = 0;
    using GetCount = int (*)(void*, int*);
    using GetChild = int (*)(void*, int, void**);
    if (game_function<GetCount>(0x1993A70)(parent, &count) != 0) return false;
    for (int i = 0; i < count; ++i) {
        void* child = nullptr;
        if (game_function<GetChild>(0x19939E0)(parent, i, &child) == 0 && child &&
            (child == target || contains_group(child, target, depth + 1))) return true;
    }
    return false;
}

void* bus_input_group(void* bus) {
    using Resolve = int (*)(std::uint32_t, void**);
    void* object = nullptr;
    if (game_function<Resolve>(0x1AE9070)(
            static_cast<std::uint32_t>(reinterpret_cast<std::uintptr_t>(bus)), &object) != 0 ||
        !object) return nullptr;

    // FMOD's runtime bus getter reads its Core group from +0x120.
    auto* mixer = *reinterpret_cast<char**>(static_cast<char*>(object) + 8);
    if (!mixer || *reinterpret_cast<char**>(mixer) != game_base + 0x2352BD8) return nullptr;

    void* group = nullptr;
    game_function<GetObject>(0x1B0BB80)(mixer, &group);
    return group;
}

class StudioLock {
public:
    explicit StudioLock(void* studio) {
        using Resolve = int (*)(std::uint32_t, void**);
        using Lock = int (*)(void**, void*);
        void* system = nullptr;
        if (game_function<Resolve>(0x1AE90D0)(
                static_cast<std::uint32_t>(reinterpret_cast<std::uintptr_t>(studio)), &system) == 0 &&
            system) game_function<Lock>(0x1AE9240)(&scope_, system);
    }

    ~StudioLock() {
        using Unlock = int (*)(void**);
        if (scope_) game_function<Unlock>(0x1AE9290)(&scope_);
    }

    StudioLock(const StudioLock&) = delete;
    StudioLock& operator=(const StudioLock&) = delete;
    explicit operator bool() const { return scope_ != nullptr; }

private:
    void* scope_ = nullptr;
};

void* studio_bus(void* studio, const BusEffect& effect) {
    void* bus = nullptr;
    if (effect.resolved) game_function<GetBus>(0x1A98300)(studio, &effect.id, false, &bus);
    return bus;
}

void remove_effect(void* group, BusEffect& effect) {
    if (!effect.filter) return;
    if (group == effect.group) {
        float pitch = 0.0f;
        if (game_function<GetPitch>(0x1993AD0)(group, &pitch) == 0 &&
            std::abs(pitch - effect.applied_pitch) < 0.0001f) {
            game_function<SetPitch>(0x1993CE0)(group, effect.original_pitch);
        }
        game_function<RemoveDsp>(0x1993B70)(group, effect.filter);
    }
    if (game_function<ReleaseDsp>(0x19944F0)(effect.filter) == 0) {
        effect.filter = nullptr;
        effect.group = nullptr;
    }
}

bool apply_effect(void* core, void* group, BusEffect& effect, float speed) {
    float pitch = 0.0f;
    void* dsp = nullptr;
    if (game_function<GetPitch>(0x1993AD0)(group, &pitch) != 0 ||
        game_function<MakeDsp>(0x1995120)(core, lowpass, &dsp) != 0 || !dsp) return false;

    const auto cutoff = 420.0f + 1500.0f * speed;
    if (game_function<SetParameter>(0x19945B0)(dsp, cutoff_parameter, cutoff) != 0 ||
        game_function<AddDsp>(0x1993D00)(group, dsp_head, dsp) != 0) {
        game_function<ReleaseDsp>(0x19944F0)(dsp);
        return false;
    }
    const auto shifted = pitch * speed;
    if (game_function<SetPitch>(0x1993CE0)(group, shifted) != 0) {
        game_function<RemoveDsp>(0x1993B70)(group, dsp);
        game_function<ReleaseDsp>(0x19944F0)(dsp);
        return false;
    }
    effect.group = group;
    effect.filter = dsp;
    effect.original_pitch = pitch;
    effect.applied_pitch = shifted;
    return true;
}

void update_effects(void* studio, float speed) {
    if (active_studio && active_studio != studio) return;
    if (speed == 1.0f && !active_studio) return;
    if (!active_studio) {
        auto& player_car = effects.front();
        if (game_function<LookupId>(0x1A99830)(studio, effects_buses[0], &player_car.id) != 0) return;
        player_car.resolved = true;
        active_studio = studio;
    }

    const auto now = GetTickCount64();
    if (speed == mixed_speed && now < next_scan) return;
    next_scan = now + 150;
    mixed_speed = speed;

    void* core = nullptr;
    void* master = nullptr;
    if (game_function<GetObject>(0x1A98080)(studio, &core) != 0 || !core ||
        game_function<GetObject>(0x19954E0)(core, &master) != 0 || !master) return;

    unsigned adjusted = 0;
    bool pending = false;
    for (std::size_t n = 0; n < effects.size(); ++n) {
        auto& effect = effects[n];
        if (speed == 1.0f && !effect.filter) continue;
        if (!effect.resolved) {
            effect.resolved = game_function<LookupId>(0x1A99830)(studio, effects_buses[n], &effect.id) == 0;
        }
        auto* bus = studio_bus(studio, effect);
        StudioLock lock(studio);
        if (!lock) {
            pending |= effect.filter != nullptr;
            continue;
        }
        auto* group = bus ? bus_input_group(bus) : nullptr;
        if (group && !contains_group(master, group)) group = nullptr;

        if (effect.filter && (speed == 1.0f || effect.group != group ||
                              effect.applied_pitch != effect.original_pitch * speed)) {
            remove_effect(group, effect);
        }
        pending |= effect.filter != nullptr;
        if (group && speed != 1.0f && !effect.filter && apply_effect(core, group, effect, speed)) ++adjusted;
    }

    if (speed == 1.0f && !pending) {
        if (reported_effect) platform->log(owner, "Restored normal pitch and removed the wheel's low-pass filters.");
        reported_effect = false;
        active_studio = nullptr;
        effects = {};
    }
    if (adjusted && !reported_effect) {
        platform->log(owner, "Applied slowdown pitch and low-pass to the game effects mixer.");
        reported_effect = true;
    }
}

int studio_tick(void* studio) {
    const auto result = original_update(studio);
    if (result == 0) update_effects(studio, requested_speed.load(std::memory_order_relaxed));
    return result;
}

bool checked_audio_routines() {
    // Native Studio functions and the Core C entry points on this game build.
    constexpr struct { std::uintptr_t address; const char* bytes; } checks[] = {
        {0x1A99830, "\x40\x53\x55\x56\x41\x56\x48\x81"},
        {0x1A98300, "\x40\x53\x55\x56\x41\x56\x41\x57"},
        {0x1AE9070, "\x4c\x8d\x0d\x89\xf6\xc3\x01\x0f"},
        {0x1AE90D0, "\x85\xc9\x74\x2d\xc1\xe9\x05\x83"},
        {0x1AE9240, "\x48\x89\x5c\x24\x08\x57\x48\x83"},
        {0x1AE9290, "\x40\x53\x48\x83\xec\x20\x48\x8b"},
        {0x19954E0, "\x48\x8b\x05\x49\x69\x5d\x01\x4c"},
        {0x19939E0, "\x48\x85\xc9\x75\x04\x8d\x41\x22"},
        {0x1993A70, "\x48\x85\xc9\x75\x04\x8d\x41\x22"},
        {0x1B0BB8B, "\x48\x8B\x81\x20\x01\x00\x00\x48"},
        {0x1A98080, "\x48\x89\x5C\x24\x18\x48\x89\x74"},
        {0x1995120, "\x48\x8B\x05\x09\x6D\x5D\x01\x4C"},
        {0x1993AD0, "\x48\x85\xC9\x75\x04\x8D\x41\x22"},
        {0x1993CE0, "\x48\x85\xC9\x75\x04\x8D\x41\x22"},
        {0x19945B0, "\x48\x85\xC9\x75\x04\x8D\x41\x22"},
        {0x1993D00, "\x48\x85\xC9\x75\x04\x8D\x41\x22"},
        {0x1993B70, "\x48\x85\xC9\x75\x04\x8D\x41\x22"},
        {0x19944F0, "\x48\x85\xC9\x75\x04\x8D\x41\x22"},
    };
    for (const auto& check : checks) {
        if (std::memcmp(game_base + check.address, check.bytes, 8) != 0) return false;
    }
    return true;
}

} // namespace

void install_slow_audio(const FH2ModApi* api, FH2Mod* mod, char* game) {
    platform = api;
    owner = mod;
    game_base = game;
    if (!checked_audio_routines()) {
        api->log(mod, "Wheel audio effects disabled because the game's FMOD routines could not be verified.");
        return;
    }
    // The platform validates the original prologue and chains existing Studio update hooks.
    auto* hook = api->hook_function(mod, "Update wheel effects on the audio thread",
                                   game + studio_update, reinterpret_cast<void*>(studio_tick),
                                   reinterpret_cast<void**>(&original_update));
    if (!hook || !api->enable_hooks(mod, hook)) {
        api->log(mod, "Wheel audio effects disabled because the FMOD update hook could not be installed.");
    }
}

void set_slow_audio(float speed) {
    requested_speed.store(speed, std::memory_order_relaxed);
}

} // namespace radio_wheel
