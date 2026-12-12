#include "fh2mod.h"

#include <windows.h>

#include <filesystem>

namespace {

std::filesystem::path settings_file;

constexpr const char* activation_choices[] = {"LB", "D-pad Left"};
constexpr const char* speed_choices[] = {"25%", "50%", "75%"};

void on_updates_changed(void*, const char*, int value) {
    WritePrivateProfileStringW(L"Updates", L"Check", value ? L"1" : L"0",
                               settings_file.c_str());
}

void add_choice(const FH2ModApi* api, FH2Mod* mod, const char* key,
                const char* label, const char* const* choices, uint32_t count) {
    FH2Setting row{};
    row.size = sizeof row;
    row.key = key;
    row.label = label;
    row.kind = FH2_SETTING_CHOICE;
    row.choices = choices;
    row.choice_count = count;
    api->add_setting(mod, &row);
}

} // namespace

FH2MOD_EXPORT int fh2mod_init(const FH2ModApi* api) {
    wchar_t executable[32768];
    const auto length = GetModuleFileNameW(nullptr, executable, ARRAYSIZE(executable));
    if (length == 0 || length >= ARRAYSIZE(executable)) return 0;
    settings_file = std::filesystem::path(executable).parent_path() /
                    L"fh2-mods" / L"FH2RadioWheel.ini";
    const bool check_updates =
        GetPrivateProfileIntW(L"Updates", L"Check", 1, settings_file.c_str()) != 0;

    FH2ModInfo info{};
    info.size = sizeof info;
    info.name = "FH2 Radio Wheel";
    info.version = RADIO_WHEEL_VERSION;
    info.github_repo = "suderek22/FH2-RadioWheel";
    info.platform_version = "2.9.2";
    info.check_updates = check_updates;
    info.description = "Select a radio station using the controller's right stick.";
    info.offline_only = 1;

    FH2Mod* mod = api->register_mod(&info);
    if (!mod) return 0;
    if (api->api_version < 9) {
        api->log(mod, "FH2 Radio Wheel requires FH2 Mod Platform 2.9.2 or newer.");
        return 0;
    }

    add_choice(api, mod, "Activation", "Hold to open", activation_choices,
               ARRAYSIZE(activation_choices));
    add_choice(api, mod, "Speed", "Offline simulation speed", speed_choices,
               ARRAYSIZE(speed_choices));

    FH2Setting updates{};
    updates.size = sizeof updates;
    updates.key = "CheckUpdates";
    updates.label = "Check for updates";
    updates.description = "Check this mod's GitHub releases when the game starts.";
    updates.value = check_updates;
    updates.needs_restart = 1;
    updates.on_change = on_updates_changed;
    api->add_setting(mod, &updates);

    api->log(mod, "The radio wheel is off while the game integration is being verified.");
    return 0;
}
