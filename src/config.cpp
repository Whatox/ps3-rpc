#include "config.h"
#include "utf8_util.h"
#include <windows.h>
#include <fstream>

namespace config {

namespace {
std::wstring get_exe_path() {
    wchar_t buf[MAX_PATH] = {};
    GetModuleFileNameW(nullptr, buf, MAX_PATH);
    return buf;
}

std::string read_ini_str(const std::wstring& path, const wchar_t* section, const wchar_t* key, const std::string& def) {
    wchar_t buf[1024] = {};
    std::wstring wdef = utf8::utf8_to_wide(def);
    GetPrivateProfileStringW(section, key, wdef.c_str(), buf, static_cast<DWORD>(std::size(buf)), path.c_str());
    return utf8::wide_to_utf8(buf);
}

int read_ini_int(const std::wstring& path, const wchar_t* section, const wchar_t* key, int def) {
    return static_cast<int>(GetPrivateProfileIntW(section, key, def, path.c_str()));
}

void write_ini_str(const std::wstring& path, const wchar_t* section, const wchar_t* key, const std::string& val) {
    std::wstring wval = utf8::utf8_to_wide(val);
    WritePrivateProfileStringW(section, key, wval.c_str(), path.c_str());
}

void write_ini_int(const std::wstring& path, const wchar_t* section, const wchar_t* key, int val) {
    WritePrivateProfileStringW(section, key, std::to_wstring(val).c_str(), path.c_str());
}
}

std::wstring config_file_path() {
    std::wstring exe = get_exe_path();
    size_t slash = exe.find_last_of(L"\\/");
    if (slash != std::wstring::npos) {
        return exe.substr(0, slash + 1) + L"config.ini";
    }
    return L"config.ini";
}

AppConfig load() {
    AppConfig cfg;
    std::wstring path = config_file_path();
    cfg.discord_app_id    = read_ini_str(path, L"Discord", L"AppId", cfg.discord_app_id);
    cfg.mode              = read_ini_int(path, L"General", L"Mode", cfg.mode);
    cfg.manual_game       = read_ini_str(path, L"Manual", L"Game", cfg.manual_game);
    cfg.manual_title_id   = read_ini_str(path, L"Manual", L"TitleId", cfg.manual_title_id);
    cfg.manual_state      = read_ini_str(path, L"Manual", L"State", cfg.manual_state);
    cfg.manual_image_url  = read_ini_str(path, L"Manual", L"ImageUrl", cfg.manual_image_url);
    cfg.ps3_ip            = read_ini_str(path, L"Auto", L"PS3Ip", cfg.ps3_ip);
    cfg.poll_interval_sec = read_ini_int(path, L"Auto", L"PollInterval", cfg.poll_interval_sec);
    if (cfg.poll_interval_sec < 2) cfg.poll_interval_sec = 2;
    if (cfg.poll_interval_sec > 60) cfg.poll_interval_sec = 60;
    cfg.show_temps        = read_ini_int(path, L"Auto", L"ShowTemps", 1) != 0;
    cfg.show_timer        = read_ini_int(path, L"General", L"ShowTimer", 1) != 0;
    cfg.minimize_to_tray  = read_ini_int(path, L"General", L"MinimizeToTray", 1) != 0;
    cfg.autostart_windows = is_windows_autostart_enabled();
    return cfg;
}

void save(const AppConfig& cfg) {
    std::wstring path = config_file_path();
    write_ini_str(path, L"Discord", L"AppId", cfg.discord_app_id);
    write_ini_int(path, L"General", L"Mode", cfg.mode);
    write_ini_str(path, L"Manual", L"Game", cfg.manual_game);
    write_ini_str(path, L"Manual", L"TitleId", cfg.manual_title_id);
    write_ini_str(path, L"Manual", L"State", cfg.manual_state);
    write_ini_str(path, L"Manual", L"ImageUrl", cfg.manual_image_url);
    write_ini_str(path, L"Auto", L"PS3Ip", cfg.ps3_ip);
    write_ini_int(path, L"Auto", L"PollInterval", cfg.poll_interval_sec);
    write_ini_int(path, L"Auto", L"ShowTemps", cfg.show_temps ? 1 : 0);
    write_ini_int(path, L"General", L"ShowTimer", cfg.show_timer ? 1 : 0);
    write_ini_int(path, L"General", L"MinimizeToTray", cfg.minimize_to_tray ? 1 : 0);
}

bool set_windows_autostart(bool enable) {
    HKEY hKey = nullptr;
    if (RegOpenKeyExW(HKEY_CURRENT_USER, L"Software\\Microsoft\\Windows\\CurrentVersion\\Run", 0, KEY_SET_VALUE, &hKey) != ERROR_SUCCESS) {
        return false;
    }
    bool ok = false;
    if (enable) {
        std::wstring cmd = L"\"" + get_exe_path() + L"\" --minimized";
        ok = (RegSetValueExW(
            hKey,
            L"PS3DiscordRPC",
            0,
            REG_SZ,
            reinterpret_cast<const BYTE*>(cmd.c_str()),
            static_cast<DWORD>((cmd.size() + 1) * sizeof(wchar_t))
        ) == ERROR_SUCCESS);
    } else {
        LSTATUS st = RegDeleteValueW(hKey, L"PS3DiscordRPC");
        ok = (st == ERROR_SUCCESS || st == ERROR_FILE_NOT_FOUND);
    }
    RegCloseKey(hKey);
    return ok;
}

bool is_windows_autostart_enabled() {
    HKEY hKey = nullptr;
    if (RegOpenKeyExW(HKEY_CURRENT_USER, L"Software\\Microsoft\\Windows\\CurrentVersion\\Run", 0, KEY_QUERY_VALUE, &hKey) != ERROR_SUCCESS) {
        return false;
    }
    DWORD type = 0;
    DWORD size = 0;
    bool exists = (RegQueryValueExW(hKey, L"PS3DiscordRPC", nullptr, &type, nullptr, &size) == ERROR_SUCCESS);
    RegCloseKey(hKey);
    return exists;
}

std::wstring custom_games_path() {
    std::wstring exe = get_exe_path();
    size_t slash = exe.find_last_of(L"\\/");
    if (slash != std::wstring::npos) {
        return exe.substr(0, slash + 1) + L"my_games.txt";
    }
    return L"my_games.txt";
}

std::vector<PS3GamePreset> load_custom_games() {
    std::vector<PS3GamePreset> out;
    std::wstring wpath = custom_games_path();
    std::ifstream ifs(utf8::wide_to_utf8(wpath));
    if (!ifs.is_open()) return out;

    std::string line;
    while (std::getline(ifs, line)) {
        line = utf8::trim(line);
        if (line.empty()) continue;
        size_t sep = line.find('|');
        PS3GamePreset g;
        if (sep != std::string::npos) {
            g.title = utf8::trim(line.substr(0, sep));
            g.title_id = utf8::to_upper_ascii(utf8::trim(line.substr(sep + 1)));
        } else {
            g.title = line;
        }
        if (!g.title.empty()) {
            out.push_back(std::move(g));
        }
    }
    return out;
}

void save_custom_game(const PS3GamePreset& game) {
    std::string clean_title = utf8::trim(game.title);
    if (clean_title.empty()) return;
    std::string clean_id = utf8::to_upper_ascii(utf8::trim(game.title_id));

    auto list = load_custom_games();
    for (auto& g : list) {
        if (g.title == clean_title) {
            g.title_id = clean_id;
            std::ofstream ofs(utf8::wide_to_utf8(custom_games_path()), std::ios::trunc);
            for (const auto& item : list) {
                ofs << item.title << "|" << item.title_id << "\n";
            }
            return;
        }
    }
    list.insert(list.begin(), PS3GamePreset{ clean_title, clean_id });
    std::ofstream ofs(utf8::wide_to_utf8(custom_games_path()), std::ios::trunc);
    for (const auto& item : list) {
        ofs << item.title << "|" << item.title_id << "\n";
    }
}

}
