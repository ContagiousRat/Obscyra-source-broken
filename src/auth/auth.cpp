// lang: C++, file: auth.cpp, target: Windows 11, MSVC
// Local credential gate — two hardcoded accounts, no network.
// username: Frosenwolf  key: frosenwolf
// username: RealP2w     key: RealP2w

#include "auth.hpp"

#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <commctrl.h>
#include <string>

#pragma comment(lib, "comctl32.lib")

// ─── accounts ─────────────────────────────────────────────────────────────────
struct Account { const char* user; const char* key; };
static constexpr Account kAccounts[] = {
    { "Frosenwolf", "frosenwolf" },
    { "RealP2w",    "RealP2w"    },
};

// ─── dialog state ─────────────────────────────────────────────────────────────
struct DlgState {
    std::string user;
    std::string key;
    bool        accepted = false;
};

// ─── control IDs ──────────────────────────────────────────────────────────────
enum : int {
    IDC_USER = 101,
    IDC_KEY = 102,
    IDC_LOGIN = 103,
    IDC_LABEL_USER = 104,
    IDC_LABEL_KEY = 105,
    IDC_LABEL_ERR = 106,
};

static LRESULT CALLBACK AuthWndProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp)
{
    DlgState* st = reinterpret_cast<DlgState*>(GetWindowLongPtrA(hwnd, GWLP_USERDATA));

    switch (msg)
    {
    case WM_CREATE:
    {
        CREATESTRUCTA* cs = reinterpret_cast<CREATESTRUCTA*>(lp);
        SetWindowLongPtrA(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(cs->lpCreateParams));

        // ── fonts ──────────────────────────────────────────────────────────────
        HFONT hf = (HFONT)GetStockObject(DEFAULT_GUI_FONT);

        // ── title bar label ────────────────────────────────────────────────────
        HWND hLogo = CreateWindowExA(0, "STATIC", "noir.wtf",
            WS_CHILD | WS_VISIBLE | SS_CENTER,
            0, 18, 340, 28, hwnd, nullptr, nullptr, nullptr);
        SendMessageA(hLogo, WM_SETFONT, (WPARAM)hf, TRUE);

        HWND hSub = CreateWindowExA(0, "STATIC", "Enter your credentials to continue.",
            WS_CHILD | WS_VISIBLE | SS_CENTER,
            0, 48, 340, 18, hwnd, nullptr, nullptr, nullptr);
        SendMessageA(hSub, WM_SETFONT, (WPARAM)hf, TRUE);

        // ── username ───────────────────────────────────────────────────────────
        HWND hLU = CreateWindowExA(0, "STATIC", "Username",
            WS_CHILD | WS_VISIBLE | SS_LEFT,
            30, 82, 280, 16, hwnd, (HMENU)IDC_LABEL_USER, nullptr, nullptr);
        SendMessageA(hLU, WM_SETFONT, (WPARAM)hf, TRUE);

        HWND hUser = CreateWindowExA(WS_EX_CLIENTEDGE, "EDIT", "",
            WS_CHILD | WS_VISIBLE | ES_AUTOHSCROLL,
            30, 100, 280, 26, hwnd, (HMENU)IDC_USER, nullptr, nullptr);
        SendMessageA(hUser, WM_SETFONT, (WPARAM)hf, TRUE);

        // ── key ────────────────────────────────────────────────────────────────
        HWND hLK = CreateWindowExA(0, "STATIC", "License key",
            WS_CHILD | WS_VISIBLE | SS_LEFT,
            30, 138, 280, 16, hwnd, (HMENU)IDC_LABEL_KEY, nullptr, nullptr);
        SendMessageA(hLK, WM_SETFONT, (WPARAM)hf, TRUE);

        HWND hKey = CreateWindowExA(WS_EX_CLIENTEDGE, "EDIT", "",
            WS_CHILD | WS_VISIBLE | ES_AUTOHSCROLL | ES_PASSWORD,
            30, 156, 280, 26, hwnd, (HMENU)IDC_KEY, nullptr, nullptr);
        SendMessageA(hKey, WM_SETFONT, (WPARAM)hf, TRUE);

        // ── error label (hidden) ───────────────────────────────────────────────
        HWND hErr = CreateWindowExA(0, "STATIC", "",
            WS_CHILD | SS_CENTER,
            30, 190, 280, 18, hwnd, (HMENU)IDC_LABEL_ERR, nullptr, nullptr);
        SendMessageA(hErr, WM_SETFONT, (WPARAM)hf, TRUE);

        // ── login button ───────────────────────────────────────────────────────
        HWND hBtn = CreateWindowExA(0, "BUTTON", "Login",
            WS_CHILD | WS_VISIBLE | BS_DEFPUSHBUTTON,
            30, 216, 280, 32, hwnd, (HMENU)IDC_LOGIN, nullptr, nullptr);
        SendMessageA(hBtn, WM_SETFONT, (WPARAM)hf, TRUE);

        SetFocus(hUser);
        return 0;
    }

    case WM_COMMAND:
    {
        if (!st) return 0;

        bool do_login = (LOWORD(wp) == IDC_LOGIN) ||
            (LOWORD(wp) == IDC_USER && HIWORD(wp) == EN_UPDATE) ||
            (LOWORD(wp) == IDC_KEY && HIWORD(wp) == EN_UPDATE);

        // only fire on button click or Enter inside an edit
        if (LOWORD(wp) == IDC_LOGIN ||
            (LOWORD(wp) == IDC_USER && HIWORD(wp) == 256) ||
            (LOWORD(wp) == IDC_KEY && HIWORD(wp) == 256))
        {
            // actually just always handle button click
        }
        if (LOWORD(wp) != IDC_LOGIN) return 0;

        char ubuf[256] = {}, kbuf[256] = {};
        GetWindowTextA(GetDlgItem(hwnd, IDC_USER), ubuf, sizeof(ubuf));
        GetWindowTextA(GetDlgItem(hwnd, IDC_KEY), kbuf, sizeof(kbuf));

        bool ok = false;
        for (const auto& acc : kAccounts)
        {
            if (strcmp(ubuf, acc.user) == 0 && strcmp(kbuf, acc.key) == 0)
            {
                ok = true; break;
            }
        }

        if (ok)
        {
            st->user = ubuf;
            st->key = kbuf;
            st->accepted = true;
            DestroyWindow(hwnd);
        }
        else
        {
            HWND hErr = GetDlgItem(hwnd, IDC_LABEL_ERR);
            SetWindowTextA(hErr, "Account not found. Please create an account at noir.wtf");
            ShowWindow(hErr, SW_SHOW);
        }
        return 0;
    }

    case WM_KEYDOWN:
        if (wp == VK_RETURN)
            SendMessageA(hwnd, WM_COMMAND, IDC_LOGIN, 0);
        if (wp == VK_ESCAPE)
            DestroyWindow(hwnd);
        return 0;

    case WM_CLOSE:
        DestroyWindow(hwnd);
        return 0;

    case WM_DESTROY:
        PostQuitMessage(0);
        return 0;

    case WM_CTLCOLORSTATIC:
    {
        HDC hdc = (HDC)wp;
        // error label gets red text
        if ((HWND)lp == GetDlgItem(hwnd, IDC_LABEL_ERR))
        {
            SetTextColor(hdc, RGB(220, 60, 60));
            SetBkMode(hdc, TRANSPARENT);
            return (LRESULT)GetStockObject(NULL_BRUSH);
        }
        return (LRESULT)GetStockObject(WHITE_BRUSH);
    }

    case WM_CTLCOLOREDIT:
        return (LRESULT)GetStockObject(WHITE_BRUSH);
    }

    return DefWindowProcA(hwnd, msg, wp, lp);
}

// ─────────────────────────────────────────────────────────────────────────────
namespace auth {

    bool check()
    {
        return true;  // login bypassed — no auth window

        DlgState state;

        // ── register window class ──────────────────────────────────────────────
        WNDCLASSEXA wc = {};
        wc.cbSize = sizeof(wc);
        wc.style = CS_HREDRAW | CS_VREDRAW;
        wc.lpfnWndProc = AuthWndProc;
        wc.hInstance = GetModuleHandleA(nullptr);
        wc.hbrBackground = (HBRUSH)(COLOR_WINDOW + 1);
        wc.lpszClassName = "NoirAuthWnd";
        wc.hIcon = LoadIconA(nullptr, IDI_APPLICATION);
        wc.hCursor = LoadCursorA(nullptr, IDC_ARROW);
        RegisterClassExA(&wc);

        // ── center on screen ───────────────────────────────────────────────────
        const int W = 340, H = 268;
        int sx = GetSystemMetrics(SM_CXSCREEN);
        int sy = GetSystemMetrics(SM_CYSCREEN);

        HWND hwnd = CreateWindowExA(
            WS_EX_TOPMOST | WS_EX_DLGMODALFRAME,
            "NoirAuthWnd",
            "noir.wtf — Login",
            WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU,
            (sx - W) / 2, (sy - H) / 2, W, H,
            nullptr, nullptr, GetModuleHandleA(nullptr), &state);

        if (!hwnd)
        {
            MessageBoxA(nullptr, "Failed to create auth window.", "noir.wtf", MB_ICONERROR);
            return false;
        }

        ShowWindow(hwnd, SW_SHOW);
        UpdateWindow(hwnd);

        // ── message loop ───────────────────────────────────────────────────────
        MSG msg;
        while (GetMessageA(&msg, nullptr, 0, 0))
        {
            if (IsDialogMessageA(hwnd, &msg)) continue;
            TranslateMessage(&msg);
            DispatchMessageA(&msg);
        }

        UnregisterClassA("NoirAuthWnd", GetModuleHandleA(nullptr));
        return state.accepted;
    }

} // namespace auth