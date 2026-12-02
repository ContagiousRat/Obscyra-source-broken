// Obscyra account authentication.
// Uses the Obscyra Accounts website; no local credentials or desktop signup.

#include "auth.hpp"

#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <winhttp.h>

#include <algorithm>
#include <cctype>
#include <string>
#include <vector>

#pragma comment(lib, "winhttp.lib")

namespace
{
    constexpr wchar_t kHost[] = L"obscyra-accounts.onrender.com";
    constexpr wchar_t kPath[] = L"/api/login";

    struct HttpHandle
    {
        HINTERNET value = nullptr;
        explicit HttpHandle(HINTERNET h = nullptr) : value(h) {}
        ~HttpHandle() { if (value) WinHttpCloseHandle(value); }
        HttpHandle(const HttpHandle&) = delete;
        HttpHandle& operator=(const HttpHandle&) = delete;
    };

    std::wstring Utf8ToWide(const std::string& value)
    {
        if (value.empty()) return {};
        const int size = MultiByteToWideChar(CP_UTF8, 0, value.data(),
            static_cast<int>(value.size()), nullptr, 0);
        if (size <= 0) return {};
        std::wstring result(static_cast<size_t>(size), L'\0');
        MultiByteToWideChar(CP_UTF8, 0, value.data(),
            static_cast<int>(value.size()), result.data(), size);
        return result;
    }

    std::string WideToUtf8(const std::wstring& value)
    {
        if (value.empty()) return {};
        const int size = WideCharToMultiByte(CP_UTF8, 0, value.data(),
            static_cast<int>(value.size()), nullptr, 0, nullptr, nullptr);
        if (size <= 0) return {};
        std::string result(static_cast<size_t>(size), '\0');
        WideCharToMultiByte(CP_UTF8, 0, value.data(),
            static_cast<int>(value.size()), result.data(), size, nullptr, nullptr);
        return result;
    }

    std::string JsonEscape(const std::string& value)
    {
        std::string out;
        out.reserve(value.size() + 8);
        for (unsigned char ch : value)
        {
            switch (ch)
            {
            case '"': out += "\\\""; break;
            case '\\': out += "\\\\"; break;
            case '\b': out += "\\b"; break;
            case '\f': out += "\\f"; break;
            case '\n': out += "\\n"; break;
            case '\r': out += "\\r"; break;
            case '\t': out += "\\t"; break;
            default:
                if (ch < 0x20)
                {
                    static const char hex[] = "0123456789abcdef";
                    out += "\\u00";
                    out += hex[(ch >> 4) & 0xF];
                    out += hex[ch & 0xF];
                }
                else out += static_cast<char>(ch);
            }
        }
        return out;
    }

    bool ServerLogin(const std::wstring& username, const std::wstring& password,
        std::string* errorMessage = nullptr)
    {
        if (errorMessage) errorMessage->clear();
        const auto fail = [&](const char* message) {
            if (errorMessage) *errorMessage = message;
            return false;
        };

        const std::string user = WideToUtf8(username);
        const std::string pass = WideToUtf8(password);
        if (user.empty()) return fail("Username cannot be empty.");
        if (pass.empty()) return fail("Password cannot be empty.");

        const std::string body =
            std::string("{\"username\":\"") + JsonEscape(user) +
            "\",\"password\":\"" + JsonEscape(pass) + "\"}";

        HttpHandle session(WinHttpOpen(L"Obscyra Desktop",
            WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY,
            WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0));
        if (!session.value) return fail("Could not start a secure connection.");

        HttpHandle connection(WinHttpConnect(session.value, kHost,
            INTERNET_DEFAULT_HTTPS_PORT, 0));
        if (!connection.value) return fail("Could not connect to the Obscyra server.");

        HttpHandle request(WinHttpOpenRequest(connection.value, L"POST", kPath,
            nullptr, WINHTTP_NO_REFERER, WINHTTP_DEFAULT_ACCEPT_TYPES,
            WINHTTP_FLAG_SECURE));
        if (!request.value) return fail("Could not create the login request.");

        const wchar_t headers[] = L"Content-Type: application/json\r\nAccept: application/json\r\n";
        if (!WinHttpSendRequest(request.value, headers,
            static_cast<DWORD>(-1L),
            const_cast<char*>(body.data()), static_cast<DWORD>(body.size()),
            static_cast<DWORD>(body.size()), 0))
            return fail("Could not send the login request. Check your internet connection.");

        if (!WinHttpReceiveResponse(request.value, nullptr))
            return fail("The Obscyra server did not respond.");

        DWORD status = 0;
        DWORD statusSize = sizeof(status);
        if (!WinHttpQueryHeaders(request.value,
            WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER,
            WINHTTP_HEADER_NAME_BY_INDEX, &status, &statusSize,
            WINHTTP_NO_HEADER_INDEX))
            return fail("Could not read the server response.");

        std::string response;
        for (;;)
        {
            DWORD available = 0;
            if (!WinHttpQueryDataAvailable(request.value, &available))
                return fail("Could not read the server response.");
            if (available == 0) break;

            const size_t oldSize = response.size();
            response.resize(oldSize + available);
            DWORD received = 0;
            if (!WinHttpReadData(request.value, response.data() + oldSize,
                available, &received))
                return fail("Could not read the server response.");
            response.resize(oldSize + received);
            if (received == 0) break;
        }

        if (status == 200) {
            const size_t key = response.find("\"ok\"");
            if (key != std::string::npos) {
                const size_t colon = response.find(':', key + 4);
                if (colon != std::string::npos) {
                    size_t value = colon + 1;
                    while (value < response.size() &&
                        std::isspace(static_cast<unsigned char>(response[value])))
                        ++value;
                    if (response.compare(value, 4, "true") == 0)
                        return true;
                }
            }
            return fail("The server returned an unexpected login response.");
        }

        if (response.find("\"ACCOUNT_NOT_FOUND\"") != std::string::npos)
            return fail("Account does not exist.");
        if (response.find("\"INVALID_PASSWORD\"") != std::string::npos)
            return fail("Incorrect password.");
        if (status == 429)
            return fail("Too many login attempts. Please wait and try again.");
        return fail("Login service unavailable. Please try again later.");
    }

    constexpr int IDC_USERNAME = 201;
    constexpr int IDC_PASSWORD = 202;
    constexpr int IDC_LOGIN = 203;
    constexpr int IDC_STATUS = 204;

    struct LoginState
    {
        bool accepted = false;
        bool closed = false;
        HFONT font = nullptr;
        HBRUSH background = nullptr;
        HBRUSH editBackground = nullptr;
    };

    LRESULT CALLBACK LoginWndProc(HWND hwnd, UINT message, WPARAM wParam, LPARAM lParam)
    {
        auto* state = reinterpret_cast<LoginState*>(
            GetWindowLongPtrW(hwnd, GWLP_USERDATA));

        if (message == WM_NCCREATE)
        {
            auto* create = reinterpret_cast<CREATESTRUCTW*>(lParam);
            state = static_cast<LoginState*>(create->lpCreateParams);
            SetWindowLongPtrW(hwnd, GWLP_USERDATA,
                reinterpret_cast<LONG_PTR>(state));
        }

        switch (message)
        {
        case WM_CREATE:
        {
            state->font = CreateFontW(-17, 0, 0, 0, FW_NORMAL, FALSE, FALSE,
                FALSE, DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
                CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_DONTCARE, L"Segoe UI");
            state->background = CreateSolidBrush(RGB(7, 13, 27));
            state->editBackground = CreateSolidBrush(RGB(15, 25, 43));

            auto add = [&](DWORD exStyle, const wchar_t* cls, const wchar_t* text,
                DWORD style, int x, int y, int width, int height, int id)
            {
                HWND control = CreateWindowExW(exStyle, cls, text,
                    WS_CHILD | WS_VISIBLE | style, x, y, width, height,
                    hwnd, reinterpret_cast<HMENU>(static_cast<INT_PTR>(id)),
                    GetModuleHandleW(nullptr), nullptr);
                if (control && state->font)
                    SendMessageW(control, WM_SETFONT,
                        reinterpret_cast<WPARAM>(state->font), TRUE);
                return control;
            };

            add(0, L"STATIC", L"OBSCYRA", SS_CENTER,
                28, 25, 344, 34, 0);
            add(0, L"STATIC", L"Sign in with your Obscyra account",
                SS_CENTER, 28, 61, 344, 22, 0);

            add(0, L"STATIC", L"Username", SS_LEFT,
                42, 105, 316, 20, 0);
            add(WS_EX_CLIENTEDGE, L"EDIT", L"",
                ES_AUTOHSCROLL | WS_TABSTOP, 42, 128, 316, 30, IDC_USERNAME);

            add(0, L"STATIC", L"Password", SS_LEFT,
                42, 174, 316, 20, 0);
            add(WS_EX_CLIENTEDGE, L"EDIT", L"",
                ES_AUTOHSCROLL | ES_PASSWORD | WS_TABSTOP,
                42, 197, 316, 30, IDC_PASSWORD);

            add(0, L"STATIC", L"", SS_CENTER,
                32, 237, 336, 24, IDC_STATUS);
            add(0, L"BUTTON", L"Sign in",
                BS_DEFPUSHBUTTON | WS_TABSTOP, 42, 270, 316, 36, IDC_LOGIN);

            SetFocus(GetDlgItem(hwnd, IDC_USERNAME));
            return 0;
        }

        case WM_COMMAND:
            if (LOWORD(wParam) == IDC_LOGIN && HIWORD(wParam) == BN_CLICKED)
            {
                wchar_t username[256]{};
                wchar_t password[256]{};
                GetWindowTextW(GetDlgItem(hwnd, IDC_USERNAME), username, 256);
                GetWindowTextW(GetDlgItem(hwnd, IDC_PASSWORD), password, 256);

                HWND button = GetDlgItem(hwnd, IDC_LOGIN);
                HWND status = GetDlgItem(hwnd, IDC_STATUS);
                EnableWindow(button, FALSE);
                SetWindowTextW(status, L"Connecting securely...");
                UpdateWindow(hwnd);

                std::string loginError;
                if (ServerLogin(username, password, &loginError))
                {
                    state->accepted = true;
                    state->closed = true;
                    DestroyWindow(hwnd);
                }
                else
                {
                    SetWindowTextW(status, Utf8ToWide(loginError).c_str());
                    EnableWindow(button, TRUE);
                    SetFocus(GetDlgItem(hwnd, IDC_PASSWORD));
                }
                return 0;
            }
            break;

        case WM_KEYDOWN:
            if (wParam == VK_ESCAPE)
            {
                state->closed = true;
                DestroyWindow(hwnd);
                return 0;
            }
            break;

        case WM_CTLCOLORSTATIC:
        {
            HDC dc = reinterpret_cast<HDC>(wParam);
            SetBkMode(dc, TRANSPARENT);
            HWND control = reinterpret_cast<HWND>(lParam);
            if (control == GetDlgItem(hwnd, IDC_STATUS))
                SetTextColor(dc, RGB(105, 165, 245));
            else
                SetTextColor(dc, RGB(220, 229, 242));
            return reinterpret_cast<LRESULT>(state->background);
        }

        case WM_CTLCOLOREDIT:
        {
            HDC dc = reinterpret_cast<HDC>(wParam);
            SetTextColor(dc, RGB(240, 244, 250));
            SetBkColor(dc, RGB(15, 25, 43));
            return reinterpret_cast<LRESULT>(state->editBackground);
        }

        case WM_ERASEBKGND:
        {
            RECT rect{};
            GetClientRect(hwnd, &rect);
            FillRect(reinterpret_cast<HDC>(wParam), &rect, state->background);
            return 1;
        }

        case WM_CLOSE:
            state->closed = true;
            DestroyWindow(hwnd);
            return 0;

        case WM_DESTROY:
            if (state->font) { DeleteObject(state->font); state->font = nullptr; }
            if (state->background) { DeleteObject(state->background); state->background = nullptr; }
            if (state->editBackground) { DeleteObject(state->editBackground); state->editBackground = nullptr; }
            return 0;
        }
        return DefWindowProcW(hwnd, message, wParam, lParam);
    }
}

namespace auth
{
    bool login(const std::string& username, const std::string& password,
        std::string& errorMessage)
    {
        return ServerLogin(Utf8ToWide(username), Utf8ToWide(password), &errorMessage);
    }

    bool check()
    {
        LoginState state{};

        WNDCLASSEXW wc{};
        wc.cbSize = sizeof(wc);
        wc.lpfnWndProc = LoginWndProc;
        wc.hInstance = GetModuleHandleW(nullptr);
        wc.hIcon = LoadIconW(wc.hInstance, MAKEINTRESOURCEW(101));
        wc.hIconSm = wc.hIcon;
        wc.hCursor = LoadCursorW(nullptr, MAKEINTRESOURCEW(32512));
        wc.hbrBackground = nullptr;
        wc.lpszClassName = L"ObscyraAuthWindow";

        if (!RegisterClassExW(&wc) &&
            GetLastError() != ERROR_CLASS_ALREADY_EXISTS)
            return false;

        constexpr int width = 420;
        constexpr int height = 360;
        const int x = (GetSystemMetrics(SM_CXSCREEN) - width) / 2;
        const int y = (GetSystemMetrics(SM_CYSCREEN) - height) / 2;

        HWND hwnd = CreateWindowExW(WS_EX_TOPMOST | WS_EX_DLGMODALFRAME,
            wc.lpszClassName, L"Obscyra — Sign in",
            WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU,
            x, y, width, height, nullptr, nullptr, wc.hInstance, &state);

        if (!hwnd)
        {
            UnregisterClassW(wc.lpszClassName, wc.hInstance);
            MessageBoxW(nullptr, L"Unable to open the Obscyra sign-in window.",
                L"Obscyra", MB_ICONERROR | MB_OK);
            return false;
        }

        ShowWindow(hwnd, SW_SHOW);
        UpdateWindow(hwnd);

        MSG msg{};
        while (IsWindow(hwnd))
        {
            const BOOL result = GetMessageW(&msg, nullptr, 0, 0);
            if (result <= 0) break;
            if (IsDialogMessageW(hwnd, &msg)) continue;
            TranslateMessage(&msg);
            DispatchMessageW(&msg);
        }

        if (IsWindow(hwnd)) DestroyWindow(hwnd);
        UnregisterClassW(wc.lpszClassName, wc.hInstance);
        return state.accepted;
    }
}
