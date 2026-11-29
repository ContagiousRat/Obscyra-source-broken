// lang: C++17, file: AutoUpdater.hpp, target: Windows 11, MSVC
// Auto-fetches latest offsets from offsets.imtheo.lol when Roblox version changes.
// Call AutoUpdater::Init() once at startup — runs a background thread.
// Thread checks version, downloads JSON if stale, applies via OffsetLoader.

#pragma once

#define NOMINMAX
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <winhttp.h>
#pragma comment(lib, "winhttp.lib")

#include <string>
#include <thread>
#include <atomic>
#include <fstream>
#include <sstream>
#include <vector>
#include <cstdint>
#include <filesystem>
#include <Windows.h>
#include <Psapi.h>      // <-- tutaj
#pragma comment(lib, "Psapi.lib")


#include "OffsetLoader.hpp"
#include "../../ext/json/json.hpp"

namespace AutoUpdater {

    inline std::atomic<bool>        g_running{ false };
    inline std::atomic<bool>        g_update_pending{ false };
    inline std::string              g_last_fetched_version;
    inline std::string              g_status;   // read from UI thread for status display

    // ── WinHTTP GET helper (HTTPS) ─────────────────────────────────────────────
    inline std::vector<uint8_t> HttpGet(const std::wstring& host, const std::wstring& path)
    {
        std::vector<uint8_t> result;

        HINTERNET hSession = WinHttpOpen(
            L"noir.wtf/1.0",
            WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY,
            WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0);
        if (!hSession) return result;

        HINTERNET hConn = WinHttpConnect(hSession, host.c_str(), INTERNET_DEFAULT_HTTPS_PORT, 0);
        if (!hConn) { WinHttpCloseHandle(hSession); return result; }

        HINTERNET hReq = WinHttpOpenRequest(
            hConn, L"GET", path.c_str(),
            nullptr, WINHTTP_NO_REFERER,
            WINHTTP_DEFAULT_ACCEPT_TYPES, WINHTTP_FLAG_SECURE);

        if (hReq) {
            if (WinHttpSendRequest(hReq, WINHTTP_NO_ADDITIONAL_HEADERS, 0,
                WINHTTP_NO_REQUEST_DATA, 0, 0, 0) &&
                WinHttpReceiveResponse(hReq, nullptr))
            {
                DWORD status = 0, ssz = sizeof(status);
                WinHttpQueryHeaders(hReq,
                    WINHTTP_QUERY_FLAG_NUMBER | WINHTTP_QUERY_STATUS_CODE,
                    WINHTTP_HEADER_NAME_BY_INDEX, &status, &ssz, WINHTTP_NO_HEADER_INDEX);

                if (status == 200) {
                    DWORD avail = 0;
                    do {
                        avail = 0;
                        if (!WinHttpQueryDataAvailable(hReq, &avail) || !avail) break;
                        std::vector<uint8_t> chunk(avail);
                        DWORD rd = 0;
                        if (!WinHttpReadData(hReq, chunk.data(), avail, &rd)) break;
                        result.insert(result.end(), chunk.begin(), chunk.begin() + rd);
                    } while (avail > 0);
                }
            }
            WinHttpCloseHandle(hReq);
        }
        WinHttpCloseHandle(hConn);
        WinHttpCloseHandle(hSession);
        return result;
    }

    // ── Fetch latest offset JSON from imtheo.lol ───────────────────────────────
    // Returns empty string on failure.
    inline std::string FetchLatestOffsets()
    {
        auto data = HttpGet(L"offsets.imtheo.lol", L"/api/offsets");
        if (data.empty()) return {};
        return std::string(reinterpret_cast<const char*>(data.data()), data.size());
    }

    // ── Extract version string from a raw JSON string ──────────────────────────
    inline std::string ExtractVersion(const std::string& json_str)
    {
        try {
            auto j = nlohmann::json::parse(json_str);
            if (j.contains("ClientVersion") && j["ClientVersion"].is_string())
                return j["ClientVersion"].get<std::string>();
            if (j.contains("Roblox Version") && j["Roblox Version"].is_string())
                return j["Roblox Version"].get<std::string>();
            // imtheo wraps under a version key sometimes
            for (auto& [k, v] : j.items()) {
                if (k.find("version-") != std::string::npos) return k;
                if (v.is_object() && v.contains("ClientVersion"))
                    return v["ClientVersion"].get<std::string>();
            }
        }
        catch (...) {}
        return {};
    }

    // ── Write JSON to offsets.json next to exe, then reload ───────────────────
    inline bool ApplyOffsets(const std::string& json_str)
    {
        std::string path = OffsetLoader::ExeDir() + "offsets.json";
        {
            std::ofstream f(path, std::ios::trunc);
            if (!f) return false;
            f << json_str;
        }
        int r = OffsetLoader::LoadOffsets(path);
        return r == 1;
    }

    // ── Background thread body ─────────────────────────────────────────────────
    inline void WorkerThread()
    {
        // Wait a few seconds for the game to be found first
        Sleep(5000);

        while (g_running.load()) {

            // Get current Roblox version from running process
            std::string roblox_ver;
            {
                DWORD pids[1024]; DWORD needed = 0;
                if (EnumProcesses(pids, sizeof(pids), &needed)) {
                    DWORD count = needed / sizeof(DWORD);
                    for (DWORD i = 0; i < count && roblox_ver.empty(); ++i) {
                        HANDLE h = OpenProcess(
                            PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pids[i]);
                        if (!h) continue;
                        wchar_t buf[MAX_PATH] = {};
                        DWORD sz = MAX_PATH;
                        if (QueryFullProcessImageNameW(h, 0, buf, &sz)) {
                            std::wstring ws(buf);
                            // look for RobloxPlayerBeta.exe in a version-XXXX folder
                            auto pos = ws.find(L"version-");
                            if (pos != std::wstring::npos &&
                                ws.find(L"RobloxPlayer") != std::wstring::npos)
                            {
                                auto end = ws.find(L'\\', pos);
                                if (end == std::wstring::npos) end = ws.size();
                                std::wstring wv = ws.substr(pos, end - pos);
                                roblox_ver = std::string(wv.begin(), wv.end());
                            }
                        }
                        CloseHandle(h);
                    }
                }
            }

            if (roblox_ver.empty()) {
                // Roblox not running yet — check again in 10s
                for (int i = 0; i < 100 && g_running.load(); ++i) Sleep(100);
                continue;
            }

            // Compare against what's baked in
            bool stale = (roblox_ver != Offsets::ClientVersion) &&
                         (roblox_ver != g_last_fetched_version);

            if (stale) {
                g_status = "fetching offsets for " + roblox_ver + "...";
                std::string json_str = FetchLatestOffsets();

                if (json_str.empty()) {
                    g_status = "fetch failed — using baked offsets";
                } else {
                    std::string fetched_ver = ExtractVersion(json_str);
                    if (!fetched_ver.empty() && fetched_ver == roblox_ver) {
                        if (ApplyOffsets(json_str)) {
                            g_last_fetched_version = roblox_ver;
                            g_status = "offsets updated: " + roblox_ver;
                        } else {
                            g_status = "apply failed — using baked offsets";
                        }
                    } else {
                        // imtheo doesn't have this version yet
                        g_status = "no offsets for " + roblox_ver + " yet";
                    }
                }
            } else {
                g_status = "offsets ok: " + Offsets::ClientVersion;
            }

            // Re-check every 60 seconds
            for (int i = 0; i < 600 && g_running.load(); ++i) Sleep(100);
        }
    }

    // ── Public API ─────────────────────────────────────────────────────────────

    // Call once at startup (after OffsetLoader::LoadOffsets).
    inline void Init()
    {
        if (g_running.exchange(true)) return;  // already running
        std::thread(WorkerThread).detach();
    }

    inline void Shutdown()
    {
        g_running.store(false);
    }

    // Current status string — show in Settings tab or on startup.
    inline const std::string& Status()
    {
        return g_status;
    }

} // namespace AutoUpdater
