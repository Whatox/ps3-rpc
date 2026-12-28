#pragma once
#include "ps3_client.h"
#include <string>
#include <vector>

struct AppConfig {
    std::string discord_app_id;
    int mode = 1;

    std::string manual_game;
    std::string manual_title_id;
    std::string manual_state;
    std::string manual_image_url;

    std::string ps3_ip;
    int poll_interval_sec = 5;
    bool show_temps = true;

    bool show_timer = true;
    bool minimize_to_tray = true;
    bool autostart_windows = false;
};

namespace config {

std::wstring config_file_path();
AppConfig load();
void save(const AppConfig& cfg);
bool set_windows_autostart(bool enable);
bool is_windows_autostart_enabled();

std::vector<PS3GamePreset> load_custom_games();
void save_custom_game(const PS3GamePreset& game);

}
