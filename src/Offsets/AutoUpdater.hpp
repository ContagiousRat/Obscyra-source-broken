#pragma once

#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <winhttp.h>
#pragma comment(lib, "winhttp.lib")

#include <string>
#include <fstream>
#include <filesystem>
#include <vector>
#include <cstdio>

#include "../../ext/json/json.hpp"
#include "OffsetLoader.hpp"

namespace AutoUpdater {
    inline std::string g_status = "not checked";

    inline std::string ExePath(const char* filename) {
        return OffsetLoader::ExeDir() + filename;
    }

    inline bool HttpGet(const wchar_t* path, std::string& body) {
        body.clear();
        HINTERNET session = WinHttpOpen(
            L"Obscyra-Offsets/1.0",
            WINHTTP_ACCESS_TYPE_DEFAULT_PROXY,
            WINHTTP_NO_PROXY_NAME,
            WINHTTP_NO_PROXY_BYPASS,
            0);
        if (!session) return false;
        WinHttpSetTimeouts(session, 4000, 4000, 5000, 5000);

        HINTERNET connection = WinHttpConnect(session, L"getvexor.fyi", INTERNET_DEFAULT_HTTPS_PORT, 0);
        if (!connection) {
            WinHttpCloseHandle(session);
            return false;
        }

        HINTERNET request = WinHttpOpenRequest(
            connection, L"GET", path, nullptr, WINHTTP_NO_REFERER,
            WINHTTP_DEFAULT_ACCEPT_TYPES, WINHTTP_FLAG_SECURE);
        bool success = false;
        if (request) {
            if (WinHttpSendRequest(request, WINHTTP_NO_ADDITIONAL_HEADERS, 0,
                WINHTTP_NO_REQUEST_DATA, 0, 0, 0) &&
                WinHttpReceiveResponse(request, nullptr)) {
                DWORD status = 0, statusSize = sizeof(status);
                if (WinHttpQueryHeaders(request,
                    WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER,
                    WINHTTP_HEADER_NAME_BY_INDEX, &status, &statusSize,
                    WINHTTP_NO_HEADER_INDEX) && status == 200) {
                    success = true;
                    for (;;) {
                        DWORD available = 0;
                        if (!WinHttpQueryDataAvailable(request, &available)) {
                            success = false;
                            break;
                        }
                        if (available == 0) break;
                        std::vector<char> chunk(available);
                        DWORD read = 0;
                        if (!WinHttpReadData(request, chunk.data(), available, &read)) {
                            success = false;
                            break;
                        }
                        body.append(chunk.data(), read);
                    }
                }
            }
            WinHttpCloseHandle(request);
        }
        WinHttpCloseHandle(connection);
        WinHttpCloseHandle(session);
        return success && !body.empty();
    }

    inline std::string Trim(std::string value) {
        const auto first = value.find_first_not_of(" \t\r\n");
        if (first == std::string::npos) return {};
        const auto last = value.find_last_not_of(" \t\r\n");
        return value.substr(first, last - first + 1);
    }

    inline bool WriteFileAtomically(const std::string& path, const std::string& contents) {
        const std::string temporary = path + ".tmp";
        {
            std::ofstream file(temporary, std::ios::binary | std::ios::trunc);
            if (!file.is_open()) return false;
            file.write(contents.data(), static_cast<std::streamsize>(contents.size()));
            file.flush();
            if (!file.good()) {
                file.close();
                DeleteFileA(temporary.c_str());
                return false;
            }
        }
        if (!MoveFileExA(temporary.c_str(), path.c_str(),
            MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) {
            DeleteFileA(temporary.c_str());
            return false;
        }
        return true;
    }

    inline bool IsCachedPackValid(const std::string& path, const std::string& expectedVersion) {
        std::ifstream file(path, std::ios::binary);
        if (!file.is_open()) return false;
        try {
            const nlohmann::json document = nlohmann::json::parse(file);
            return document.is_object() &&
                document.contains("Roblox Version") &&
                document["Roblox Version"].is_string() &&
                document["Roblox Version"].get<std::string>() == expectedVersion &&
                document.contains("Offsets") &&
                document["Offsets"].is_object();
        }
        catch (...) {
            return false;
        }
    }

    // One startup check: version first, then fetch JSON only if the cache is stale.
    inline bool Init() {
        const std::string offsetsPath = ExePath("offsets.json");
        const std::string versionPath = ExePath("offsets.version");

        std::string liveVersion;
        if (!HttpGet(L"/roblox/version", liveVersion)) {
            g_status = "version check failed; using cached offsets";
            std::printf("AutoUpdater: %s\n", g_status.c_str());
            return false;
        }
        liveVersion = Trim(liveVersion);
        if (liveVersion.empty() || liveVersion.rfind("version-", 0) != 0) {
            g_status = "invalid version response; using cached offsets";
            std::printf("AutoUpdater: %s\n", g_status.c_str());
            return false;
        }

        std::string cachedVersion;
        {
            std::ifstream file(versionPath, std::ios::binary);
            if (file.is_open()) std::getline(file, cachedVersion);
        }
        cachedVersion = Trim(cachedVersion);

        if (cachedVersion == liveVersion && IsCachedPackValid(offsetsPath, liveVersion)) {
            g_status = "offsets current: " + liveVersion;
            std::printf("AutoUpdater: %s\n", g_status.c_str());
            return true;
        }

        g_status = "downloading offsets for " + liveVersion;
        std::printf("AutoUpdater: %s...\n", g_status.c_str());

        std::string jsonBody;
        if (!HttpGet(L"/offsets.json", jsonBody)) {
            g_status = "offset download failed; keeping last good cache";
            std::printf("AutoUpdater: %s\n", g_status.c_str());
            return false;
        }

        try {
            const auto document = nlohmann::json::parse(jsonBody);
            if (!document.is_object() ||
                !document.contains("Roblox Version") ||
                !document["Roblox Version"].is_string() ||
                document["Roblox Version"].get<std::string>() != liveVersion ||
                !document.contains("Offsets") ||
                !document["Offsets"].is_object()) {
                g_status = "download validation failed; keeping last good cache";
                std::printf("AutoUpdater: %s\n", g_status.c_str());
                return false;
            }
        }
        catch (...) {
            g_status = "downloaded JSON invalid; keeping last good cache";
            std::printf("AutoUpdater: %s\n", g_status.c_str());
            return false;
        }

        if (!WriteFileAtomically(offsetsPath, jsonBody)) {
            g_status = "could not save offsets; keeping last good cache";
            std::printf("AutoUpdater: %s\n", g_status.c_str());
            return false;
        }

        if (!WriteFileAtomically(versionPath, liveVersion + "\n")) {
            // The offsets file is valid; a failed version marker only causes a safe re-fetch next launch.
            g_status = "offsets saved; version marker could not be saved";
            std::printf("AutoUpdater: %s\n", g_status.c_str());
            return true;
        }

        g_status = "updated offsets: " + liveVersion;
        std::printf("AutoUpdater: %s\n", g_status.c_str());
        return true;
    }

    inline const std::string& Status() {
        return g_status;
    }
}
