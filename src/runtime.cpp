#include "runtime.hpp"

#include "fh2mod.h"
#include "fh2mod_hud.h"
#include "selection.hpp"
#include "slow_audio.hpp"
#include "station_catalog.hpp"
#include "wheel_hud.hpp"

#include <windows.h>
#include <xinput.h>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <mutex>
#include <string>

namespace radio_wheel {
namespace {

// The controller and simulation paths are documented in the FH2 Modding Guide.
// The radio paths are the native RadioIsStationUnlocked and RadioSetStation states.
constexpr std::uintptr_t controller_update_site = 0x226893;
constexpr std::uintptr_t read_pad_site = 0x1075580;
constexpr std::uintptr_t forza_global = 0x34ABA60;
constexpr std::uintptr_t radio_owner_global = 0x34C0F40;
constexpr std::uintptr_t audio_global = 0x365A298;
constexpr std::uintptr_t radio_getter = 0x766C70;
constexpr std::uintptr_t radio_tuner = 0x65B310;
constexpr std::uintptr_t radio_lock_check = 0x668810;
constexpr std::uintptr_t speed_setter = 0x2F6800;
constexpr std::uintptr_t controller_active = 0xAB28;
constexpr int no_slot = -1;
constexpr float speeds[] = {0.25f, 0.50f, 0.75f};

constexpr std::array<Station, stock_station_count> stock{{
    {"Radio Off", "StationOff", 0},
    {"Horizon Pulse", "Horizon Pulse", 1},
    {"Bass Arena", "Bass Arena", 2},
    {"Horizon XS", "Horizon XS", 3},
    {"Radio Levante", "Radio Levante", 4},
    {"Hospital Records", "Hospital Records", 5},
    {"Ninja Tune", "Ninja Tune", 6},
    {"Innovative Leisure", "Innovative Leisure", 7},
}};

// The game uses the VC11 std::string layout on these StateFlow call paths.
// The callee copies the borrowed argument before constructing its own string.
struct GameString {
    union {
        char small[16];
        const char* large;
    } data{};
    std::size_t length = 0;
    std::size_t capacity = 15;

    explicit GameString(const char* name) {
        length = std::strlen(name);
        if (length < sizeof data.small) {
            std::memcpy(data.small, name, length + 1);
        } else {
            data.large = name;
            capacity = length;
        }
    }
};

struct RadioRef {
    char* module = nullptr;
    char* control = nullptr;
};

using ReadPad = DWORD (*)(DWORD, std::uint64_t, XINPUT_STATE*);
using ControllerUpdate = void (*)(char*, float);

const FH2ModApi* api;
FH2Mod* mod;
const FH2HudInterface* hud;
char* game;
ReadPad original_read;
ControllerUpdate original_update;
void* (*volatile copy_memory)(void*, const void*, std::size_t) = std::memcpy;

Selection selection;
Stations stations{};
std::vector<StationLogo> custom_stations;
std::size_t station_count = 0;
std::size_t entry_index = 0;
std::size_t tuned_index = 0;
char* entry_radio = nullptr;
char* speed_owner = nullptr;
bool slow_motion_ready = false;
float previous_speed = 1.0f;
float applied_speed = 1.0f;
int selected_slot = no_slot;
int last_slot = no_slot;
WORD binding = XINPUT_GAMEPAD_LEFT_SHOULDER;
bool evaluating_pad = false;
bool pad_seen = false;
bool focus = false;
bool free_roam = false;
bool capture_activation = false;
bool capture_camera = false;
bool require_release = false;
bool suppress_until_release = false;
bool wheel_open = false;
uint32_t hud_flags = 0;

using RadioPropertyChanged = void (*)(char*, void*);

struct NowPlaying {
    char station[256]{};
    char track[256]{};
    char artist[256]{};
};

std::mutex metadata_mutex;
NowPlaying now_playing;
NowPlaying displayed_metadata;
ULONGLONG metadata_fade_start = 0;
ULONGLONG next_metadata_refresh = 0;

bool safe_copy(void* dst, const void* src, std::size_t size) {
    if (!src) return false;
    __try {
        copy_memory(dst, src, size);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

template<class T>
T read(const char* address, std::uintptr_t offset = 0) {
    T value{};
    if (address) safe_copy(&value, address + offset, sizeof value);
    return value;
}

template<std::size_t Size>
bool matches(std::uintptr_t rva, const char (&expected)[Size]) {
    char actual[Size - 1];
    return safe_copy(actual, game + rva, sizeof actual) &&
           std::memcmp(actual, expected, sizeof actual) == 0;
}

void copy_hud_text(char* control, std::uintptr_t field, char (&output)[256]) {
    const auto value = read<char*>(control, field);
    const auto length = read<int>(value, 0x30);
    wchar_t text[85];
    if (length <= 0 || !safe_copy(text, read<char*>(value, 0x28),
                                   sizeof(wchar_t) * (std::min)(length, 85))) return;
    const auto bytes = WideCharToMultiByte(CP_UTF8, 0, text, (std::min)(length, 85),
                                           output, sizeof output - 1, nullptr, nullptr);
    output[bytes] = 0;
}

template<int Property>
struct ObserveRadioProperty {
    static inline RadioPropertyChanged original;

    static void changed(char* control, void* property) {
        NowPlaying snapshot;
        copy_hud_text(control, 0x120, snapshot.station);
        copy_hud_text(control, 0x128, snapshot.artist);
        copy_hud_text(control, 0x130, snapshot.track);
        {
            std::lock_guard lock(metadata_mutex);
            now_playing = snapshot;
        }
        original(control, property);
    }
};

template<int Property, std::size_t Size>
void observe_property(std::uintptr_t site, const char (&bytes)[Size]) {
    if (!matches(site, bytes)) return;
    auto* hook = api->hook_call(mod, "Read radio now-playing metadata", game + site,
                                 reinterpret_cast<void*>(ObserveRadioProperty<Property>::changed),
                                 reinterpret_cast<void**>(&ObserveRadioProperty<Property>::original));
    if (hook) api->enable_hooks(mod, hook);
}

void reset_metadata() {
    displayed_metadata = {};
    metadata_fade_start = 0;
    next_metadata_refresh = 0;
}

void refresh_metadata() {
    if (!wheel_open) return;
    const auto now = GetTickCount64();
    if (now >= next_metadata_refresh) {
        next_metadata_refresh = now + 100;
        NowPlaying snapshot;
        {
            std::lock_guard lock(metadata_mutex);
            snapshot = now_playing;
        }
        const auto& station = stations[tuned_index];
        const bool complete = station.badge != 0 && snapshot.track[0] && snapshot.artist[0] &&
                              std::strcmp(station.key, snapshot.station) == 0;
        if (complete && (std::strcmp(snapshot.track, displayed_metadata.track) != 0 ||
                         std::strcmp(snapshot.artist, displayed_metadata.artist) != 0)) {
            set_metadata_opacity(*hud, mod, 0.0f);
            displayed_metadata = snapshot;
            hud->set_hud_canvas_text(mod, track_text, snapshot.track);
            hud->set_hud_canvas_text(mod, artist_text, snapshot.artist);
            // Give the HUD's throttled text bindings time to apply both values.
            metadata_fade_start = now + 120;
        }
    }

    if (metadata_fade_start && now >= metadata_fade_start) {
        const auto elapsed = now - metadata_fade_start;
        const float opacity = static_cast<float>((std::min)(elapsed / 10, 15ULL)) / 15.0f;
        set_metadata_opacity(*hud, mod, opacity);
        if (opacity == 1.0f) metadata_fade_start = 0;
    }
}

RadioRef acquire_radio() {
    RadioRef radio;
    char* owner = read<char*>(game, radio_owner_global);
    if (!owner || !read<char*>(owner, 8)) return radio;
    __try {
        reinterpret_cast<void (*)(char*, RadioRef*)>(game + radio_getter)(owner, &radio);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        radio = {};
    }
    return radio;
}

void release_radio(RadioRef radio) {
    if (!radio.control) return;
    __try {
        auto* counts = reinterpret_cast<volatile LONG*>(radio.control + 8);
        if (InterlockedDecrement(counts) != 0) return;
        auto** methods = *reinterpret_cast<void (***)(void*)>(radio.control);
        methods[0](radio.control);
        if (InterlockedDecrement(counts + 1) == 0) methods[1](radio.control);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        api->log(mod, "Could not release the radio module reference.");
    }
}

bool station_is_locked(char* radio, const char* name) {
    GameString argument(name);
    __try {
        return reinterpret_cast<bool (*)(char*, GameString*)>(game + radio_lock_check)(
            radio, &argument);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return true;
    }
}

bool tune(char* radio, std::size_t index) {
    if (!radio || index >= station_count) return false;
    char* audio = read<char*>(game, audio_global);
    char* table = read<char*>(audio);
    if (read<char*>(table, 0x128) != game + 0xF773D0) return false;
    GameString argument(stations[index].key);
    __try {
        reinterpret_cast<void (*)(char*, GameString*)>(game + radio_tuner)(radio, &argument);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        api->log(mod, "The game rejected the request to tune the radio.");
        return false;
    }
}

bool has_xbox_music(char* radio) {
    // The native station map is keyed by station number. Xbox Music Radio can
    // populate it at startup or on the first stock station change.
    constexpr int xbox_station_id = 8;
    auto* head = read<char*>(radio, 0x68);
    auto* node = read<char*>(head, 0x08);
    for (unsigned depth = 0; node && node != head && depth < 32; ++depth) {
        const auto key = read<int>(node, 0x20);
        if (key == xbox_station_id) {
            char name[11]{};
            return read<std::size_t>(node, 0x38) == 10 &&
                   read<std::size_t>(node, 0x40) == 15 &&
                   safe_copy(name, node + 0x28, 10) && std::strcmp(name, "Xbox Music") == 0;
        }
        node = read<char*>(node, key < xbox_station_id ? 0x10 : 0x00);
    }
    return false;
}

std::size_t read_stations(char* radio) {
    stations = {};
    station_count = 0;
    if (!radio || !read<char*>(radio, 0x60)) return max_stations;
    std::size_t current = max_stations;
    const auto length = read<std::size_t>(radio, 0x88);
    const auto capacity = read<std::size_t>(radio, 0x90);
    char name[256]{};
    if (length >= sizeof name || capacity < length) return current;
    const char* data = capacity >= 16 ? read<char*>(radio, 0x78) : radio + 0x78;
    if (!safe_copy(name, data, length)) return current;

    const auto add = [&](const Station& station) {
        const bool active = std::strcmp(station.key, name) == 0;
        if (station.badge != 0 && !active && station_is_locked(radio, station.key)) return false;
        if (active) current = station_count;
        stations[station_count++] = station;
        return true;
    };
    for (const auto& station : stock) add(station);
    auto badge = stock_station_count;
    if (hud->version >= 4 &&
        (std::strcmp(name, "Xbox Music") == 0 || has_xbox_music(radio))) {
        if (add({"Xbox Music", "Xbox Music", badge,
                 "/ForzaUI;component/Textures/Anthem/HUD/HUD_RadioIcon_Xbox_Music.png"})) ++badge;
    }
    const auto active_custom = std::find_if(custom_stations.begin(), custom_stations.end(),
        [&](const StationLogo& station) { return station.name == name; });
    for (auto station = custom_stations.begin(); station != custom_stations.end(); ++station) {
        if (badge == max_stations) break;
        // Reserve the last slot for the active custom station if Xbox Music
        // and the custom stations together exceed the wheel's capacity.
        if (badge == max_stations - 1 && active_custom != custom_stations.end() &&
            station < active_custom) continue;
        if (add({station->name.c_str(), station->name.c_str(), badge, station->path.c_str()})) ++badge;
    }
    return current;
}

char* game_manager() {
    char* forza = read<char*>(game, forza_global);
    char* manager = read<char*>(forza, 0x48);
    return read<char*>(manager) == game + 0x2C5F8C8 ? manager : nullptr;
}

bool in_free_roam() {
    char* manager = game_manager();
    if (!manager || read<unsigned char>(manager, 0x28)) return false;
    char* simulation = read<char*>(manager, 0x10);
    if (read<char*>(simulation) != game + 0x2C5FAE0) return false;
    char* views = read<char*>(simulation, 0x2D0);
    if (!views || views == read<char*>(simulation, 0x2D8)) return false;
    char* view = read<char*>(views);
    if (read<char*>(view) != game + 0x2C66188) return false;
    char* car = read<char*>(view, 0x20);
    return read<char*>(car) == game + 0x2C5CB80 &&
           read<int>(car, 0x4D08) == 0 && read<int>(car, 0x4F94) == 3;
}

bool write_speed(char* manager, float value) {
    __try {
        reinterpret_cast<void (*)(char*, float)>(game + speed_setter)(manager, value);
        return read<float>(manager, 0x48) == value;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        api->log(mod, "The game rejected the simulation speed change.");
        return false;
    }
}

bool begin_slow_motion() {
    if (!slow_motion_ready || api->playing_online()) return false;
    char* manager = game_manager();
    if (!manager || !read<unsigned char>(manager, 0x2C) ||
        read<unsigned char>(manager, 0x37)) return false;
    const float prior = read<float>(manager, 0x48);
    if (prior != 1.0f) return false;

    const int choice = api->get_setting(mod, "Speed");
    applied_speed = speeds[choice >= 0 && choice < 3 ? choice : 0];
    previous_speed = prior;
    if (api->playing_online() || !write_speed(manager, applied_speed)) return false;
    speed_owner = manager;
    set_slow_audio(applied_speed);
    return true;
}

void restore_speed() {
    set_slow_audio(1.0f);
    if (speed_owner && game_manager() == speed_owner &&
        read<float>(speed_owner, 0x48) == applied_speed) {
        write_speed(speed_owner, previous_speed);
    }
    speed_owner = nullptr;
}

void close_wheel(bool cancel) {
    if (!wheel_open) return;
    restore_speed();
    hud->show_hud_layer(mod, FH2_HUD_PART_INSTANT);
    wheel_open = false;
    if (cancel && tuned_index != entry_index) {
        auto radio = acquire_radio();
        if (radio.module == entry_radio) tune(radio.module, entry_index);
        release_radio(radio);
    }
    entry_radio = nullptr;
}

bool available() {
    constexpr auto needed = FH2_HUD_AVAILABLE | FH2_HUD_ON_SCREEN;
    if (!focus || !free_roam || (hud_flags & needed) != needed) return false;
    if (!wheel_open) return true;
    if (hud_flags & (FH2_HUD_TAKEN | FH2_HUD_LAPSED)) return false;
    // Normal-speed wheels never own the simulation clock. If online play starts
    // during an offline hold, cancel and restore the clock before accepting input.
    return !speed_owner || (!api->playing_online() && game_manager() == speed_owner &&
                            read<float>(speed_owner, 0x48) == applied_speed);
}

void cancel_input() {
    selection.tick({std::chrono::steady_clock::now(), false, false, 0, 0, 0, 0});
    close_wheel(true);
    suppress_until_release |= capture_activation;
    capture_activation = false;
    capture_camera = false;
    require_release = true;
}

DWORD read_pad(DWORD slot, std::uint64_t id, XINPUT_STATE* output) {
    const auto result = original_read(slot, id, output);
    if (!evaluating_pad || static_cast<int>(slot) != selected_slot || result != 0 || !output)
        return result;
    pad_seen = true;
    auto& pad = output->Gamepad;
    if (!capture_activation && !wheel_open && !suppress_until_release) {
        binding = api->get_setting(mod, "Activation") == 1
                      ? XINPUT_GAMEPAD_DPAD_LEFT : XINPUT_GAMEPAD_LEFT_SHOULDER;
    }
    const bool held = (pad.wButtons & binding) != 0;
    if (!available() || (pad.wButtons & XINPUT_GAMEPAD_START) != 0) {
        cancel_input();
        return result;
    }
    if (require_release) {
        if (held) {
            if (suppress_until_release) pad.wButtons &= static_cast<WORD>(~binding);
            return result;
        }
        suppress_until_release = false;
        require_release = false;
    }

    auto current = entry_index;
    if (held && !capture_activation && !wheel_open) {
        if ((pad.wButtons & (XINPUT_GAMEPAD_DPAD_UP | XINPUT_GAMEPAD_DPAD_DOWN |
                            XINPUT_GAMEPAD_DPAD_RIGHT)) != 0 && binding == XINPUT_GAMEPAD_DPAD_LEFT)
            return result;
        auto radio = acquire_radio();
        current = read_stations(radio.module);
        if (current < station_count) {
            entry_index = current;
            entry_radio = radio.module;
        }
        release_radio(radio);
    }
    const float x = pad.sThumbRX / 32768.0f;
    const float y = pad.sThumbRY / 32768.0f;
    const bool can_select = !held || current < station_count;
    const auto count = station_count ? station_count : stock.size();
    const auto update = selection.tick({std::chrono::steady_clock::now(), can_select,
                                       held, x, y, current, count});
    capture_activation = held && can_select;
    if (capture_activation) pad.wButtons &= static_cast<WORD>(~binding);
    if (update.action == Action::tap) pad.wButtons |= binding;

    switch (update.action) {
    case Action::open: {
        const auto radio = acquire_radio();
        const bool same_radio = radio.module && radio.module == entry_radio;
        release_radio(radio);
        if (!same_radio || !show_hud(*hud, mod, stations, station_count, entry_index) ||
            !(api->playing_online() || begin_slow_motion())) {
            hud->show_hud_layer(mod, FH2_HUD_PART_INSTANT);
            cancel_input();
            break;
        }
        tuned_index = entry_index;
        reset_metadata();
        wheel_open = true;
        capture_camera = true;
        static bool logged_online_open = false;
        if (!logged_online_open && !speed_owner && api->playing_online()) {
            api->log(mod, "Opened the radio wheel in online free roam at normal speed.");
            logged_online_open = true;
        }
        break;
    }
    case Action::preview: {
        const auto radio = acquire_radio();
        const auto index = *update.station;
        const bool tuned = radio.module == entry_radio && tune(radio.module, index);
        release_radio(radio);
        if (tuned) {
            tuned_index = index;
            reset_metadata();
            highlight(*hud, mod, stations, index);
        } else {
            cancel_input();
        }
        break;
    }
    case Action::keep:
        close_wheel(false);
        break;
    case Action::cancel:
        close_wheel(true);
        break;
    default:
        break;
    }

    if (!wheel_open && std::hypot(x, y) < 0.25f) capture_camera = false;
    if (capture_camera) pad.sThumbRX = pad.sThumbRY = 0;
    return result;
}

void controller_update(char* manager, float frame_seconds) {
    const auto active = reinterpret_cast<std::uintptr_t>(read<char*>(manager, controller_active));
    const auto first = reinterpret_cast<std::uintptr_t>(manager) + 0x10;
    selected_slot = no_slot;
    if (active >= first && active - first < (8 * 0x1300) && (active - first) % 0x1300 == 0) {
        selected_slot = static_cast<int>((active - first) / 0x1300);
    }
    DWORD foreground_process = 0;
    GetWindowThreadProcessId(GetForegroundWindow(), &foreground_process);
    focus = foreground_process == GetCurrentProcessId();
    free_roam = in_free_roam();
    hud_flags = hud->hud_status(mod);
    if (selected_slot != last_slot || !available()) cancel_input();
    last_slot = selected_slot;

    pad_seen = false;
    evaluating_pad = true;
    original_update(manager, frame_seconds);
    evaluating_pad = false;
    if (!pad_seen) cancel_input();
    refresh_metadata();
}

void load_custom_stations() {
    if (hud->version < 4 || !api->game_dir || !api->game_dir[0]) return;

    for (auto& entry : read_station_logos(api->game_dir)) {
        // Xbox Music is offered based on the live native station list.
        if (entry.name == "Xbox Music") continue;
        const auto known = [&](const char* key) { return entry.name == key; };
        if (std::any_of(stock.begin(), stock.end(), [&](const Station& station) { return known(station.key); }) ||
            std::any_of(custom_stations.begin(), custom_stations.end(),
                        [&](const StationLogo& station) { return known(station.name.c_str()); })) continue;
        if (custom_stations.size() == max_stations - stock_station_count) {
            api->log(mod, "Radio wheel reached its custom station limit.");
            break;
        }
        const auto line = "Radio wheel discovered custom station " + entry.name + ".";
        api->log(mod, line.c_str());
        custom_stations.push_back(std::move(entry));
    }
}

template<std::size_t Size>
bool check_native(std::uintptr_t site, const char (&bytes)[Size], const char* message) {
    if (matches(site, bytes)) return true;
    api->log(mod, message);
    return false;
}

DWORD WINAPI install_hooks(void*) {
    game = static_cast<char*>(api->wait_for_code(INFINITE));
    if (!game) return 0;
    // The platform validates each original CALL and chains other platform detours.
    // Validate the surrounding ReadPad instructions and the routines called directly.
    // Check inside the station query so Xbox Music Radio can hook its entry for tracing.
    if (!check_native(read_pad_site - 9, "\x4C\x8D\x45\xC0\x4C\x03\xC0\x8B\xCF",
                      "Radio wheel could not verify the controller read.") ||
        !check_native(radio_getter, "\x40\x53\x48\x83\xEC\x30\x48\x8B\x49\x08",
                      "Radio wheel could not verify the radio module lookup.") ||
        !check_native(radio_tuner, "\x40\x53\x48\x83\xEC\x40\x48\x8B\x1D\x7B\xEF\xFF\x02",
                      "Radio wheel could not verify station tuning. Another radio plugin may be active.") ||
        !check_native(radio_lock_check + 0x39, "\xE8\x82\x39\xBC\xFF\x48\x8B\x4F\x60\x48\x8D\x54\x24\x20",
                      "Radio wheel could not verify the station lock check.") ||
        !check_native(0xF773D0, "\x48\x89\x54\x24\x10\x55\x56\x57\x48\x83\xEC\x60",
                      "Radio wheel could not verify the audio station command.")) return 0;
    if (!api->playing_online()) {
        slow_motion_ready = check_native(speed_setter,
            "\x40\x53\x48\x83\xEC\x20\x48\x8B\xD9\xE8\x82\x15\xCD\x00",
            "Radio wheel could not verify the offline simulation speed setter.");
    }
    load_custom_stations();
    auto* pad_hook = api->hook_call(mod, "Read radio wheel controller state", game + read_pad_site,
                                  reinterpret_cast<void*>(read_pad), reinterpret_cast<void**>(&original_read));
    auto* update_hook = api->hook_call(mod, "Update radio wheel", game + controller_update_site,
                                     reinterpret_cast<void*>(controller_update),
                                     reinterpret_cast<void**>(&original_update));
    if (!pad_hook || !update_hook || !api->enable_hooks(mod, nullptr)) {
        api->log(mod, "Radio wheel disabled because its controller hooks could not be installed.");
        return 0;
    }
    // ArtistName, StationName and TrackName changes on the native radio HUD.
    observe_property<0>(0x78CD66, "\xE8\xE5\x64\xFF\xFF");
    observe_property<1>(0x78CDEF, "\xE8\x5C\x64\xFF\xFF");
    observe_property<2>(0x78CE78, "\xE8\xD3\x63\xFF\xFF");
    if (slow_motion_ready && !api->playing_online()) install_slow_audio(api, mod, game);
    api->log(mod, api->playing_online() ? "Radio wheel ready for online free roam at normal speed."
                                        : "Radio wheel ready for offline free roam.");
    return 0;
}

} // namespace

void start_runtime(const FH2ModApi* platform, FH2Mod* handle) {
    api = platform;
    mod = handle;
    hud = static_cast<const FH2HudInterface*>(api->get_interface(FH2_HUD_INTERFACE, 3));
    if (!hud || hud->version < 3 || !register_hud(*hud, mod)) {
        api->log(mod, "Radio wheel disabled because the FH2 Mod Platform HUD canvas is unavailable.");
        return;
    }
    HANDLE worker = CreateThread(nullptr, 0, install_hooks, nullptr, 0, nullptr);
    if (worker) CloseHandle(worker);
    else api->log(mod, "Radio wheel disabled because its setup thread could not start.");
}

} // namespace radio_wheel
