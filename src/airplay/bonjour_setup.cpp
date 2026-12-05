/*
 * OpenMirrorPhone, a screen mirroring receiver for Windows and its Android companion
 * Copyright (c) 2026 ImElio and contributors
 *
 * This program is free software: you can redistribute it and/or modify
 * it under the terms of the GNU General Public License, version 3,
 * as published by the Free Software Foundation.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE. See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program. If not, see <https://www.gnu.org/licenses/>.
 */

#include "bonjour_setup.h"

#include "software_update/updater.h"

#include <windows.h>
#include <shellapi.h>
#include <openssl/sha.h>

#include <filesystem>
#include <fstream>
#include <iterator>

namespace {

constexpr char kInstallerUrl[] =
    "https://download.info.apple.com/Mac_OS_X/061-8098.20100603.gthyu/BonjourPSSetup.exe";
constexpr uint64_t kInstallerSize = 5436744;
constexpr char kInstallerHash[] = "7f1ec347cd429cfb25a34b2147e02231334f28290e0c28be213415b0f99da1a0";

bool matches_official_installer(const std::filesystem::path &path) {
    std::error_code error;
    if (std::filesystem::file_size(path, error) != kInstallerSize || error) return false;
    std::ifstream input(path, std::ios::binary);
    const std::string bytes((std::istreambuf_iterator<char>(input)), {});
    unsigned char hash[SHA256_DIGEST_LENGTH];
    if (!SHA256(reinterpret_cast<const unsigned char *>(bytes.data()), bytes.size(), hash)) return false;
    std::string hex;
    for (unsigned char byte : hash) {
        constexpr char digits[] = "0123456789abcdef";
        hex += digits[byte >> 4];
        hex += digits[byte & 15];
    }
    return hex == kInstallerHash;
}

} // namespace

std::string install_bonjour() {
    wchar_t temp[MAX_PATH], reserved[MAX_PATH];
    const DWORD length = GetTempPathW(MAX_PATH, temp);
    if (length == 0 || length >= MAX_PATH || !GetTempFileNameW(temp, L"omp", 0, reserved))
        return "Could not create a temporary file.";

    const std::wstring installer = std::wstring(reserved) + L".exe";
    if (!MoveFileW(reserved, installer.c_str())) {
        DeleteFileW(reserved);
        return "Could not prepare the installer.";
    }
    std::string error;
    std::atomic<bool> cancel{false};
    if (!download_file(kInstallerUrl, installer, [&](uint64_t received, uint64_t) {
            if (received > kInstallerSize) cancel = true;
        }, cancel, &error)) {
        error = "Could not download the Bonjour installer.";
    } else if (!matches_official_installer(installer)) {
        error = "Could not verify the Bonjour installer.";
    } else {
        const HRESULT com = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED | COINIT_DISABLE_OLE1DDE);
        SHELLEXECUTEINFOW launch{};
        launch.cbSize = sizeof(launch);
        launch.fMask = SEE_MASK_NOCLOSEPROCESS | SEE_MASK_NOASYNC;
        launch.lpVerb = L"runas";
        launch.lpFile = installer.c_str();
        launch.nShow = SW_SHOWNORMAL;
        const bool launched = ShellExecuteExW(&launch) && launch.hProcess;
        if (SUCCEEDED(com)) CoUninitialize();
        if (!launched) {
            error = "The Bonjour installer could not be opened or was cancelled.";
        } else {
            const DWORD wait = WaitForSingleObject(launch.hProcess, INFINITE);
            DWORD result = 0;
            if (wait != WAIT_OBJECT_0 || !GetExitCodeProcess(launch.hProcess, &result) ||
                (result != 0 && result != 3010))
                error = "The Bonjour installer did not complete successfully.";
            CloseHandle(launch.hProcess);
        }
    }
    DeleteFileW(installer.c_str());
    return error;
}
