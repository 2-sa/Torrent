#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif

#include "InstallEngine.hpp"
#include "Resource.h"

#include <Windows.h>
#include <d2d1.h>
#include <dwmapi.h>
#include <dwrite.h>
#include <wincodec.h>
#include <windowsx.h>
#include <wrl/client.h>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cwchar>
#include <string>
#include <thread>

using Microsoft::WRL::ComPtr;
using qbt::installer::InstallEngine;
using qbt::installer::InstallResult;

namespace {

constexpr wchar_t kClassName[] = L"qBittorrentModernSetupSplash";
constexpr UINT kMsgProgress = WM_APP + 1;
constexpr UINT kMsgDone = WM_APP + 2;
constexpr UINT_PTR kTimerAnim = 1;
constexpr UINT_PTR kTimerClose = 2;

struct ProgressPayload {
    int percent = 0;
    std::wstring status;
};

struct SplashState {
    HWND hwnd = nullptr;
    int width = 320;
    int height = 320;
    float dpiScale = 1.0f;
    bool arabic = false;
    bool uninstallMode = false;
    bool completed = false;
    bool failed = false;
    bool closeBtnHover = false;

    int targetPercent = 6;
    float displayPercent = 6.0f;

    std::wstring status;
    std::wstring errorText;
    std::wstring errorDetail;

    ComPtr<ID2D1Factory> d2d;
    ComPtr<IDWriteFactory> dwrite;
    ComPtr<ID2D1HwndRenderTarget> rt;
    ComPtr<ID2D1SolidColorBrush> brush;
    ComPtr<ID2D1Bitmap> iconBmp;
    ComPtr<IDWriteTextFormat> titleFmt;
    ComPtr<IDWriteTextFormat> statusFmt;
    ComPtr<IDWriteTextFormat> pctFmt;
    ComPtr<IDWriteTextFormat> errFmt;
};

SplashState* g_state = nullptr;

inline const wchar_t* LText(bool arabic, const wchar_t* ar, const wchar_t* en) {
    return arabic ? ar : en;
}

D2D1_COLOR_F Hex(uint32_t rgb, float a = 1.0f) {
    return D2D1::ColorF(
        static_cast<float>((rgb >> 16) & 0xFFU) / 255.0f,
        static_cast<float>((rgb >> 8) & 0xFFU) / 255.0f,
        static_cast<float>(rgb & 0xFFU) / 255.0f,
        a);
}

ComPtr<ID2D1Bitmap> LoadInstallerIconBitmap(ID2D1RenderTarget* rt) {
    if (!rt) {
        return nullptr;
    }
    HICON hIcon = static_cast<HICON>(LoadImageW(
        GetModuleHandleW(nullptr),
        MAKEINTRESOURCEW(IDI_INSTALLER),
        IMAGE_ICON, 128, 128, LR_DEFAULTCOLOR));
    if (!hIcon) {
        return nullptr;
    }

    ComPtr<IWICImagingFactory> wic;
    ComPtr<IWICBitmap> wicBmp;
    ComPtr<IWICFormatConverter> converter;
    ComPtr<ID2D1Bitmap> d2dBmp;

    if (SUCCEEDED(CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&wic)))
        && SUCCEEDED(wic->CreateBitmapFromHICON(hIcon, &wicBmp))
        && SUCCEEDED(wic->CreateFormatConverter(&converter))
        && SUCCEEDED(converter->Initialize(
            wicBmp.Get(),
            GUID_WICPixelFormat32bppPBGRA,
            WICBitmapDitherTypeNone,
            nullptr, 0.0,
            WICBitmapPaletteTypeCustom))) {
        rt->CreateBitmapFromWicBitmap(converter.Get(), nullptr, &d2dBmp);
    }

    DestroyIcon(hIcon);
    return d2dBmp;
}

void EnsureRt(SplashState& s) {
    if (s.rt || !s.hwnd || !s.d2d) {
        return;
    }
    RECT rc{};
    GetClientRect(s.hwnd, &rc);
    const UINT32 pxW = static_cast<UINT32>(std::max<LONG>(1, rc.right - rc.left));
    const UINT32 pxH = static_cast<UINT32>(std::max<LONG>(1, rc.bottom - rc.top));
    s.d2d->CreateHwndRenderTarget(
        D2D1::RenderTargetProperties(
            D2D1_RENDER_TARGET_TYPE_DEFAULT,
            D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_PREMULTIPLIED),
            96.0f, 96.0f),
        D2D1::HwndRenderTargetProperties(s.hwnd, D2D1::SizeU(pxW, pxH)),
        &s.rt);
    if (s.rt) {
        s.rt->CreateSolidColorBrush(Hex(0xFFFFFF), &s.brush);
        s.iconBmp = LoadInstallerIconBitmap(s.rt.Get());
    }
}

bool HitCloseButton(const SplashState& s, int x, int y) {
    if (!s.failed) {
        return false;
    }
    const int btnTop = s.height - 46;
    const int btnBottom = s.height - 16;
    return x >= 106 && x <= 214 && y >= btnTop && y <= btnBottom;
}

void RenderSplash(SplashState& s) {
    EnsureRt(s);
    if (!s.rt) {
        return;
    }

    s.rt->BeginDraw();
    s.rt->SetTransform(D2D1::Matrix3x2F::Scale(s.dpiScale, s.dpiScale));
    // Modern Dark UI surface (#141519)
    s.rt->Clear(Hex(0x141519));

    auto fillRound = [&](float x, float y, float w, float h, float r, D2D1_COLOR_F c) {
        s.brush->SetColor(c);
        s.rt->FillRoundedRectangle(D2D1::RoundedRect(D2D1::RectF(x, y, x + w, y + h), r, r), s.brush.Get());
    };
    auto strokeRound = [&](float x, float y, float w, float h, float r, D2D1_COLOR_F c, float wdt = 1.0f) {
        s.brush->SetColor(c);
        s.rt->DrawRoundedRectangle(D2D1::RoundedRect(D2D1::RectF(x, y, x + w, y + h), r, r), s.brush.Get(), wdt);
    };

    const float fw = static_cast<float>(s.width);
    const float fh = static_cast<float>(s.height);

    // Subtle crisp border matching Modern Dark UI (#262830)
    strokeRound(0.5f, 0.5f, fw - 1.0f, fh - 1.0f, 12.0f, Hex(0x262830), 1.0f);

    if (!s.uninstallMode && s.iconBmp) {
        const float iconSize = 72.0f;
        const float iconX = (fw - iconSize) * 0.5f;
        const float iconY = 44.0f;
        s.rt->DrawBitmap(
            s.iconBmp.Get(),
            D2D1::RectF(iconX, iconY, iconX + iconSize, iconY + iconSize),
            1.0f,
            D2D1_BITMAP_INTERPOLATION_MODE_LINEAR);
    }

    const float titleY = s.uninstallMode ? 36.0f : 130.0f;
    s.brush->SetColor(Hex(0xF4F4F5));
    if (s.titleFmt) {
        constexpr wchar_t kTitle[] = L"qBittorrent";
        s.rt->DrawTextW(kTitle, 11, s.titleFmt.Get(), D2D1::RectF(20.0f, titleY, fw - 20.0f, titleY + 30.0f), s.brush.Get());
    }

    const float statusY = titleY + 34.0f;
    s.brush->SetColor(Hex(0x949BA4));
    if (s.statusFmt) {
        s.rt->DrawTextW(
            s.status.c_str(),
            static_cast<UINT32>(s.status.size()),
            s.statusFmt.Get(),
            D2D1::RectF(20.0f, statusY, fw - 20.0f, statusY + 24.0f),
            s.brush.Get());
    }

    // Progress bar (Discord Blurple #5865F2, green #23A55A on success, red #DA373C on error)
    const float barY = statusY + 38.0f;
    const float barW = fw - 80.0f;
    const float barH = 6.0f;
    fillRound(40.0f, barY, barW, barH, 3.0f, Hex(0x23252D));

    const float clampedPct = std::clamp(s.displayPercent, 0.0f, 100.0f);
    const float fillW = std::max(10.0f, barW * (clampedPct / 100.0f));
    const uint32_t barColor = s.failed ? 0xDA373CU : (s.completed ? 0x23A55AU : 0x5865F2U);
    fillRound(40.0f, barY, fillW, barH, 3.0f, Hex(barColor));

    if (!s.failed) {
        const int roundedPct = static_cast<int>(std::lround(clampedPct));
        const std::wstring pctStr = std::to_wstring(roundedPct) + L"%";
        s.brush->SetColor(Hex(0x6D7280));
        if (s.pctFmt) {
            s.rt->DrawTextW(
                pctStr.c_str(),
                static_cast<UINT32>(pctStr.size()),
                s.pctFmt.Get(),
                D2D1::RectF(40.0f, barY + 12.0f, fw - 40.0f, barY + 30.0f),
                s.brush.Get());
        }
    } else {
        s.brush->SetColor(Hex(0xF23F43));
        if (s.errFmt) {
            s.rt->DrawTextW(
                s.errorText.c_str(),
                static_cast<UINT32>(s.errorText.size()),
                s.errFmt.Get(),
                D2D1::RectF(20.0f, barY + 14.0f, fw - 20.0f, barY + 34.0f),
                s.brush.Get());
            s.brush->SetColor(Hex(0x949BA4));
            s.rt->DrawTextW(
                s.errorDetail.c_str(),
                static_cast<UINT32>(s.errorDetail.size()),
                s.errFmt.Get(),
                D2D1::RectF(20.0f, barY + 34.0f, fw - 20.0f, barY + 62.0f),
                s.brush.Get());
        }

        const float btnY = fh - 46.0f;
        fillRound(106.0f, btnY, 108.0f, 30.0f, 8.0f, s.closeBtnHover ? Hex(0x2B2D36) : Hex(0x1E2028));
        strokeRound(106.0f, btnY, 108.0f, 30.0f, 8.0f, Hex(0x323540), 1.0f);
        s.brush->SetColor(Hex(0xF4F4F5));
        if (s.statusFmt) {
            const wchar_t* closeLbl = LText(s.arabic, L"إغلاق", L"Close");
            s.rt->DrawTextW(
                closeLbl,
                static_cast<UINT32>(wcslen(closeLbl)),
                s.statusFmt.Get(),
                D2D1::RectF(106.0f, btnY, 214.0f, btnY + 30.0f),
                s.brush.Get());
        }
    }

    if (s.rt->EndDraw() == D2DERR_RECREATE_TARGET) {
        s.iconBmp.Reset();
        s.brush.Reset();
        s.rt.Reset();
    }
}

LRESULT CALLBACK SplashWndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    switch (msg) {
        case WM_PAINT: {
            PAINTSTRUCT ps{};
            BeginPaint(hwnd, &ps);
            if (g_state) {
                RenderSplash(*g_state);
            }
            EndPaint(hwnd, &ps);
            return 0;
        }
        case WM_ERASEBKGND:
            return 1;
        case WM_MOUSEMOVE: {
            if (g_state && g_state->failed) {
                const float scale = (g_state->dpiScale > 0.0f) ? g_state->dpiScale : 1.0f;
                const int x = static_cast<int>(static_cast<float>(GET_X_LPARAM(lParam)) / scale);
                const int y = static_cast<int>(static_cast<float>(GET_Y_LPARAM(lParam)) / scale);
                const bool hover = HitCloseButton(*g_state, x, y);
                if (hover != g_state->closeBtnHover) {
                    g_state->closeBtnHover = hover;
                    InvalidateRect(hwnd, nullptr, FALSE);
                }
            }
            return 0;
        }
        case WM_LBUTTONDOWN: {
            const float scale = (g_state && g_state->dpiScale > 0.0f) ? g_state->dpiScale : 1.0f;
            const int x = static_cast<int>(static_cast<float>(GET_X_LPARAM(lParam)) / scale);
            const int y = static_cast<int>(static_cast<float>(GET_Y_LPARAM(lParam)) / scale);
            if (g_state && HitCloseButton(*g_state, x, y)) {
                PostQuitMessage(1);
                return 0;
            }
            ReleaseCapture();
            SendMessageW(hwnd, WM_NCLBUTTONDOWN, HTCAPTION, 0);
            return 0;
        }
        case kMsgProgress: {
            auto* p = reinterpret_cast<ProgressPayload*>(lParam);
            if (p && g_state) {
                g_state->targetPercent = std::clamp(p->percent, 0, 100);
                g_state->status = std::move(p->status);
                InvalidateRect(hwnd, nullptr, FALSE);
            }
            delete p;
            return 0;
        }
        case kMsgDone: {
            auto* r = reinterpret_cast<InstallResult*>(lParam);
            if (r && g_state) {
                if (r->success) {
                    if (!g_state->uninstallMode) {
                        InstallEngine::LaunchInstalledApp(r->installedExePath);
                    }
                    g_state->completed = true;
                    g_state->targetPercent = 100;
                    g_state->displayPercent = 100.0f;
                    g_state->status = g_state->uninstallMode
                        ? LText(g_state->arabic, L"أُزيل qBittorrent بنجاح.", L"qBittorrent removed.")
                        : LText(g_state->arabic, L"اكتمل التثبيت!", L"Installation complete!");
                    InvalidateRect(hwnd, nullptr, FALSE);
                    SetTimer(hwnd, kTimerClose, 650, nullptr);
                } else {
                    g_state->failed = true;
                    g_state->status = g_state->uninstallMode
                        ? LText(g_state->arabic, L"تعذّرت الإزالة", L"Uninstall failed")
                        : LText(g_state->arabic, L"تعذّر التثبيت", L"Installation failed");
                    g_state->errorText = std::wstring(LText(g_state->arabic, L"خطأ في خطوة: ", L"Failed step: ")) + r->stepLabel;
                    g_state->errorDetail = r->errorDetail;
                    InvalidateRect(hwnd, nullptr, FALSE);
                }
            }
            delete r;
            return 0;
        }
        case WM_TIMER: {
            if (wParam == kTimerAnim && g_state) {
                const float diff = static_cast<float>(g_state->targetPercent) - g_state->displayPercent;
                if (std::fabs(diff) > 0.25f) {
                    g_state->displayPercent += diff * 0.2f;
                    InvalidateRect(hwnd, nullptr, FALSE);
                } else if (g_state->displayPercent != static_cast<float>(g_state->targetPercent)) {
                    g_state->displayPercent = static_cast<float>(g_state->targetPercent);
                    InvalidateRect(hwnd, nullptr, FALSE);
                }
                return 0;
            }
            if (wParam == kTimerClose) {
                KillTimer(hwnd, kTimerClose);
                KillTimer(hwnd, kTimerAnim);
                PostQuitMessage(0);
                return 0;
            }
            break;
        }
        case WM_DESTROY:
            KillTimer(hwnd, kTimerAnim);
            KillTimer(hwnd, kTimerClose);
            PostQuitMessage(0);
            return 0;
        default:
            break;
    }
    return DefWindowProcW(hwnd, msg, wParam, lParam);
}

} // namespace

int WINAPI wWinMain(HINSTANCE hInstance, HINSTANCE, PWSTR lpCmdLine, int) {
    const HRESULT coHr = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);

    // Headless silent install / update mode (zero interruption).
    if (lpCmdLine && wcsstr(lpCmdLine, L"--silent") != nullptr && wcsstr(lpCmdLine, L"--uninstall") == nullptr) {
        InstallResult res = InstallEngine::Install({});
        if (res.success) {
            InstallEngine::LaunchInstalledApp(res.installedExePath);
        }
        if (SUCCEEDED(coHr)) {
            CoUninitialize();
        }
        return res.success ? 0 : 1;
    }

    SplashState state;
    g_state = &state;
    state.arabic = InstallEngine::IsArabicUi();

    if (lpCmdLine && wcsstr(lpCmdLine, L"--uninstall") != nullptr) {
        state.uninstallMode = true;
        state.height = 210;
        state.status = LText(state.arabic, L"جارٍ إزالة qBittorrent...", L"Removing qBittorrent...");
    } else {
        state.status = LText(state.arabic, L"جارٍ تثبيت qBittorrent...", L"Installing qBittorrent...");
    }

    D2D1CreateFactory(D2D1_FACTORY_TYPE_SINGLE_THREADED, state.d2d.GetAddressOf());
    DWriteCreateFactory(DWRITE_FACTORY_TYPE_SHARED, __uuidof(IDWriteFactory), reinterpret_cast<IUnknown**>(state.dwrite.GetAddressOf()));
    if (state.dwrite) {
        const wchar_t* locale = state.arabic ? L"ar-SA" : L"en-us";
        state.dwrite->CreateTextFormat(L"Segoe UI", nullptr, DWRITE_FONT_WEIGHT_SEMI_BOLD, DWRITE_FONT_STYLE_NORMAL, DWRITE_FONT_STRETCH_NORMAL, 20.0f, L"en-us", &state.titleFmt);
        state.dwrite->CreateTextFormat(L"Segoe UI", nullptr, DWRITE_FONT_WEIGHT_MEDIUM, DWRITE_FONT_STYLE_NORMAL, DWRITE_FONT_STRETCH_NORMAL, 12.5f, locale, &state.statusFmt);
        state.dwrite->CreateTextFormat(L"Segoe UI", nullptr, DWRITE_FONT_WEIGHT_MEDIUM, DWRITE_FONT_STYLE_NORMAL, DWRITE_FONT_STRETCH_NORMAL, 11.0f, L"en-us", &state.pctFmt);
        state.dwrite->CreateTextFormat(L"Segoe UI", nullptr, DWRITE_FONT_WEIGHT_NORMAL, DWRITE_FONT_STYLE_NORMAL, DWRITE_FONT_STRETCH_NORMAL, 10.5f, locale, &state.errFmt);

        if (state.titleFmt) {
            state.titleFmt->SetTextAlignment(DWRITE_TEXT_ALIGNMENT_CENTER);
            state.titleFmt->SetParagraphAlignment(DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
        }
        if (state.statusFmt) {
            state.statusFmt->SetReadingDirection(state.arabic ? DWRITE_READING_DIRECTION_RIGHT_TO_LEFT : DWRITE_READING_DIRECTION_LEFT_TO_RIGHT);
            state.statusFmt->SetTextAlignment(DWRITE_TEXT_ALIGNMENT_CENTER);
            state.statusFmt->SetParagraphAlignment(DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
        }
        if (state.pctFmt) {
            state.pctFmt->SetTextAlignment(DWRITE_TEXT_ALIGNMENT_CENTER);
            state.pctFmt->SetParagraphAlignment(DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
        }
        if (state.errFmt) {
            state.errFmt->SetReadingDirection(state.arabic ? DWRITE_READING_DIRECTION_RIGHT_TO_LEFT : DWRITE_READING_DIRECTION_LEFT_TO_RIGHT);
            state.errFmt->SetTextAlignment(DWRITE_TEXT_ALIGNMENT_CENTER);
            state.errFmt->SetParagraphAlignment(DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
        }
    }

    WNDCLASSEXW wc{};
    wc.cbSize = sizeof(wc);
    wc.lpfnWndProc = SplashWndProc;
    wc.hInstance = hInstance;
    wc.hIcon = LoadIconW(hInstance, MAKEINTRESOURCEW(IDI_INSTALLER));
    wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    wc.hbrBackground = CreateSolidBrush(RGB(0x14, 0x15, 0x19));
    wc.lpszClassName = kClassName;
    RegisterClassExW(&wc);

    const UINT sysDpi = GetDpiForSystem();
    state.dpiScale = (sysDpi > 0) ? (static_cast<float>(sysDpi) / 96.0f) : 1.0f;
    const int physW = static_cast<int>(static_cast<float>(state.width) * state.dpiScale);
    const int physH = static_cast<int>(static_cast<float>(state.height) * state.dpiScale);

    POINT cursor{};
    GetCursorPos(&cursor);
    HMONITOR hMon = MonitorFromPoint(cursor, MONITOR_DEFAULTTOPRIMARY);
    MONITORINFO mi{};
    mi.cbSize = sizeof(mi);
    GetMonitorInfoW(hMon, &mi);
    const int sx = mi.rcWork.left + ((mi.rcWork.right - mi.rcWork.left) - physW) / 2;
    const int sy = mi.rcWork.top + ((mi.rcWork.bottom - mi.rcWork.top) - physH) / 2;

    state.hwnd = CreateWindowExW(
        WS_EX_TOPMOST | WS_EX_APPWINDOW,
        kClassName,
        L"qBittorrent Setup",
        WS_POPUP,
        sx, sy, physW, physH,
        nullptr, nullptr, hInstance, nullptr);
    if (!state.hwnd) {
        if (SUCCEEDED(coHr)) {
            CoUninitialize();
        }
        return 1;
    }

    const DWORD darkMode = 1; // DWMWA_USE_IMMERSIVE_DARK_MODE
    DwmSetWindowAttribute(state.hwnd, 20, &darkMode, sizeof(darkMode));
    const DWORD cornerPref = 2; // DWMWCP_ROUND
    DwmSetWindowAttribute(state.hwnd, 33, &cornerPref, sizeof(cornerPref));

    SetTimer(state.hwnd, kTimerAnim, 16, nullptr);
    RenderSplash(state);
    ShowWindow(state.hwnd, SW_SHOW);
    UpdateWindow(state.hwnd);

    HWND hwnd = state.hwnd;
    const bool uninstall = state.uninstallMode;
    std::thread([hwnd, uninstall]() {
        auto progress = [hwnd](int pct, const std::wstring& status) {
            auto* payload = new ProgressPayload{pct, status};
            if (!PostMessageW(hwnd, kMsgProgress, 0, reinterpret_cast<LPARAM>(payload))) {
                delete payload;
            }
        };
        InstallResult res = uninstall
            ? InstallEngine::Uninstall(progress)
            : InstallEngine::Install(progress);
        auto* heapRes = new InstallResult(std::move(res));
        if (!PostMessageW(hwnd, kMsgDone, 0, reinterpret_cast<LPARAM>(heapRes))) {
            delete heapRes;
        }
    }).detach();

    MSG msg{};
    while (GetMessageW(&msg, nullptr, 0, 0) > 0) {
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }

    state.iconBmp.Reset();
    state.brush.Reset();
    state.rt.Reset();
    state.titleFmt.Reset();
    state.statusFmt.Reset();
    state.pctFmt.Reset();
    state.errFmt.Reset();
    state.dwrite.Reset();
    state.d2d.Reset();
    g_state = nullptr;

    if (SUCCEEDED(coHr)) {
        CoUninitialize();
    }
    return static_cast<int>(msg.wParam);
}
