#pragma once
#include <string>
#include <vector>

struct PS3GamePreset {
    std::string title;
    std::string title_id;
};

struct PS3Status {
    bool online = false;
    bool in_game = false;
    std::string title_id;
    std::string game_title;
    int cpu_temp_c = -1;
    int rsx_temp_c = -1;
    std::string error;
};

namespace ps3 {

const std::vector<PS3GamePreset>& builtin_games();

std::vector<PS3GamePreset> filter_games(const std::vector<PS3GamePreset>& all_games, const std::string& query);

std::string default_ps3_logo_url();
std::string cover_url_for_title_id(const std::string& title_id);

std::string resolve_cover_url(const std::string& title_id);

PS3Status parse_webman_cpursx_html(const std::string& html);

PS3Status fetch_webman_status(const std::string& ip, int timeout_ms = 2500);

}
