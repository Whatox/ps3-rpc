#include "config.h"
#include "discord_ipc.h"
#include "ps3_client.h"
#include "ui_theme.h"
#include "utf8_util.h"

#include <windows.h>
#include <commctrl.h>
#include <shellapi.h>
#include <uxtheme.h>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <ctime>
#include <mutex>
#include <string>
#include <thread>
#include <unordered_map>
#include <vector>

namespace {

constexpr UINT WM_APP_TRAY          = WM_APP + 1;
constexpr UINT WM_APP_STATUS_UPDATE = WM_APP + 2;
constexpr UINT WM_APP_TEST_RESULT   = WM_APP + 3;

constexpr int WIN_CLIENT_W = 460;
constexpr int WIN_CLIENT_H = 636;

enum ControlID {
    IDC_SEG_AUTO = 101,
    IDC_SEG_MANUAL,

    IDC_EDIT_SEARCH,
    IDC_COMBO_PRESETS,
    IDC_EDIT_GAME,
    IDC_EDIT_TITLE_ID,
    IDC_BTN_SAVE_GAME,
    IDC_EDIT_STATE,
    IDC_BTN_QUICK_XMB,
    IDC_BTN_QUICK_IRISMAN,
    IDC_BTN_RESET_TIMER,

    IDC_EDIT_PS3_IP,
    IDC_EDIT_POLL_SEC,
    IDC_BTN_TEST_PS3,
    IDC_TOGGLE_TEMPS,

    IDC_EDIT_APP_ID,
    IDC_BTN_OPEN_DEV,
    IDC_TOGGLE_TIMER,
    IDC_TOGGLE_MIN_TRAY,
    IDC_TOGGLE_AUTOSTART,

    IDC_BTN_TOGGLE_RPC,
    IDC_BTN_REFRESH,
    IDC_LINK_ISSUES,

    IDM_TRAY_SHOW = 2001,
    IDM_TRAY_XMB,
    IDM_TRAY_IRISMAN,
    IDM_TRAY_TOGGLE_RPC,
    IDM_TRAY_EXIT
};

struct StatusPayload {
    std::string badge_text;
    COLORREF badge_color = ui::color::MutedDot;
    std::string now_title;
    std::string now_subtitle;
    std::string tray_tip;
};

struct AppState {
    HWND hwnd = nullptr;
    int dpi = 96;
    HFONT font_title = nullptr;
    HFONT font_card_title = nullptr;
    HFONT font_section = nullptr;
    HFONT font_hint = nullptr;
    HFONT font_body = nullptr;
    HFONT font_bold = nullptr;
    HFONT font_small = nullptr;
    HBRUSH brush_canvas = nullptr;
    HBRUSH brush_surface = nullptr;
    HBRUSH brush_input = nullptr;
    HICON app_icon = nullptr;
    HICON app_icon_sm = nullptr;
    NOTIFYICONDATAW nid{};
    bool tray_added = false;

    HWND hovered_ctrl = nullptr;
    HWND focused_edit = nullptr;

    std::string badge_text = "Остановлено";
    COLORREF badge_color = ui::color::MutedDot;
    std::string now_title = "Нет активной сессии";
    std::string now_subtitle = "Нажмите \"Запустить RPC\" для подключения к Discord";

    HWND seg_auto = nullptr;
    HWND seg_manual = nullptr;

    HWND edit_search = nullptr;
    HWND combo_presets = nullptr;
    HWND edit_game = nullptr;
    HWND edit_title_id = nullptr;
    HWND btn_save_game = nullptr;
    HWND edit_state = nullptr;
    HWND btn_quick_xmb = nullptr;
    HWND btn_quick_irisman = nullptr;
    HWND btn_reset_timer = nullptr;

    HWND edit_ps3_ip = nullptr;
    HWND edit_poll_sec = nullptr;
    HWND btn_test_ps3 = nullptr;
    HWND toggle_temps = nullptr;

    HWND edit_app_id = nullptr;
    HWND btn_open_dev = nullptr;
    HWND toggle_timer = nullptr;
    HWND toggle_min_tray = nullptr;
    HWND toggle_autostart = nullptr;

    HWND btn_toggle_rpc = nullptr;
    HWND btn_refresh = nullptr;
    HWND link_issues = nullptr;

    bool ui_mode_auto = false;
    bool ui_show_temps = true;
    bool ui_show_timer = true;
    bool ui_min_tray = true;
    bool ui_autostart = false;

    std::vector<PS3GamePreset> displayed_games;
    int selected_game_idx = -1;

    HWND dropdown_hwnd = nullptr;
    int dropdown_hover_idx = -1;
    int dropdown_scroll = 0;
    bool dropdown_dragging_sb = false;
    int dropdown_drag_offset_y = 0;

    std::unordered_map<HWND, std::wstring> edit_placeholders;

    std::mutex cfg_mutex;
    AppConfig cfg;
    int64_t session_start_ts = 0;
    std::string last_game_key;

    std::atomic<bool> rpc_running{ false };
    std::atomic<bool> app_exiting{ false };
    std::mutex wake_mutex;
    std::condition_variable wake_cv;
    bool force_update = false;

    std::thread worker_thread;
    DiscordIPC ipc;
};

AppState g_app;

int S(int px) { return ui::scale_px(px, g_app.dpi); }
float SF(float px) { return ui::scale_f(px, g_app.dpi); }

std::string get_window_text_utf8(HWND h) {
    int len = GetWindowTextLengthW(h);
    if (len <= 0) return {};
    std::wstring buf(static_cast<size_t>(len + 1), L'\0');
    GetWindowTextW(h, buf.data(), len + 1);
    buf.resize(static_cast<size_t>(len));
    return utf8::wide_to_utf8(buf);
}

void set_window_text_utf8(HWND h, const std::string& text) {
    std::wstring w = utf8::utf8_to_wide(text);
    SetWindowTextW(h, w.c_str());
}

HICON create_ps3_icon() {
    constexpr int size = 32;
    BITMAPV5HEADER bi{};
    bi.bV5Size = sizeof(BITMAPV5HEADER);
    bi.bV5Width = size;
    bi.bV5Height = -size;
    bi.bV5Planes = 1;
    bi.bV5BitCount = 32;
    bi.bV5Compression = BI_BITFIELDS;
    bi.bV5RedMask   = 0x00FF0000;
    bi.bV5GreenMask = 0x0000FF00;
    bi.bV5BlueMask  = 0x000000FF;
    bi.bV5AlphaMask = 0xFF000000;

    void* bits = nullptr;
    HDC hdc = GetDC(nullptr);
    HBITMAP hColor = CreateDIBSection(hdc, reinterpret_cast<BITMAPINFO*>(&bi), DIB_RGB_COLORS, &bits, nullptr, 0);
    HBITMAP hMask = CreateBitmap(size, size, 1, 1, nullptr);
    ReleaseDC(nullptr, hdc);

    if (!hColor || !bits) {
        if (hColor) DeleteObject(hColor);
        if (hMask) DeleteObject(hMask);
        return LoadIconW(nullptr, IDI_APPLICATION);
    }

    auto* px = static_cast<uint32_t*>(bits);
    for (int y = 0; y < size; ++y) {
        for (int x = 0; x < size; ++x) {
            float dx = static_cast<float>(x) - 15.5f;
            float dy = static_cast<float>(y) - 15.5f;
            if (dx * dx + dy * dy <= 14.5f * 14.5f) {
                uint8_t r = 0x00;
                uint8_t g = static_cast<uint8_t>(0x4A + (31 - y) * 2);
                uint8_t b = 0xD1;
                px[y * size + x] = (0xFFu << 24) | (static_cast<uint32_t>(r) << 16) | (static_cast<uint32_t>(g) << 8) | b;
            } else {
                px[y * size + x] = 0x00000000;
            }
        }
    }

    auto draw_rect = [&](int x0, int y0, int x1, int y1, uint32_t col) {
        for (int y = y0; y <= y1; ++y) {
            for (int x = x0; x <= x1; ++x) {
                if (x >= 0 && x < size && y >= 0 && y < size) {
                    px[y * size + x] = col;
                }
            }
        }
    };
    const uint32_t white = 0xFFFFFFFF;
    draw_rect(7, 10, 9, 22, white);
    draw_rect(9, 10, 14, 12, white);
    draw_rect(13, 12, 14, 16, white);
    draw_rect(9, 15, 14, 17, white);
    draw_rect(17, 10, 24, 12, white);
    draw_rect(22, 12, 24, 21, white);
    draw_rect(18, 15, 23, 17, white);
    draw_rect(17, 20, 24, 22, white);

    ICONINFO ii{};
    ii.fIcon = TRUE;
    ii.hbmMask = hMask;
    ii.hbmColor = hColor;
    HICON icon = CreateIconIndirect(&ii);

    DeleteObject(hColor);
    DeleteObject(hMask);
    return icon ? icon : LoadIconW(nullptr, IDI_APPLICATION);
}

void post_status(const std::string& badge, COLORREF col, const std::string& title, const std::string& sub, const std::string& tip) {
    if (!g_app.hwnd) return;
    auto* p = new StatusPayload{ badge, col, title, sub, tip };
    if (!PostMessageW(g_app.hwnd, WM_APP_STATUS_UPDATE, 0, reinterpret_cast<LPARAM>(p))) {
        delete p;
    }
}

void update_tray_tooltip(const std::string& tip) {
    if (!g_app.tray_added) return;
    std::wstring w = utf8::utf8_to_wide(tip);
    if (w.size() >= 127) w.resize(127);
    wcsncpy(g_app.nid.szTip, w.c_str(), 127);
    g_app.nid.szTip[127] = L'\0';
    Shell_NotifyIconW(NIM_MODIFY, &g_app.nid);
}

void add_tray_icon(HWND hwnd) {
    if (g_app.tray_added) return;
    g_app.nid.cbSize = sizeof(NOTIFYICONDATAW);
    g_app.nid.hWnd = hwnd;
    g_app.nid.uID = 1;
    g_app.nid.uFlags = NIF_ICON | NIF_MESSAGE | NIF_TIP;
    g_app.nid.uCallbackMessage = WM_APP_TRAY;
    g_app.nid.hIcon = g_app.app_icon;
    wcsncpy(g_app.nid.szTip, L"PS3 Discord RPC", 127);
    g_app.tray_added = (Shell_NotifyIconW(NIM_ADD, &g_app.nid) == TRUE);
}

void remove_tray_icon() {
    if (!g_app.tray_added) return;
    Shell_NotifyIconW(NIM_DELETE, &g_app.nid);
    g_app.tray_added = false;
}

void read_ui_to_config() {
    std::lock_guard<std::mutex> lock(g_app.cfg_mutex);
    g_app.cfg.discord_app_id = utf8::trim(get_window_text_utf8(g_app.edit_app_id));
    g_app.cfg.mode = g_app.ui_mode_auto ? 1 : 0;
    g_app.cfg.manual_game = utf8::trim(get_window_text_utf8(g_app.edit_game));
    g_app.cfg.manual_title_id = utf8::to_upper_ascii(utf8::trim(get_window_text_utf8(g_app.edit_title_id)));
    g_app.cfg.manual_state = utf8::trim(get_window_text_utf8(g_app.edit_state));
    g_app.cfg.ps3_ip = utf8::trim(get_window_text_utf8(g_app.edit_ps3_ip));

    try {
        int sec = std::stoi(get_window_text_utf8(g_app.edit_poll_sec));
        if (sec < 2) sec = 2;
        if (sec > 60) sec = 60;
        g_app.cfg.poll_interval_sec = sec;
    } catch (...) {
        g_app.cfg.poll_interval_sec = 5;
    }

    g_app.cfg.show_temps = g_app.ui_show_temps;
    g_app.cfg.show_timer = g_app.ui_show_timer;
    g_app.cfg.minimize_to_tray = g_app.ui_min_tray;
    g_app.cfg.autostart_windows = g_app.ui_autostart;

    config::save(g_app.cfg);
}

void notify_worker();

void close_game_dropdown() {
    if (g_app.dropdown_hwnd && IsWindowVisible(g_app.dropdown_hwnd)) {
        ShowWindow(g_app.dropdown_hwnd, SW_HIDE);
        g_app.dropdown_dragging_sb = false;
        if (g_app.combo_presets) {
            InvalidateRect(g_app.combo_presets, nullptr, FALSE);
        }
    }
}

void select_game_index(int idx, bool notify_now = true) {
    if (idx < 0 || static_cast<size_t>(idx) >= g_app.displayed_games.size()) {
        g_app.selected_game_idx = -1;
        if (g_app.combo_presets) InvalidateRect(g_app.combo_presets, nullptr, FALSE);
        return;
    }
    g_app.selected_game_idx = idx;
    const auto& g = g_app.displayed_games[static_cast<size_t>(idx)];
    set_window_text_utf8(g_app.edit_game, g.title);
    set_window_text_utf8(g_app.edit_title_id, g.title_id);
    if (g_app.combo_presets) InvalidateRect(g_app.combo_presets, nullptr, FALSE);
    if (notify_now) {
        read_ui_to_config();
        notify_worker();
    }
}

void refresh_game_catalog(const std::string& query = "") {
    std::vector<PS3GamePreset> combined = config::load_custom_games();
    const auto& builtin = ps3::builtin_games();
    combined.insert(combined.end(), builtin.begin(), builtin.end());

    g_app.displayed_games = ps3::filter_games(combined, query);
    g_app.dropdown_scroll = 0;
    g_app.dropdown_hover_idx = g_app.displayed_games.empty() ? -1 : 0;

    if (!query.empty() && g_app.displayed_games.size() == 1) {
        g_app.selected_game_idx = 0;
    } else {
        g_app.selected_game_idx = -1;
    }

    if (g_app.combo_presets) {
        InvalidateRect(g_app.combo_presets, nullptr, FALSE);
    }
    if (g_app.dropdown_hwnd && IsWindowVisible(g_app.dropdown_hwnd)) {
        InvalidateRect(g_app.dropdown_hwnd, nullptr, FALSE);
    }
}

void sync_mode_visibility() {
    close_game_dropdown();
    int show_manual = g_app.ui_mode_auto ? SW_HIDE : SW_SHOW;
    int show_auto   = g_app.ui_mode_auto ? SW_SHOW : SW_HIDE;

    ShowWindow(g_app.edit_search, show_manual);
    ShowWindow(g_app.combo_presets, show_manual);
    ShowWindow(g_app.edit_game, show_manual);
    ShowWindow(g_app.edit_title_id, show_manual);
    ShowWindow(g_app.btn_save_game, show_manual);
    ShowWindow(g_app.edit_state, show_manual);
    ShowWindow(g_app.btn_quick_xmb, show_manual);
    ShowWindow(g_app.btn_quick_irisman, show_manual);
    ShowWindow(g_app.btn_reset_timer, show_manual);

    ShowWindow(g_app.edit_ps3_ip, show_auto);
    ShowWindow(g_app.edit_poll_sec, show_auto);
    ShowWindow(g_app.btn_test_ps3, show_auto);
    ShowWindow(g_app.toggle_temps, show_auto);

    InvalidateRect(g_app.seg_auto, nullptr, FALSE);
    InvalidateRect(g_app.seg_manual, nullptr, FALSE);
    InvalidateRect(g_app.hwnd, nullptr, FALSE);
}

void notify_worker() {
    {
        std::lock_guard<std::mutex> lock(g_app.wake_mutex);
        g_app.force_update = true;
    }
    g_app.wake_cv.notify_all();
}

void reset_game_timer() {
    std::lock_guard<std::mutex> lock(g_app.cfg_mutex);
    g_app.session_start_ts = static_cast<int64_t>(std::time(nullptr));
}

void worker_loop() {
    while (!g_app.app_exiting.load()) {
        if (!g_app.rpc_running.load()) {
            if (g_app.ipc.is_connected()) {
                g_app.ipc.clear_activity();
                g_app.ipc.disconnect();
            }
            std::unique_lock<std::mutex> lk(g_app.wake_mutex);
            g_app.wake_cv.wait(lk, [] { return g_app.app_exiting.load() || g_app.rpc_running.load(); });
            continue;
        }

        AppConfig cfg;
        int64_t start_ts = 0;
        {
            std::lock_guard<std::mutex> lock(g_app.cfg_mutex);
            cfg = g_app.cfg;
            if (g_app.session_start_ts == 0) {
                g_app.session_start_ts = static_cast<int64_t>(std::time(nullptr));
            }
            start_ts = g_app.session_start_ts;
        }

        if (cfg.discord_app_id.empty()) {
            post_status("Ошибка", ui::color::Danger, "Не указан Discord App ID", "Укажите Application ID в настройках ниже", "PS3 RPC: нет App ID");
            g_app.rpc_running.store(false);
            if (g_app.hwnd) {
                set_window_text_utf8(g_app.btn_toggle_rpc, "Запустить RPC");
                InvalidateRect(g_app.btn_toggle_rpc, nullptr, FALSE);
            }
            continue;
        }

        if (!g_app.ipc.is_connected()) {
            std::string err;
            if (!g_app.ipc.connect(cfg.discord_app_id, &err)) {
                post_status("Ожидание", ui::color::Warning, "Ожидание Discord", err, "PS3 RPC: ожидание Discord");
                std::unique_lock<std::mutex> lk(g_app.wake_mutex);
                g_app.force_update = false;
                g_app.wake_cv.wait_for(lk, std::chrono::seconds(4), [] {
                    return g_app.app_exiting.load() || !g_app.rpc_running.load() || g_app.force_update;
                });
                continue;
            }
        }

        DiscordActivity act;
        bool should_clear = false;
        std::string card_title;
        std::string card_sub;

        if (cfg.mode == 0) {
            std::string game = cfg.manual_game.empty() ? "В меню XMB" : cfg.manual_game;
            std::string key = "M:" + game + "|" + cfg.manual_title_id;
            {
                std::lock_guard<std::mutex> lock(g_app.cfg_mutex);
                if (g_app.last_game_key != key) {
                    g_app.last_game_key = key;
                    g_app.session_start_ts = static_cast<int64_t>(std::time(nullptr));
                    start_ts = g_app.session_start_ts;
                }
            }

            act.name = game;
            act.platform = "ps5";
            act.status_display_type = 0;
            act.details = cfg.manual_state.empty() ? "PlayStation 3" : cfg.manual_state;
            act.state.clear();
            act.large_image = !cfg.manual_image_url.empty()
                ? cfg.manual_image_url
                : ps3::resolve_cover_url(cfg.manual_title_id);
            act.large_text = game;
            if (act.large_image != ps3::default_ps3_logo_url()) {
                act.small_image = ps3::default_ps3_logo_url();
                act.small_text = "PlayStation 3";
            }
            act.start_timestamp = cfg.show_timer ? start_ts : 0;

            card_title = game;
            card_sub = act.details;
            if (!cfg.manual_title_id.empty()) {
                card_sub += "  |  " + cfg.manual_title_id;
            }
        } else {
            PS3Status ps3_st = ps3::fetch_webman_status(cfg.ps3_ip);
            if (!ps3_st.online) {
                should_clear = true;
                card_title = "PS3 не в сети";
                card_sub = ps3_st.error;
            } else {
                std::string key = "A:" + (ps3_st.in_game ? ps3_st.title_id : "XMB");
                {
                    std::lock_guard<std::mutex> lock(g_app.cfg_mutex);
                    if (g_app.last_game_key != key) {
                        g_app.last_game_key = key;
                        g_app.session_start_ts = static_cast<int64_t>(std::time(nullptr));
                        start_ts = g_app.session_start_ts;
                    }
                }

                act.name = ps3_st.in_game ? ps3_st.game_title : "В меню XMB";
                act.platform = "ps5";
                act.status_display_type = 0;
                std::string state_line = "PlayStation 3";
                if (cfg.show_temps && ps3_st.cpu_temp_c > 0 && ps3_st.rsx_temp_c > 0) {
                    state_line = "CPU " + std::to_string(ps3_st.cpu_temp_c) + "\xC2\xB0" + "C | RSX " +
                                 std::to_string(ps3_st.rsx_temp_c) + "\xC2\xB0" + "C";
                    act.details = "PlayStation 3";
                    act.state = state_line;
                } else {
                    act.details = state_line;
                    act.state.clear();
                }
                act.large_image = ps3_st.in_game
                    ? ps3::resolve_cover_url(ps3_st.title_id)
                    : ps3::default_ps3_logo_url();
                act.large_text = act.name;
                if (act.large_image != ps3::default_ps3_logo_url()) {
                    act.small_image = ps3::default_ps3_logo_url();
                    act.small_text = "PlayStation 3";
                }
                act.start_timestamp = cfg.show_timer ? start_ts : 0;

                card_title = act.name;
                card_sub = "webMAN  |  " + state_line;
            }
        }

        std::string err;
        bool ok = should_clear ? g_app.ipc.clear_activity(&err) : g_app.ipc.set_activity(act, &err);
        if (!ok) {
            post_status("Ошибка", ui::color::Danger, "Нет связи с Discord", err, "PS3 RPC: " + err);
        } else if (should_clear) {
            post_status("Ожидание", ui::color::Warning, card_title, card_sub, "PS3 RPC: консоль не в сети");
        } else {
            post_status("Активно", ui::color::Success, card_title, card_sub, "PS3 RPC: " + card_title);
        }

        int wait_sec = (cfg.mode == 1) ? cfg.poll_interval_sec : 15;
        std::unique_lock<std::mutex> lk(g_app.wake_mutex);
        g_app.force_update = false;
        g_app.wake_cv.wait_for(lk, std::chrono::seconds(wait_sec), [] {
            return g_app.app_exiting.load() || !g_app.rpc_running.load() || g_app.force_update;
        });
    }

    if (g_app.ipc.is_connected()) {
        g_app.ipc.clear_activity();
        g_app.ipc.disconnect();
    }
}

void toggle_rpc() {
    read_ui_to_config();
    if (!g_app.rpc_running.load()) {
        {
            std::lock_guard<std::mutex> lock(g_app.cfg_mutex);
            if (g_app.cfg.discord_app_id.empty()) {
                MessageBoxW(
                    g_app.hwnd,
                    L"Укажите Discord Application ID в разделе \"Настройки\".\n\nНажмите \"Открыть портал\", создайте приложение \"PlayStation 3\" и скопируйте его Application ID.",
                    L"PS3 Discord RPC",
                    MB_OK | MB_ICONINFORMATION
                );
                return;
            }
        }
        reset_game_timer();
        g_app.rpc_running.store(true);
        set_window_text_utf8(g_app.btn_toggle_rpc, "Остановить RPC");
        InvalidateRect(g_app.btn_toggle_rpc, nullptr, FALSE);
        post_status("Подключение", ui::color::Warning, "Подключение к Discord...", "Проверка локального IPC", "PS3 RPC: подключение");
        notify_worker();
    } else {
        g_app.rpc_running.store(false);
        set_window_text_utf8(g_app.btn_toggle_rpc, "Запустить RPC");
        InvalidateRect(g_app.btn_toggle_rpc, nullptr, FALSE);
        post_status("Остановлено", ui::color::MutedDot, "Нет активной сессии", "Нажмите \"Запустить RPC\" для подключения к Discord", "PS3 RPC: остановлено");
        notify_worker();
    }
}

void apply_quick_preset(const std::string& game, const std::string& tid, const std::string& state) {
    g_app.ui_mode_auto = false;
    sync_mode_visibility();
    set_window_text_utf8(g_app.edit_game, game);
    set_window_text_utf8(g_app.edit_title_id, tid);
    set_window_text_utf8(g_app.edit_state, state);
    read_ui_to_config();
    reset_game_timer();
    notify_worker();
}

void show_tray_menu(HWND hwnd) {
    HMENU menu = CreatePopupMenu();
    AppendMenuW(menu, MF_STRING, IDM_TRAY_SHOW, L"Открыть PS3 Discord RPC");
    AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(menu, MF_STRING, IDM_TRAY_XMB, L"Статус: В меню XMB");
    AppendMenuW(menu, MF_STRING, IDM_TRAY_IRISMAN, L"Статус: IRISMAN");
    AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(menu, MF_STRING, IDM_TRAY_TOGGLE_RPC, g_app.rpc_running.load() ? L"Остановить RPC" : L"Запустить RPC");
    AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(menu, MF_STRING, IDM_TRAY_EXIT, L"Выход");

    POINT pt;
    GetCursorPos(&pt);
    SetForegroundWindow(hwnd);
    TrackPopupMenu(menu, TPM_RIGHTBUTTON | TPM_BOTTOMALIGN, pt.x, pt.y, 0, hwnd, nullptr);
    DestroyMenu(menu);
}

LRESULT CALLBACK hover_btn_proc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam, UINT_PTR, DWORD_PTR) {
    if (msg == WM_MOUSEMOVE) {
        if (g_app.hovered_ctrl != hwnd) {
            g_app.hovered_ctrl = hwnd;
            TRACKMOUSEEVENT tme{ sizeof(tme), TME_LEAVE, hwnd, 0 };
            TrackMouseEvent(&tme);
            InvalidateRect(hwnd, nullptr, FALSE);
        }
    } else if (msg == WM_MOUSELEAVE) {
        if (g_app.hovered_ctrl == hwnd) {
            g_app.hovered_ctrl = nullptr;
            InvalidateRect(hwnd, nullptr, FALSE);
        }
    } else if (msg == WM_SETCURSOR && hwnd == g_app.link_issues) {
        SetCursor(LoadCursorW(nullptr, IDC_HAND));
        return TRUE;
    }
    return DefSubclassProc(hwnd, msg, wParam, lParam);
}

void attach_hover(HWND ctrl) {
    SetWindowSubclass(ctrl, hover_btn_proc, 1, 0);
}

LRESULT CALLBACK placeholder_edit_proc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam, UINT_PTR, DWORD_PTR) {
    if (msg == WM_PAINT) {
        LRESULT res = DefSubclassProc(hwnd, msg, wParam, lParam);
        if (GetWindowTextLengthW(hwnd) == 0) {
            auto it = g_app.edit_placeholders.find(hwnd);
            if (it != g_app.edit_placeholders.end() && !it->second.empty()) {
                HDC hdc = GetDC(hwnd);
                if (hdc) {
                    RECT rc{};
                    GetClientRect(hwnd, &rc);
                    rc.left += S(2);
                    SetBkMode(hdc, TRANSPARENT);
                    SetTextColor(hdc, RGB(110, 110, 110));
                    HGDIOBJ oldF = SelectObject(hdc, g_app.font_body);
                    DrawTextW(hdc, it->second.c_str(), -1, &rc, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS | DT_NOPREFIX);
                    SelectObject(hdc, oldF);
                    ReleaseDC(hwnd, hdc);
                }
            }
        }
        return res;
    }
    LRESULT res = DefSubclassProc(hwnd, msg, wParam, lParam);
    if (msg == WM_CHAR || msg == WM_SETTEXT || msg == WM_PASTE || msg == WM_CUT || msg == WM_CLEAR || msg == WM_SETFOCUS || msg == WM_KILLFOCUS) {
        InvalidateRect(hwnd, nullptr, FALSE);
    }
    return res;
}

namespace dropdown {
    constexpr COLORREF Bg       = RGB(15, 15, 15);
    constexpr COLORREF Border   = RGB(38, 38, 38);
    constexpr COLORREF HoverBg  = RGB(38, 38, 38);
    constexpr COLORREF Text     = RGB(237, 237, 237);
    constexpr COLORREF TextDim  = RGB(160, 160, 160);
    constexpr COLORREF Thumb    = RGB(58, 58, 58);

    int item_height() { return S(30); }
    int visible_count() {
        int n = static_cast<int>(g_app.displayed_games.size());
        return std::min(std::max(n, 1), 8);
    }
    int max_scroll() {
        int n = static_cast<int>(g_app.displayed_games.size());
        int vis = visible_count();
        return std::max(0, n - vis);
    }
    void ensure_visible(int idx) {
        int vis = visible_count();
        if (idx < g_app.dropdown_scroll) g_app.dropdown_scroll = idx;
        if (idx >= g_app.dropdown_scroll + vis) g_app.dropdown_scroll = idx - vis + 1;
        g_app.dropdown_scroll = std::clamp(g_app.dropdown_scroll, 0, max_scroll());
    }
    void compute_thumb_rect(int w, int h, RECT& track_rc, RECT& thumb_rc) {
        int sb_w = S(6);
        int pad = S(4);
        track_rc = { w - sb_w - pad, pad, w - pad, h - pad };
        int total = static_cast<int>(g_app.displayed_games.size());
        int vis = visible_count();
        int track_h = track_rc.bottom - track_rc.top;
        if (total <= vis || track_h <= 0) {
            thumb_rc = { 0, 0, 0, 0 };
            return;
        }
        int thumb_h = std::max(S(24), MulDiv(track_h, vis, total));
        int ms = max_scroll();
        int thumb_y = track_rc.top + (ms > 0 ? MulDiv(track_h - thumb_h, g_app.dropdown_scroll, ms) : 0);
        thumb_rc = { track_rc.left, thumb_y, track_rc.right, thumb_y + thumb_h };
    }
}

LRESULT CALLBACK dropdown_wnd_proc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    switch (msg) {
        case WM_ERASEBKGND:
            return 1;

        case WM_ACTIVATE:
            if (LOWORD(wParam) == WA_INACTIVE) {
                close_game_dropdown();
            }
            return 0;

        case WM_KEYDOWN: {
            int n = static_cast<int>(g_app.displayed_games.size());
            if (wParam == VK_ESCAPE) {
                close_game_dropdown();
                return 0;
            }
            if (n == 0) return 0;
            if (wParam == VK_DOWN) {
                g_app.dropdown_hover_idx = std::min(n - 1, g_app.dropdown_hover_idx + 1);
                dropdown::ensure_visible(g_app.dropdown_hover_idx);
                InvalidateRect(hwnd, nullptr, FALSE);
                return 0;
            }
            if (wParam == VK_UP) {
                g_app.dropdown_hover_idx = std::max(0, g_app.dropdown_hover_idx - 1);
                dropdown::ensure_visible(g_app.dropdown_hover_idx);
                InvalidateRect(hwnd, nullptr, FALSE);
                return 0;
            }
            if (wParam == VK_NEXT) {
                g_app.dropdown_hover_idx = std::min(n - 1, g_app.dropdown_hover_idx + dropdown::visible_count());
                dropdown::ensure_visible(g_app.dropdown_hover_idx);
                InvalidateRect(hwnd, nullptr, FALSE);
                return 0;
            }
            if (wParam == VK_PRIOR) {
                g_app.dropdown_hover_idx = std::max(0, g_app.dropdown_hover_idx - dropdown::visible_count());
                dropdown::ensure_visible(g_app.dropdown_hover_idx);
                InvalidateRect(hwnd, nullptr, FALSE);
                return 0;
            }
            if (wParam == VK_HOME) {
                g_app.dropdown_hover_idx = 0;
                dropdown::ensure_visible(0);
                InvalidateRect(hwnd, nullptr, FALSE);
                return 0;
            }
            if (wParam == VK_END) {
                g_app.dropdown_hover_idx = n - 1;
                dropdown::ensure_visible(n - 1);
                InvalidateRect(hwnd, nullptr, FALSE);
                return 0;
            }
            if (wParam == VK_RETURN || wParam == VK_SPACE) {
                int pick = g_app.dropdown_hover_idx;
                close_game_dropdown();
                if (pick >= 0 && pick < n) {
                    select_game_index(pick, true);
                }
                return 0;
            }
            return 0;
        }

        case WM_MOUSEWHEEL: {
            int delta = GET_WHEEL_DELTA_WPARAM(wParam);
            int step = (delta > 0) ? -2 : 2;
            g_app.dropdown_scroll = std::clamp(g_app.dropdown_scroll + step, 0, dropdown::max_scroll());
            InvalidateRect(hwnd, nullptr, FALSE);
            return 0;
        }

        case WM_LBUTTONDOWN: {
            int x = static_cast<short>(LOWORD(lParam));
            int y = static_cast<short>(HIWORD(lParam));
            RECT rc{};
            GetClientRect(hwnd, &rc);
            RECT track_rc{}, thumb_rc{};
            dropdown::compute_thumb_rect(rc.right, rc.bottom, track_rc, thumb_rc);

            if (thumb_rc.bottom > thumb_rc.top && x >= track_rc.left - S(4)) {
                if (y >= thumb_rc.top && y <= thumb_rc.bottom) {
                    g_app.dropdown_dragging_sb = true;
                    g_app.dropdown_drag_offset_y = y - thumb_rc.top;
                    SetCapture(hwnd);
                } else {
                    int track_h = track_rc.bottom - track_rc.top;
                    int thumb_h = thumb_rc.bottom - thumb_rc.top;
                    int target = std::clamp<int>(y - static_cast<int>(track_rc.top) - thumb_h / 2, 0, std::max(1, track_h - thumb_h));
                    g_app.dropdown_scroll = MulDiv(target, dropdown::max_scroll(), std::max(1, track_h - thumb_h));
                    InvalidateRect(hwnd, nullptr, FALSE);
                }
                return 0;
            }

            int pad_y = S(4);
            int row = (y - pad_y) / dropdown::item_height();
            int idx = g_app.dropdown_scroll + row;
            if (idx >= 0 && idx < static_cast<int>(g_app.displayed_games.size())) {
                close_game_dropdown();
                select_game_index(idx, true);
            }
            return 0;
        }

        case WM_LBUTTONUP:
            if (g_app.dropdown_dragging_sb) {
                g_app.dropdown_dragging_sb = false;
                ReleaseCapture();
            }
            return 0;

        case WM_MOUSEMOVE: {
            int x = static_cast<short>(LOWORD(lParam));
            int y = static_cast<short>(HIWORD(lParam));
            RECT rc{};
            GetClientRect(hwnd, &rc);
            if (g_app.dropdown_dragging_sb) {
                RECT track_rc{}, thumb_rc{};
                dropdown::compute_thumb_rect(rc.right, rc.bottom, track_rc, thumb_rc);
                int track_h = track_rc.bottom - track_rc.top;
                int thumb_h = thumb_rc.bottom - thumb_rc.top;
                int new_top = std::clamp<int>(y - g_app.dropdown_drag_offset_y - static_cast<int>(track_rc.top), 0, std::max(1, track_h - thumb_h));
                g_app.dropdown_scroll = MulDiv(new_top, dropdown::max_scroll(), std::max(1, track_h - thumb_h));
                InvalidateRect(hwnd, nullptr, FALSE);
                return 0;
            }
            RECT track_rc{}, thumb_rc{};
            dropdown::compute_thumb_rect(rc.right, rc.bottom, track_rc, thumb_rc);
            if (thumb_rc.bottom > thumb_rc.top && x >= track_rc.left - S(4)) {
                return 0;
            }
            int pad_y = S(4);
            int row = (y - pad_y) / dropdown::item_height();
            int idx = g_app.dropdown_scroll + row;
            if (idx >= 0 && idx < static_cast<int>(g_app.displayed_games.size()) && idx != g_app.dropdown_hover_idx) {
                g_app.dropdown_hover_idx = idx;
                InvalidateRect(hwnd, nullptr, FALSE);
            }
            return 0;
        }

        case WM_PAINT: {
            PAINTSTRUCT ps{};
            HDC hdc = BeginPaint(hwnd, &ps);
            RECT rc{};
            GetClientRect(hwnd, &rc);
            int w = rc.right - rc.left;
            int h = rc.bottom - rc.top;

            HDC memDC = CreateCompatibleDC(hdc);
            HBITMAP memBmp = CreateCompatibleBitmap(hdc, w, h);
            HGDIOBJ oldBmp = SelectObject(memDC, memBmp);

            HBRUSH bgBrush = CreateSolidBrush(dropdown::Bg);
            FillRect(memDC, &rc, bgBrush);
            DeleteObject(bgBrush);

            Gdiplus::Graphics g(memDC);
            g.SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias);

            Gdiplus::Pen borderPen(ui::to_gp(dropdown::Border), 1.0f);
            g.DrawRectangle(&borderPen, 0.5f, 0.5f, static_cast<float>(w) - 1.0f, static_cast<float>(h) - 1.0f);

            RECT track_rc{}, thumb_rc{};
            dropdown::compute_thumb_rect(w, h, track_rc, thumb_rc);
            bool has_sb = (thumb_rc.bottom > thumb_rc.top);
            int right_limit = has_sb ? (track_rc.left - S(4)) : (w - S(6));

            SetBkMode(memDC, TRANSPARENT);
            HGDIOBJ oldF = SelectObject(memDC, g_app.font_body);

            int pad_y = S(4);
            int ih = dropdown::item_height();
            int total = static_cast<int>(g_app.displayed_games.size());

            if (total == 0) {
                RECT tr{ S(12), pad_y, right_limit, h - pad_y };
                SetTextColor(memDC, dropdown::TextDim);
                DrawTextW(memDC, L"Ничего не найдено", -1, &tr, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
            } else {
                int vis = dropdown::visible_count();
                for (int i = 0; i < vis; ++i) {
                    int idx = g_app.dropdown_scroll + i;
                    if (idx >= total) break;
                    int y0 = pad_y + i * ih;

                    if (idx == g_app.dropdown_hover_idx || idx == g_app.selected_game_idx) {
                        ui::fill_rounded_rect(
                            g,
                            static_cast<float>(S(4)),
                            static_cast<float>(y0 + S(1)),
                            static_cast<float>(right_limit - S(4)),
                            static_cast<float>(ih - S(2)),
                            SF(5.0f),
                            dropdown::HoverBg
                        );
                    }

                    const auto& item = g_app.displayed_games[static_cast<size_t>(idx)];
                    std::string label = item.title;
                    if (!item.title_id.empty()) {
                        label += " [" + item.title_id + "]";
                    }
                    std::wstring wl = utf8::utf8_to_wide(label);
                    RECT tr{ S(12), y0, right_limit - S(6), y0 + ih };
                    SetTextColor(memDC, dropdown::Text);
                    DrawTextW(memDC, wl.c_str(), -1, &tr, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS | DT_NOPREFIX);
                }
            }

            if (has_sb) {
                ui::fill_rounded_rect(
                    g,
                    static_cast<float>(thumb_rc.left),
                    static_cast<float>(thumb_rc.top),
                    static_cast<float>(thumb_rc.right - thumb_rc.left),
                    static_cast<float>(thumb_rc.bottom - thumb_rc.top),
                    SF(3.0f),
                    dropdown::Thumb
                );
            }

            SelectObject(memDC, oldF);
            BitBlt(hdc, 0, 0, w, h, memDC, 0, 0, SRCCOPY);
            SelectObject(memDC, oldBmp);
            DeleteObject(memBmp);
            DeleteDC(memDC);
            EndPaint(hwnd, &ps);
            return 0;
        }
    }
    return DefWindowProcW(hwnd, msg, wParam, lParam);
}

void open_game_dropdown() {
    if (!g_app.dropdown_hwnd || !g_app.combo_presets) return;
    if (IsWindowVisible(g_app.dropdown_hwnd)) {
        close_game_dropdown();
        return;
    }

    RECT btn_rc{};
    GetWindowRect(g_app.combo_presets, &btn_rc);
    int w = btn_rc.right - btn_rc.left;
    int h = dropdown::visible_count() * dropdown::item_height() + S(8);
    int x = btn_rc.left;
    int y = btn_rc.bottom + S(3);

    MONITORINFO mi{ sizeof(mi) };
    HMONITOR mon = MonitorFromWindow(g_app.hwnd, MONITOR_DEFAULTTONEAREST);
    if (GetMonitorInfoW(mon, &mi)) {
        if (y + h > mi.rcWork.bottom) {
            y = btn_rc.top - h - S(3);
        }
    }

    if (g_app.selected_game_idx >= 0 && g_app.selected_game_idx < static_cast<int>(g_app.displayed_games.size())) {
        g_app.dropdown_hover_idx = g_app.selected_game_idx;
        dropdown::ensure_visible(g_app.selected_game_idx);
    } else {
        g_app.dropdown_hover_idx = g_app.displayed_games.empty() ? -1 : 0;
        g_app.dropdown_scroll = 0;
    }

    SetWindowPos(g_app.dropdown_hwnd, HWND_TOPMOST, x, y, w, h, SWP_SHOWWINDOW);
    SetFocus(g_app.dropdown_hwnd);
    InvalidateRect(g_app.dropdown_hwnd, nullptr, FALSE);
    InvalidateRect(g_app.combo_presets, nullptr, FALSE);
}

void draw_dark_combo_button(const DRAWITEMSTRUCT* dis, bool hovered) {
    HDC hdc = dis->hDC;
    RECT rc = dis->rcItem;
    int w = rc.right - rc.left;
    int h = rc.bottom - rc.top;

    HDC memDC = CreateCompatibleDC(hdc);
    HBITMAP memBmp = CreateCompatibleBitmap(hdc, w, h);
    HGDIOBJ oldBmp = SelectObject(memDC, memBmp);

    RECT full{ 0, 0, w, h };
    FillRect(memDC, &full, g_app.brush_surface);

    Gdiplus::Graphics g(memDC);
    g.SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias);

    bool open = (g_app.dropdown_hwnd && IsWindowVisible(g_app.dropdown_hwnd));
    bool focused = open || ((dis->itemState & ODS_FOCUS) != 0);
    COLORREF border = focused ? ui::color::BorderFocus : (hovered ? ui::color::BorderHover : dropdown::Border);
    float r = SF(6.0f);

    ui::fill_rounded_rect(g, 0.5f, 0.5f, static_cast<float>(w) - 1.0f, static_cast<float>(h) - 1.0f, r, dropdown::Bg);
    ui::draw_rounded_rect(g, 0.5f, 0.5f, static_cast<float>(w) - 1.0f, static_cast<float>(h) - 1.0f, r, border, focused ? 1.5f : 1.0f);

    std::string label;
    bool is_placeholder = false;
    if (g_app.selected_game_idx >= 0 && static_cast<size_t>(g_app.selected_game_idx) < g_app.displayed_games.size()) {
        const auto& item = g_app.displayed_games[static_cast<size_t>(g_app.selected_game_idx)];
        label = item.title;
        if (!item.title_id.empty()) label += " [" + item.title_id + "]";
    } else if (g_app.displayed_games.empty()) {
        label = "Ничего не найдено";
        is_placeholder = true;
    } else {
        label = "Выберите игру (" + std::to_string(g_app.displayed_games.size()) + ")";
        is_placeholder = true;
    }

    std::wstring wl = utf8::utf8_to_wide(label);
    RECT text_rc{ S(10), 0, w - S(28), h };
    SetBkMode(memDC, TRANSPARENT);
    SetTextColor(memDC, is_placeholder ? dropdown::TextDim : dropdown::Text);
    HGDIOBJ oldF = SelectObject(memDC, g_app.font_body);
    DrawTextW(memDC, wl.c_str(), -1, &text_rc, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS | DT_NOPREFIX);
    SelectObject(memDC, oldF);

    float cx = static_cast<float>(w - S(15));
    float cy = static_cast<float>(h) * 0.5f;
    float arm = SF(4.0f);
    Gdiplus::Pen chevPen(ui::to_gp(hovered || focused ? dropdown::Text : dropdown::TextDim), SF(1.4f));
    chevPen.SetStartCap(Gdiplus::LineCapRound);
    chevPen.SetEndCap(Gdiplus::LineCapRound);
    g.DrawLine(&chevPen, cx - arm, cy - arm * 0.45f, cx, cy + arm * 0.55f);
    g.DrawLine(&chevPen, cx, cy + arm * 0.55f, cx + arm, cy - arm * 0.45f);

    BitBlt(hdc, rc.left, rc.top, w, h, memDC, 0, 0, SRCCOPY);
    SelectObject(memDC, oldBmp);
    DeleteObject(memBmp);
    DeleteDC(memDC);
}

void create_controls(HWND hwnd) {
    auto mk_btn = [&](const wchar_t* txt, int x, int y, int w, int h, int id) -> HWND {
        HWND c = CreateWindowExW(0, L"BUTTON", txt, WS_CHILD | WS_VISIBLE | BS_OWNERDRAW | WS_TABSTOP,
                                 S(x), S(y), S(w), S(h), hwnd, reinterpret_cast<HMENU>(static_cast<INT_PTR>(id)), nullptr, nullptr);
        attach_hover(c);
        return c;
    };

    auto mk_edit = [&](const wchar_t* cue, DWORD extra_style, int x, int y, int w, int h, int id) -> HWND {
        HWND c = CreateWindowExW(0, L"EDIT", L"", WS_CHILD | WS_VISIBLE | ES_AUTOHSCROLL | WS_TABSTOP | extra_style,
                                 S(x), S(y), S(w), S(h), hwnd, reinterpret_cast<HMENU>(static_cast<INT_PTR>(id)), nullptr, nullptr);
        SendMessageW(c, WM_SETFONT, reinterpret_cast<WPARAM>(g_app.font_body), TRUE);
        if (cue && cue[0]) {
            g_app.edit_placeholders[c] = cue;
            SetWindowSubclass(c, placeholder_edit_proc, 3, 0);
        }
        return c;
    };

    g_app.seg_auto   = mk_btn(L"Автоматический", 24, 148, 204, 30, IDC_SEG_AUTO);
    g_app.seg_manual = mk_btn(L"Ручной",         232, 148, 204, 30, IDC_SEG_MANUAL);

    g_app.edit_ps3_ip   = mk_edit(L"IP-адрес PS3", 0, 44, 236, 152, 20, IDC_EDIT_PS3_IP);
    g_app.edit_poll_sec = mk_edit(L"Опрос (сек)", ES_NUMBER, 218, 236, 82, 20, IDC_EDIT_POLL_SEC);
    g_app.btn_test_ps3  = mk_btn(L"Проверить", 318, 230, 106, 32, IDC_BTN_TEST_PS3);
    g_app.toggle_temps  = mk_btn(L"Показывать температуру CPU и RSX", 36, 280, 380, 26, IDC_TOGGLE_TEMPS);

    g_app.edit_search   = mk_edit(L"Название игры для поиска", 0, 44, 212, 372, 20, IDC_EDIT_SEARCH);
    g_app.combo_presets = mk_btn(L"", 36, 243, 388, 30, IDC_COMBO_PRESETS);
    refresh_game_catalog();

    g_app.edit_game     = mk_edit(L"Название игры", 0, 44, 286, 174, 20, IDC_EDIT_GAME);
    g_app.edit_title_id = mk_edit(L"BCES00797", ES_UPPERCASE, 240, 286, 80, 20, IDC_EDIT_TITLE_ID);
    g_app.btn_save_game = mk_btn(L"+ В список", 334, 280, 90, 30, IDC_BTN_SAVE_GAME);

    g_app.edit_state = mk_edit(L"PlayStation 3", 0, 44, 324, 372, 20, IDC_EDIT_STATE);

    g_app.btn_quick_xmb     = mk_btn(L"Меню XMB", 36, 354, 122, 28, IDC_BTN_QUICK_XMB);
    g_app.btn_quick_irisman = mk_btn(L"IRISMAN",  166, 354, 114, 28, IDC_BTN_QUICK_IRISMAN);
    g_app.btn_reset_timer   = mk_btn(L"Сброс таймера", 288, 354, 136, 28, IDC_BTN_RESET_TIMER);

    g_app.edit_app_id      = mk_edit(L"Application ID", 0, 44, 438, 250, 20, IDC_EDIT_APP_ID);
    g_app.btn_open_dev     = mk_btn(L"Портал Discord", 310, 432, 114, 32, IDC_BTN_OPEN_DEV);
    g_app.toggle_timer     = mk_btn(L"Таймер игры", 36, 478, 180, 24, IDC_TOGGLE_TIMER);
    g_app.toggle_min_tray  = mk_btn(L"Сворачивать в трей", 224, 478, 200, 24, IDC_TOGGLE_MIN_TRAY);
    g_app.toggle_autostart = mk_btn(L"Запускать вместе с Windows", 36, 506, 320, 24, IDC_TOGGLE_AUTOSTART);

    g_app.btn_toggle_rpc = mk_btn(L"Запустить RPC", 20, 556, 294, 40, IDC_BTN_TOGGLE_RPC);
    g_app.btn_refresh    = mk_btn(L"Обновить",      324, 556, 116, 40, IDC_BTN_REFRESH);
    g_app.link_issues    = mk_btn(L"Сообщить о проблеме", 145, 606, 170, 20, IDC_LINK_ISSUES);

    AppConfig cfg;
    {
        std::lock_guard<std::mutex> lock(g_app.cfg_mutex);
        cfg = g_app.cfg;
    }
    set_window_text_utf8(g_app.edit_app_id, cfg.discord_app_id);
    g_app.ui_mode_auto = (cfg.mode == 1);
    set_window_text_utf8(g_app.edit_game, cfg.manual_game);
    set_window_text_utf8(g_app.edit_title_id, cfg.manual_title_id);
    set_window_text_utf8(g_app.edit_state, cfg.manual_state);
    set_window_text_utf8(g_app.edit_ps3_ip, cfg.ps3_ip);
    set_window_text_utf8(g_app.edit_poll_sec, std::to_string(cfg.poll_interval_sec));
    g_app.ui_show_temps = cfg.show_temps;
    g_app.ui_show_timer = cfg.show_timer;
    g_app.ui_min_tray   = cfg.minimize_to_tray;
    g_app.ui_autostart  = cfg.autostart_windows;

    sync_mode_visibility();
}

void paint_window(HWND hwnd) {
    PAINTSTRUCT ps{};
    HDC hdc = BeginPaint(hwnd, &ps);

    RECT rc{};
    GetClientRect(hwnd, &rc);
    int w = rc.right - rc.left;
    int h = rc.bottom - rc.top;

    HDC memDC = CreateCompatibleDC(hdc);
    HBITMAP memBmp = CreateCompatibleBitmap(hdc, w, h);
    HGDIOBJ oldBmp = SelectObject(memDC, memBmp);

    FillRect(memDC, &rc, g_app.brush_canvas);

    Gdiplus::Graphics g(memDC);
    g.SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias);

    SetBkMode(memDC, TRANSPARENT);

    auto draw_text = [&](const std::string& text, HFONT font, COLORREF col, int x, int y, int tw, int th, UINT fmt = DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS) {
        std::wstring wt = utf8::utf8_to_wide(text);
        RECT tr{ S(x), S(y), S(x + tw), S(y + th) };
        SetTextColor(memDC, col);
        HGDIOBJ oldF = SelectObject(memDC, font);
        DrawTextW(memDC, wt.c_str(), -1, &tr, fmt | DT_NOPREFIX);
        SelectObject(memDC, oldF);
    };

    draw_text("PS3 Discord RPC", g_app.font_title, ui::color::TextPrimary, 20, 16, 220, 32);

    ui::fill_rounded_rect(g, SF(288.0f), SF(20.0f), SF(152.0f), SF(26.0f), SF(13.0f), ui::color::Surface);
    ui::draw_rounded_rect(g, SF(288.0f) + 0.5f, SF(20.0f) + 0.5f, SF(152.0f) - 1.0f, SF(26.0f) - 1.0f, SF(13.0f), ui::color::Border, 1.0f);
    Gdiplus::SolidBrush dotBrush(ui::to_gp(g_app.badge_color));
    g.FillEllipse(&dotBrush, SF(300.0f), SF(29.0f), SF(8.0f), SF(8.0f));
    draw_text(g_app.badge_text, g_app.font_small, ui::color::TextPrimary, 314, 20, 120, 26);

    ui::draw_card(g, S(20), S(60), S(420), S(72), g_app.dpi, 8.0f);
    draw_text("Текущая активность", g_app.font_section, ui::color::TextSection, 36, 66, 240, 18);
    draw_text(g_app.now_title, g_app.font_card_title, ui::color::TextPrimary, 36, 85, 388, 22);
    draw_text(g_app.now_subtitle, g_app.font_hint, ui::color::TextSecondary, 36, 108, 388, 18);

    ui::fill_rounded_rect(g, SF(20.0f), SF(144.0f), SF(420.0f), SF(38.0f), SF(8.0f), ui::color::InputBg);
    ui::draw_rounded_rect(g, SF(20.0f) + 0.5f, SF(144.0f) + 0.5f, SF(420.0f) - 1.0f, SF(38.0f) - 1.0f, SF(8.0f), ui::color::Border, 1.0f);

    ui::draw_card(g, S(20), S(194), S(420), S(196), g_app.dpi, 8.0f);
    if (g_app.ui_mode_auto) {
        draw_text("Подключение к PS3 (webMAN MOD)", g_app.font_section, ui::color::TextSection, 36, 202, 340, 18);
        ui::draw_input_frame(g, hwnd, g_app.edit_ps3_ip, g_app.focused_edit == g_app.edit_ps3_ip, g_app.dpi);
        ui::draw_input_frame(g, hwnd, g_app.edit_poll_sec, g_app.focused_edit == g_app.edit_poll_sec, g_app.dpi);
        draw_text("webMAN MOD работает в фоне на HEN и не мешает IRISMAN.", g_app.font_hint, ui::color::TextMuted, 36, 322, 388, 18);
        draw_text("Игра, обложка и температуры обновляются автоматически.", g_app.font_hint, ui::color::TextMuted, 36, 344, 388, 18);
    } else {
        ui::draw_input_frame(g, hwnd, g_app.edit_search, g_app.focused_edit == g_app.edit_search, g_app.dpi);
        ui::draw_input_frame(g, hwnd, g_app.edit_game, g_app.focused_edit == g_app.edit_game, g_app.dpi);
        ui::draw_input_frame(g, hwnd, g_app.edit_title_id, g_app.focused_edit == g_app.edit_title_id, g_app.dpi);
        ui::draw_input_frame(g, hwnd, g_app.edit_state, g_app.focused_edit == g_app.edit_state, g_app.dpi);
    }

    ui::draw_card(g, S(20), S(402), S(420), S(140), g_app.dpi, 8.0f);
    draw_text("Настройки Discord и запуска", g_app.font_section, ui::color::TextSection, 36, 408, 300, 18);
    ui::draw_input_frame(g, hwnd, g_app.edit_app_id, g_app.focused_edit == g_app.edit_app_id, g_app.dpi);

    BitBlt(hdc, 0, 0, w, h, memDC, 0, 0, SRCCOPY);
    SelectObject(memDC, oldBmp);
    DeleteObject(memBmp);
    DeleteDC(memDC);

    EndPaint(hwnd, &ps);
}

LRESULT CALLBACK wnd_proc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    switch (msg) {
        case WM_CREATE:
            ui::enable_dark_titlebar(hwnd);
            if (g_app.app_icon) SendMessageW(hwnd, WM_SETICON, ICON_BIG, reinterpret_cast<LPARAM>(g_app.app_icon));
            if (g_app.app_icon_sm) SendMessageW(hwnd, WM_SETICON, ICON_SMALL, reinterpret_cast<LPARAM>(g_app.app_icon_sm));
            create_controls(hwnd);
            add_tray_icon(hwnd);
            return 0;

        case WM_ERASEBKGND:
            return 1;

        case WM_PAINT:
            paint_window(hwnd);
            return 0;

        case WM_CTLCOLOREDIT:
        case WM_CTLCOLORLISTBOX: {
            HDC hdc = reinterpret_cast<HDC>(wParam);
            SetTextColor(hdc, ui::color::TextPrimary);
            SetBkColor(hdc, ui::color::InputBg);
            return reinterpret_cast<INT_PTR>(g_app.brush_input);
        }

        case WM_CTLCOLORSTATIC: {
            HDC hdc = reinterpret_cast<HDC>(wParam);
            SetTextColor(hdc, ui::color::TextSecondary);
            SetBkColor(hdc, ui::color::Surface);
            return reinterpret_cast<INT_PTR>(g_app.brush_surface);
        }

        case WM_DRAWITEM: {
            auto* dis = reinterpret_cast<DRAWITEMSTRUCT*>(lParam);
            bool hovered = (g_app.hovered_ctrl == dis->hwndItem);
            switch (dis->CtlID) {
                case IDC_BTN_TOGGLE_RPC:
                    ui::draw_button(dis, g_app.rpc_running.load() ? ui::ButtonKind::Danger : ui::ButtonKind::Primary, hovered, g_app.font_bold, g_app.dpi);
                    return TRUE;
                case IDC_BTN_REFRESH:
                    ui::draw_button(dis, ui::ButtonKind::Secondary, hovered, g_app.font_body, g_app.dpi, ui::color::Canvas);
                    return TRUE;
                case IDC_LINK_ISSUES: {
                    HDC hdc = dis->hDC;
                    RECT rc = dis->rcItem;
                    FillRect(hdc, &rc, g_app.brush_canvas);
                    SetBkMode(hdc, TRANSPARENT);
                    SetTextColor(hdc, hovered ? RGB(237, 237, 237) : RGB(138, 138, 138));
                    HGDIOBJ oldF = SelectObject(hdc, g_app.font_small);
                    DrawTextW(hdc, L"Сообщить о проблеме", -1, &rc, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
                    SelectObject(hdc, oldF);
                    return TRUE;
                }
                case IDC_BTN_OPEN_DEV:
                case IDC_BTN_TEST_PS3:
                case IDC_BTN_SAVE_GAME:
                case IDC_BTN_QUICK_XMB:
                case IDC_BTN_QUICK_IRISMAN:
                case IDC_BTN_RESET_TIMER:
                    ui::draw_button(dis, ui::ButtonKind::Secondary, hovered, g_app.font_body, g_app.dpi);
                    return TRUE;
                case IDC_SEG_AUTO:
                    ui::draw_button(dis, g_app.ui_mode_auto ? ui::ButtonKind::SegmentActive : ui::ButtonKind::SegmentInactive, hovered, g_app.font_bold, g_app.dpi);
                    return TRUE;
                case IDC_SEG_MANUAL:
                    ui::draw_button(dis, !g_app.ui_mode_auto ? ui::ButtonKind::SegmentActive : ui::ButtonKind::SegmentInactive, hovered, g_app.font_bold, g_app.dpi);
                    return TRUE;
                case IDC_COMBO_PRESETS:
                    draw_dark_combo_button(dis, hovered);
                    return TRUE;
                case IDC_TOGGLE_TEMPS:
                    ui::draw_toggle(dis, g_app.ui_show_temps, hovered, g_app.font_body, g_app.dpi);
                    return TRUE;
                case IDC_TOGGLE_TIMER:
                    ui::draw_toggle(dis, g_app.ui_show_timer, hovered, g_app.font_body, g_app.dpi);
                    return TRUE;
                case IDC_TOGGLE_MIN_TRAY:
                    ui::draw_toggle(dis, g_app.ui_min_tray, hovered, g_app.font_body, g_app.dpi);
                    return TRUE;
                case IDC_TOGGLE_AUTOSTART:
                    ui::draw_toggle(dis, g_app.ui_autostart, hovered, g_app.font_body, g_app.dpi);
                    return TRUE;
            }
            break;
        }

        case WM_COMMAND: {
            int id = LOWORD(wParam);
            int code = HIWORD(wParam);
            HWND ctrl = reinterpret_cast<HWND>(lParam);

            if (code == EN_SETFOCUS) {
                g_app.focused_edit = ctrl;
                InvalidateRect(hwnd, nullptr, FALSE);
            } else if (code == EN_KILLFOCUS) {
                if (g_app.focused_edit == ctrl) {
                    g_app.focused_edit = nullptr;
                    InvalidateRect(hwnd, nullptr, FALSE);
                }
            }

            switch (id) {
                case IDC_BTN_OPEN_DEV:
                    ShellExecuteW(hwnd, L"open", L"https://discord.com/developers/applications", nullptr, nullptr, SW_SHOWNORMAL);
                    return 0;

                case IDC_LINK_ISSUES:
                    ShellExecuteW(hwnd, L"open", L"https://github.com/Whatox/ps3-rpc/issues", nullptr, nullptr, SW_SHOWNORMAL);
                    return 0;

                case IDC_SEG_AUTO:
                    if (!g_app.ui_mode_auto) {
                        g_app.ui_mode_auto = true;
                        sync_mode_visibility();
                        read_ui_to_config();
                        notify_worker();
                    }
                    return 0;

                case IDC_SEG_MANUAL:
                    if (g_app.ui_mode_auto) {
                        g_app.ui_mode_auto = false;
                        sync_mode_visibility();
                        read_ui_to_config();
                        notify_worker();
                    }
                    return 0;

                case IDC_EDIT_SEARCH:
                    if (code == EN_CHANGE) {
                        std::string q = get_window_text_utf8(g_app.edit_search);
                        refresh_game_catalog(q);
                        if (!q.empty() && g_app.displayed_games.size() == 1) {
                            const auto& g = g_app.displayed_games[0];
                            set_window_text_utf8(g_app.edit_game, g.title);
                            set_window_text_utf8(g_app.edit_title_id, g.title_id);
                            read_ui_to_config();
                            notify_worker();
                        }
                    }
                    return 0;

                case IDC_COMBO_PRESETS:
                    open_game_dropdown();
                    return 0;

                case IDC_BTN_SAVE_GAME: {
                    std::string name = utf8::trim(get_window_text_utf8(g_app.edit_game));
                    std::string tid = utf8::to_upper_ascii(utf8::trim(get_window_text_utf8(g_app.edit_title_id)));
                    if (!name.empty()) {
                        config::save_custom_game(PS3GamePreset{ name, tid });
                        refresh_game_catalog(get_window_text_utf8(g_app.edit_search));
                        post_status(g_app.badge_text, g_app.badge_color, name, "Игра сохранена в личный список", "PS3 RPC: " + name);
                    }
                    return 0;
                }

                case IDC_BTN_QUICK_XMB:
                    apply_quick_preset("В меню XMB", "", "PlayStation 3");
                    return 0;

                case IDC_BTN_QUICK_IRISMAN:
                    apply_quick_preset("IRISMAN", "", "PlayStation 3 HEN");
                    return 0;

                case IDC_BTN_RESET_TIMER:
                    reset_game_timer();
                    notify_worker();
                    return 0;

                case IDC_BTN_TEST_PS3: {
                    read_ui_to_config();
                    std::string ip;
                    {
                        std::lock_guard<std::mutex> lock(g_app.cfg_mutex);
                        ip = g_app.cfg.ps3_ip;
                    }
                    EnableWindow(g_app.btn_test_ps3, FALSE);
                    InvalidateRect(g_app.btn_test_ps3, nullptr, FALSE);
                    post_status("Проверка", ui::color::Warning, "Проверка PS3...", "Запрос к " + ip + "/cpursx.ps3", "PS3 RPC: проверка PS3");
                    std::thread([ip, hwnd]() {
                        PS3Status st = ps3::fetch_webman_status(ip, 3000);
                        auto* result = new PS3Status(std::move(st));
                        PostMessageW(hwnd, WM_APP_TEST_RESULT, 0, reinterpret_cast<LPARAM>(result));
                    }).detach();
                    return 0;
                }

                case IDC_TOGGLE_TEMPS:
                    g_app.ui_show_temps = !g_app.ui_show_temps;
                    InvalidateRect(g_app.toggle_temps, nullptr, FALSE);
                    read_ui_to_config();
                    notify_worker();
                    return 0;

                case IDC_TOGGLE_TIMER:
                    g_app.ui_show_timer = !g_app.ui_show_timer;
                    InvalidateRect(g_app.toggle_timer, nullptr, FALSE);
                    read_ui_to_config();
                    notify_worker();
                    return 0;

                case IDC_TOGGLE_MIN_TRAY:
                    g_app.ui_min_tray = !g_app.ui_min_tray;
                    InvalidateRect(g_app.toggle_min_tray, nullptr, FALSE);
                    read_ui_to_config();
                    return 0;

                case IDC_TOGGLE_AUTOSTART:
                    g_app.ui_autostart = !g_app.ui_autostart;
                    InvalidateRect(g_app.toggle_autostart, nullptr, FALSE);
                    config::set_windows_autostart(g_app.ui_autostart);
                    read_ui_to_config();
                    return 0;

                case IDC_BTN_TOGGLE_RPC:
                    toggle_rpc();
                    return 0;

                case IDC_BTN_REFRESH:
                    read_ui_to_config();
                    notify_worker();
                    return 0;

                case IDM_TRAY_SHOW:
                    ShowWindow(hwnd, SW_SHOW);
                    ShowWindow(hwnd, SW_RESTORE);
                    SetForegroundWindow(hwnd);
                    return 0;

                case IDM_TRAY_XMB:
                    apply_quick_preset("В меню XMB", "", "PlayStation 3");
                    return 0;

                case IDM_TRAY_IRISMAN:
                    apply_quick_preset("IRISMAN", "", "PlayStation 3 HEN");
                    return 0;

                case IDM_TRAY_TOGGLE_RPC:
                    toggle_rpc();
                    return 0;

                case IDM_TRAY_EXIT:
                    read_ui_to_config();
                    DestroyWindow(hwnd);
                    return 0;
            }
            break;
        }

        case WM_APP_TRAY:
            if (lParam == WM_LBUTTONDBLCLK) {
                if (IsWindowVisible(hwnd)) {
                    ShowWindow(hwnd, SW_HIDE);
                } else {
                    ShowWindow(hwnd, SW_SHOW);
                    ShowWindow(hwnd, SW_RESTORE);
                    SetForegroundWindow(hwnd);
                }
            } else if (lParam == WM_RBUTTONUP) {
                show_tray_menu(hwnd);
            }
            return 0;

        case WM_APP_STATUS_UPDATE: {
            auto* p = reinterpret_cast<StatusPayload*>(lParam);
            if (p) {
                g_app.badge_text   = p->badge_text;
                g_app.badge_color  = p->badge_color;
                g_app.now_title    = p->now_title;
                g_app.now_subtitle = p->now_subtitle;
                update_tray_tooltip(p->tray_tip);
                RECT top_rc{ 0, 0, S(WIN_CLIENT_W), S(140) };
                InvalidateRect(hwnd, &top_rc, FALSE);
                delete p;
            }
            return 0;
        }

        case WM_APP_TEST_RESULT: {
            EnableWindow(g_app.btn_test_ps3, TRUE);
            InvalidateRect(g_app.btn_test_ps3, nullptr, FALSE);
            auto* st = reinterpret_cast<PS3Status*>(lParam);
            if (st) {
                if (st->online) {
                    std::string text = "PS3 в сети.\n\n";
                    text += st->in_game
                        ? ("Игра: " + st->game_title + " (" + st->title_id + ")\n")
                        : "Сейчас в меню XMB\n";
                    if (st->cpu_temp_c > 0 && st->rsx_temp_c > 0) {
                        text += "CPU: " + std::to_string(st->cpu_temp_c) + "\xC2\xB0" + "C | RSX: " +
                                std::to_string(st->rsx_temp_c) + "\xC2\xB0" + "C";
                    }
                    post_status("PS3 найдена", ui::color::Success, st->in_game ? st->game_title : "В меню XMB",
                                "Связь с webMAN MOD установлена", "PS3 RPC: связь установлена");
                    MessageBoxW(hwnd, utf8::utf8_to_wide(text).c_str(), L"Связь с PS3 установлена", MB_OK | MB_ICONINFORMATION);
                } else {
                    post_status("Нет связи", ui::color::Danger, "PS3 не отвечает", st->error, "PS3 RPC: PS3 не отвечает");
                    std::string text = "Не удалось подключиться к PS3:\n" + st->error +
                        "\n\nДля авто-режима нужен webMAN MOD. Если его нет, выберите режим IRISMAN (ручной).";
                    MessageBoxW(hwnd, utf8::utf8_to_wide(text).c_str(), L"Нет связи с PS3", MB_OK | MB_ICONWARNING);
                }
                delete st;
            }
            return 0;
        }

        case WM_MOVE:
            close_game_dropdown();
            return 0;

        case WM_CLOSE: {
            read_ui_to_config();
            if (g_app.ui_min_tray) {
                ShowWindow(hwnd, SW_HIDE);
                return 0;
            }
            DestroyWindow(hwnd);
            return 0;
        }

        case WM_DESTROY:
            remove_tray_icon();
            g_app.app_exiting.store(true);
            g_app.rpc_running.store(false);
            notify_worker();
            PostQuitMessage(0);
            return 0;
    }
    return DefWindowProcW(hwnd, msg, wParam, lParam);
}

}

int WINAPI wWinMain(HINSTANCE hInstance, HINSTANCE, LPWSTR lpCmdLine, int nCmdShow) {
    ui::enable_dpi_awareness();
    g_app.dpi = ui::get_system_dpi();

    HANDLE mutex = CreateMutexW(nullptr, TRUE, L"Local\\PS3DiscordRPC_SingleInstance");
    if (GetLastError() == ERROR_ALREADY_EXISTS) {
        HWND existing = FindWindowW(L"PS3DiscordRPC_WindowClass", nullptr);
        if (existing) {
            ShowWindow(existing, SW_SHOW);
            ShowWindow(existing, SW_RESTORE);
            SetForegroundWindow(existing);
        }
        if (mutex) CloseHandle(mutex);
        return 0;
    }

    ui::enable_dark_app_menus();

    Gdiplus::GdiplusStartupInput gpInput;
    ULONG_PTR gpToken = 0;
    Gdiplus::GdiplusStartup(&gpToken, &gpInput, nullptr);

    INITCOMMONCONTROLSEX icc{ sizeof(icc), ICC_STANDARD_CLASSES | ICC_WIN95_CLASSES };
    InitCommonControlsEx(&icc);

    g_app.cfg = config::load();
    g_app.font_title      = CreateFontW(-S(20), 0, 0, 0, FW_SEMIBOLD, FALSE, FALSE, FALSE, DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, DEFAULT_PITCH, L"Segoe UI");
    g_app.font_card_title = CreateFontW(-S(16), 0, 0, 0, FW_SEMIBOLD, FALSE, FALSE, FALSE, DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, DEFAULT_PITCH, L"Segoe UI");
    g_app.font_section    = CreateFontW(-S(13), 0, 0, 0, FW_SEMIBOLD, FALSE, FALSE, FALSE, DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, DEFAULT_PITCH, L"Segoe UI");
    g_app.font_hint       = CreateFontW(-S(12), 0, 0, 0, FW_NORMAL,   FALSE, FALSE, FALSE, DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, DEFAULT_PITCH, L"Segoe UI");
    g_app.font_body       = CreateFontW(-S(14), 0, 0, 0, FW_NORMAL,   FALSE, FALSE, FALSE, DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, DEFAULT_PITCH, L"Segoe UI");
    g_app.font_bold       = CreateFontW(-S(14), 0, 0, 0, FW_SEMIBOLD, FALSE, FALSE, FALSE, DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, DEFAULT_PITCH, L"Segoe UI");
    g_app.font_small      = CreateFontW(-S(12), 0, 0, 0, FW_NORMAL,   FALSE, FALSE, FALSE, DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, DEFAULT_PITCH, L"Segoe UI");

    g_app.brush_canvas  = CreateSolidBrush(ui::color::Canvas);
    g_app.brush_surface = CreateSolidBrush(ui::color::Surface);
    g_app.brush_input   = CreateSolidBrush(ui::color::InputBg);
    g_app.app_icon = static_cast<HICON>(LoadImageW(hInstance, MAKEINTRESOURCEW(101), IMAGE_ICON, 32, 32, LR_DEFAULTCOLOR));
    g_app.app_icon_sm = static_cast<HICON>(LoadImageW(hInstance, MAKEINTRESOURCEW(101), IMAGE_ICON, 16, 16, LR_DEFAULTCOLOR));
    if (!g_app.app_icon) g_app.app_icon = create_ps3_icon();
    if (!g_app.app_icon_sm) g_app.app_icon_sm = g_app.app_icon;

    WNDCLASSEXW wc{};
    wc.cbSize = sizeof(wc);
    wc.lpfnWndProc = wnd_proc;
    wc.hInstance = hInstance;
    wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    wc.hbrBackground = g_app.brush_canvas;
    wc.lpszClassName = L"PS3DiscordRPC_WindowClass";
    wc.hIcon = g_app.app_icon;
    wc.hIconSm = g_app.app_icon_sm;
    RegisterClassExW(&wc);

    RECT rc{ 0, 0, S(WIN_CLIENT_W), S(WIN_CLIENT_H) };
    DWORD style = WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX;
    AdjustWindowRect(&rc, style, FALSE);

    int win_w = rc.right - rc.left;
    int win_h = rc.bottom - rc.top;
    int screen_w = GetSystemMetrics(SM_CXSCREEN);
    int screen_h = GetSystemMetrics(SM_CYSCREEN);

    g_app.hwnd = CreateWindowExW(
        0,
        wc.lpszClassName,
        L"PS3 Discord RPC",
        style,
        (screen_w - win_w) / 2,
        (screen_h - win_h) / 2,
        win_w,
        win_h,
        nullptr,
        nullptr,
        hInstance,
        nullptr
    );

    WNDCLASSEXW dd_wc{};
    dd_wc.cbSize = sizeof(dd_wc);
    dd_wc.lpfnWndProc = dropdown_wnd_proc;
    dd_wc.hInstance = hInstance;
    dd_wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    dd_wc.lpszClassName = L"PS3DiscordRPC_DarkDropdown";
    RegisterClassExW(&dd_wc);

    g_app.dropdown_hwnd = CreateWindowExW(
        WS_EX_TOOLWINDOW | WS_EX_TOPMOST,
        dd_wc.lpszClassName,
        L"",
        WS_POPUP,
        0, 0, 100, 100,
        g_app.hwnd,
        nullptr,
        hInstance,
        nullptr
    );

    g_app.worker_thread = std::thread(worker_loop);

    bool start_minimized = (lpCmdLine && wcsstr(lpCmdLine, L"--minimized") != nullptr);
    if (start_minimized) {
        ShowWindow(g_app.hwnd, SW_HIDE);
        if (!g_app.cfg.discord_app_id.empty()) {
            toggle_rpc();
        }
    } else {
        ShowWindow(g_app.hwnd, nCmdShow);
        UpdateWindow(g_app.hwnd);
    }

    MSG msg{};
    while (GetMessageW(&msg, nullptr, 0, 0) > 0) {
        if (!IsDialogMessageW(g_app.hwnd, &msg)) {
            TranslateMessage(&msg);
            DispatchMessageW(&msg);
        }
    }

    g_app.app_exiting.store(true);
    notify_worker();
    if (g_app.worker_thread.joinable()) {
        g_app.worker_thread.join();
    }

    DeleteObject(g_app.font_title);
    DeleteObject(g_app.font_card_title);
    DeleteObject(g_app.font_section);
    DeleteObject(g_app.font_hint);
    DeleteObject(g_app.font_body);
    DeleteObject(g_app.font_bold);
    DeleteObject(g_app.font_small);
    DeleteObject(g_app.brush_canvas);
    DeleteObject(g_app.brush_surface);
    DeleteObject(g_app.brush_input);
    if (g_app.app_icon_sm && g_app.app_icon_sm != g_app.app_icon) DestroyIcon(g_app.app_icon_sm);
    if (g_app.app_icon) DestroyIcon(g_app.app_icon);

    Gdiplus::GdiplusShutdown(gpToken);
    if (mutex) CloseHandle(mutex);
    return 0;
}
