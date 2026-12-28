#pragma once
#include <windows.h>
#include <objidl.h>
#include <gdiplus.h>
#include <dwmapi.h>
#include <string>

namespace ui {

namespace color {
    constexpr COLORREF Canvas        = RGB(0, 0, 0);
    constexpr COLORREF Surface       = RGB(11, 11, 11);
    constexpr COLORREF SurfaceHover  = RGB(22, 22, 22);
    constexpr COLORREF InputBg       = RGB(5, 5, 5);
    constexpr COLORREF Border        = RGB(31, 31, 31);
    constexpr COLORREF BorderHover   = RGB(58, 58, 58);
    constexpr COLORREF BorderFocus   = RGB(250, 250, 250);

    constexpr COLORREF Primary       = RGB(250, 250, 250);
    constexpr COLORREF PrimaryHover  = RGB(228, 228, 231);
    constexpr COLORREF PrimaryActive = RGB(205, 205, 210);
    constexpr COLORREF PrimaryInk    = RGB(9, 9, 11);

    constexpr COLORREF Success       = RGB(22, 163, 74);
    constexpr COLORREF Warning       = RGB(217, 119, 6);
    constexpr COLORREF Danger        = RGB(220, 38, 38);
    constexpr COLORREF DangerHover   = RGB(239, 68, 68);
    constexpr COLORREF DangerActive  = RGB(185, 28, 28);
    constexpr COLORREF MutedDot      = RGB(82, 82, 91);

    constexpr COLORREF TextPrimary   = RGB(250, 250, 250);
    constexpr COLORREF TextSecondary = RGB(160, 160, 160);
    constexpr COLORREF TextSection   = RGB(176, 176, 176);
    constexpr COLORREF TextMuted     = RGB(160, 160, 160);
}

inline Gdiplus::Color to_gp(COLORREF c, BYTE alpha = 255) {
    return Gdiplus::Color(alpha, GetRValue(c), GetGValue(c), GetBValue(c));
}

inline void enable_dpi_awareness() {
    HMODULE user32 = GetModuleHandleW(L"user32.dll");
    if (user32) {
        using SetDpiCtxFn = BOOL(WINAPI*)(DPI_AWARENESS_CONTEXT);
        auto fn = reinterpret_cast<SetDpiCtxFn>(GetProcAddress(user32, "SetProcessDpiAwarenessContext"));
        if (fn && fn(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2)) {
            return;
        }
    }
    SetProcessDPIAware();
}

inline int get_system_dpi() {
    HMODULE user32 = GetModuleHandleW(L"user32.dll");
    if (user32) {
        using GetDpiForSystemFn = UINT(WINAPI*)();
        auto fn = reinterpret_cast<GetDpiForSystemFn>(GetProcAddress(user32, "GetDpiForSystem"));
        if (fn) {
            UINT d = fn();
            if (d >= 96) return static_cast<int>(d);
        }
    }
    HDC hdc = GetDC(nullptr);
    int dpi = hdc ? GetDeviceCaps(hdc, LOGPIXELSX) : 96;
    if (hdc) ReleaseDC(nullptr, hdc);
    return dpi >= 96 ? dpi : 96;
}

inline int scale_px(int px, int dpi) {
    return MulDiv(px, dpi, 96);
}

inline float scale_f(float px, int dpi) {
    return px * static_cast<float>(dpi) / 96.0f;
}

inline void enable_dark_app_menus() {
    HMODULE ux = LoadLibraryW(L"uxtheme.dll");
    if (!ux) return;
    using SetPreferredAppModeFn = int(WINAPI*)(int);
    using FlushMenuThemesFn = void(WINAPI*)();
    auto set_mode = reinterpret_cast<SetPreferredAppModeFn>(GetProcAddress(ux, MAKEINTRESOURCEA(135)));
    auto flush_menus = reinterpret_cast<FlushMenuThemesFn>(GetProcAddress(ux, MAKEINTRESOURCEA(136)));
    if (set_mode) set_mode(2);
    if (flush_menus) flush_menus();
}

inline void enable_dark_titlebar(HWND hwnd) {
    HMODULE ux = GetModuleHandleW(L"uxtheme.dll");
    if (ux) {
        using AllowDarkModeForWindowFn = bool(WINAPI*)(HWND, bool);
        auto allow_dark = reinterpret_cast<AllowDarkModeForWindowFn>(GetProcAddress(ux, MAKEINTRESOURCEA(133)));
        if (allow_dark) allow_dark(hwnd, true);
    }

    BOOL dark = TRUE;
    if (FAILED(DwmSetWindowAttribute(hwnd, 20, &dark, sizeof(dark)))) {
        DwmSetWindowAttribute(hwnd, 19, &dark, sizeof(dark));
    }
    DWORD corner = 2;
    DwmSetWindowAttribute(hwnd, 33, &corner, sizeof(corner));

    COLORREF caption_col = color::Canvas;
    COLORREF border_col  = color::Border;
    DwmSetWindowAttribute(hwnd, 35, &caption_col, sizeof(caption_col));
    DwmSetWindowAttribute(hwnd, 34, &border_col, sizeof(border_col));
}

inline void add_rounded_rect(Gdiplus::GraphicsPath& path, float x, float y, float w, float h, float r) {
    float d = r * 2.0f;
    if (d > w) d = w;
    if (d > h) d = h;
    path.AddArc(x, y, d, d, 180.0f, 90.0f);
    path.AddArc(x + w - d, y, d, d, 270.0f, 90.0f);
    path.AddArc(x + w - d, y + h - d, d, d, 0.0f, 90.0f);
    path.AddArc(x, y + h - d, d, d, 90.0f, 90.0f);
    path.CloseFigure();
}

inline void fill_rounded_rect(Gdiplus::Graphics& g, float x, float y, float w, float h, float r, COLORREF fill, BYTE alpha = 255) {
    Gdiplus::GraphicsPath path;
    add_rounded_rect(path, x, y, w, h, r);
    Gdiplus::SolidBrush brush(to_gp(fill, alpha));
    g.FillPath(&brush, &path);
}

inline void draw_rounded_rect(Gdiplus::Graphics& g, float x, float y, float w, float h, float r, COLORREF stroke, float width = 1.0f, BYTE alpha = 255) {
    Gdiplus::GraphicsPath path;
    add_rounded_rect(path, x, y, w, h, r);
    Gdiplus::Pen pen(to_gp(stroke, alpha), width);
    g.DrawPath(&pen, &path);
}

inline void draw_card(Gdiplus::Graphics& g, int x, int y, int w, int h, int dpi, float radius = 8.0f) {
    float r = scale_f(radius, dpi);
    fill_rounded_rect(g, static_cast<float>(x), static_cast<float>(y), static_cast<float>(w), static_cast<float>(h), r, color::Surface);
    draw_rounded_rect(g, static_cast<float>(x) + 0.5f, static_cast<float>(y) + 0.5f, static_cast<float>(w) - 1.0f, static_cast<float>(h) - 1.0f, r, color::Border, 1.0f);
}

inline void draw_input_frame(Gdiplus::Graphics& g, HWND parent, HWND edit, bool focused, int dpi) {
    if (!edit || !IsWindowVisible(edit)) return;
    RECT rc{};
    GetWindowRect(edit, &rc);
    MapWindowPoints(HWND_DESKTOP, parent, reinterpret_cast<LPPOINT>(&rc), 2);
    int pad_x = scale_px(8, dpi);
    int pad_y = scale_px(5, dpi);
    float x = static_cast<float>(rc.left - pad_x);
    float y = static_cast<float>(rc.top - pad_y);
    float w = static_cast<float>((rc.right - rc.left) + pad_x * 2);
    float h = static_cast<float>((rc.bottom - rc.top) + pad_y * 2);
    float r = scale_f(6.0f, dpi);
    fill_rounded_rect(g, x, y, w, h, r, color::InputBg);
    draw_rounded_rect(g, x + 0.5f, y + 0.5f, w - 1.0f, h - 1.0f, r, focused ? color::BorderFocus : color::Border, focused ? 1.5f : 1.0f);
}

enum class ButtonKind {
    Primary,
    Danger,
    Secondary,
    Ghost,
    SegmentActive,
    SegmentInactive
};

inline void draw_button(const DRAWITEMSTRUCT* dis, ButtonKind kind, bool hovered, HFONT font, int dpi, COLORREF parent_bg_override = CLR_INVALID) {
    HDC hdc = dis->hDC;
    RECT rc = dis->rcItem;
    int w = rc.right - rc.left;
    int h = rc.bottom - rc.top;
    bool pressed = (dis->itemState & ODS_SELECTED) != 0;
    bool disabled = (dis->itemState & ODS_DISABLED) != 0;

    HDC memDC = CreateCompatibleDC(hdc);
    HBITMAP memBmp = CreateCompatibleBitmap(hdc, w, h);
    HGDIOBJ oldBmp = SelectObject(memDC, memBmp);

    COLORREF parent_bg = (parent_bg_override != CLR_INVALID)
        ? parent_bg_override
        : ((kind == ButtonKind::SegmentActive || kind == ButtonKind::SegmentInactive)
            ? color::InputBg
            : (kind == ButtonKind::Primary || kind == ButtonKind::Danger || kind == ButtonKind::Ghost ? color::Canvas : color::Surface));
    HBRUSH bgBrush = CreateSolidBrush(parent_bg);
    RECT full{ 0, 0, w, h };
    FillRect(memDC, &full, bgBrush);
    DeleteObject(bgBrush);

    Gdiplus::Graphics g(memDC);
    g.SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias);

    COLORREF fill = color::SurfaceHover;
    COLORREF border = color::Border;
    COLORREF text_col = color::TextPrimary;
    bool draw_border = true;
    float radius = scale_f(7.0f, dpi);

    switch (kind) {
        case ButtonKind::Primary:
            fill = pressed ? color::PrimaryActive : (hovered ? color::PrimaryHover : color::Primary);
            text_col = color::PrimaryInk;
            draw_border = false;
            break;
        case ButtonKind::Danger:
            fill = pressed ? color::DangerActive : (hovered ? color::DangerHover : color::Danger);
            text_col = color::TextPrimary;
            draw_border = false;
            break;
        case ButtonKind::Secondary:
            fill = pressed ? color::Border : (hovered ? RGB(28, 28, 30) : color::SurfaceHover);
            border = hovered ? color::BorderHover : color::Border;
            break;
        case ButtonKind::Ghost:
            fill = pressed ? color::SurfaceHover : (hovered ? color::Surface : color::Canvas);
            border = hovered ? color::Border : color::Canvas;
            text_col = hovered ? color::TextPrimary : color::TextSecondary;
            break;
        case ButtonKind::SegmentActive:
            fill = color::Primary;
            text_col = color::PrimaryInk;
            draw_border = false;
            radius = scale_f(6.0f, dpi);
            break;
        case ButtonKind::SegmentInactive:
            fill = hovered ? color::Surface : color::InputBg;
            draw_border = false;
            text_col = hovered ? color::TextPrimary : color::TextSecondary;
            radius = scale_f(6.0f, dpi);
            break;
    }

    if (disabled) {
        fill = color::InputBg;
        border = color::Border;
        text_col = color::TextMuted;
    }

    fill_rounded_rect(g, 0.5f, 0.5f, static_cast<float>(w) - 1.0f, static_cast<float>(h) - 1.0f, radius, fill);
    if (draw_border) {
        draw_rounded_rect(g, 0.5f, 0.5f, static_cast<float>(w) - 1.0f, static_cast<float>(h) - 1.0f, radius, border, 1.0f);
    }

    wchar_t text[256] = {};
    GetWindowTextW(dis->hwndItem, text, 256);

    SetBkMode(memDC, TRANSPARENT);
    SetTextColor(memDC, text_col);
    HGDIOBJ oldFont = SelectObject(memDC, font);
    DrawTextW(memDC, text, -1, &full, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
    SelectObject(memDC, oldFont);

    BitBlt(hdc, rc.left, rc.top, w, h, memDC, 0, 0, SRCCOPY);
    SelectObject(memDC, oldBmp);
    DeleteObject(memBmp);
    DeleteDC(memDC);
}

inline void draw_toggle(const DRAWITEMSTRUCT* dis, bool checked, bool hovered, HFONT font, int dpi) {
    HDC hdc = dis->hDC;
    RECT rc = dis->rcItem;
    int w = rc.right - rc.left;
    int h = rc.bottom - rc.top;

    HDC memDC = CreateCompatibleDC(hdc);
    HBITMAP memBmp = CreateCompatibleBitmap(hdc, w, h);
    HGDIOBJ oldBmp = SelectObject(memDC, memBmp);

    HBRUSH bgBrush = CreateSolidBrush(color::Surface);
    RECT full{ 0, 0, w, h };
    FillRect(memDC, &full, bgBrush);
    DeleteObject(bgBrush);

    Gdiplus::Graphics g(memDC);
    g.SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias);

    float track_w = scale_f(34.0f, dpi);
    float track_h = scale_f(18.0f, dpi);
    float ty = (static_cast<float>(h) - track_h) * 0.5f;
    COLORREF track_col = checked
        ? (hovered ? color::PrimaryHover : color::Primary)
        : (hovered ? RGB(42, 42, 46) : RGB(31, 31, 35));
    fill_rounded_rect(g, 0.5f, ty, track_w, track_h, track_h * 0.5f, track_col);

    float knob_d = scale_f(12.0f, dpi);
    float inset  = scale_f(3.0f, dpi);
    float kx = checked ? (track_w - knob_d - inset) : inset;
    float ky = ty + (track_h - knob_d) * 0.5f;
    Gdiplus::SolidBrush knobBrush(to_gp(checked ? color::PrimaryInk : color::TextSecondary));
    g.FillEllipse(&knobBrush, kx, ky, knob_d, knob_d);

    wchar_t text[256] = {};
    GetWindowTextW(dis->hwndItem, text, 256);

    RECT text_rc{ scale_px(44, dpi), 0, w, h };
    SetBkMode(memDC, TRANSPARENT);
    SetTextColor(memDC, hovered ? color::TextPrimary : color::TextSecondary);
    HGDIOBJ oldFont = SelectObject(memDC, font);
    DrawTextW(memDC, text, -1, &text_rc, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
    SelectObject(memDC, oldFont);

    BitBlt(hdc, rc.left, rc.top, w, h, memDC, 0, 0, SRCCOPY);
    SelectObject(memDC, oldBmp);
    DeleteObject(memBmp);
    DeleteDC(memDC);
}

}
