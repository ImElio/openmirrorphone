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

#include "android_download_dialog.h"

#include "network.h"
#include "software_update/updater.h"
#include "windows_ui/theme.h"
#include "win32_resources/resource.h"
#include "qrcodegen.hpp"

#include <shellapi.h>
#include <algorithm>
#include <chrono>
#include <future>
#include <thread>

namespace {

struct DownloadDialog {
    std::future<AndroidDownload> pending;
    AndroidDownload release;
};

void show_download(HWND dialog, const AndroidDownload &release) {
    std::wstring info = L"Android " + to_wide(release.version) +
                        L"\r\nScan with your phone's camera to download the APK.";
    SetDlgItemTextW(dialog, IDC_ANDROID_DOWNLOAD_INFO, info.c_str());
    ShowWindow(GetDlgItem(dialog, IDC_ANDROID_DOWNLOAD_QR), SW_SHOW);
    EnableWindow(GetDlgItem(dialog, IDC_ANDROID_DOWNLOAD_APK), TRUE);
}

INT_PTR CALLBACK dialog_proc(HWND dialog, UINT msg, WPARAM wp, LPARAM lp) {
    auto *state = reinterpret_cast<DownloadDialog *>(GetWindowLongPtrW(dialog, DWLP_USER));
    INT_PTR brush = 0;
    if (theme_ctlcolor(msg, wp, lp, &brush)) return brush;
    switch (msg) {
    case WM_INITDIALOG: {
        state = reinterpret_cast<DownloadDialog *>(lp);
        SetWindowLongPtrW(dialog, DWLP_USER, lp);
        apply_theme(dialog);
        if (!state->release.url.empty()) {
            SetWindowTextW(dialog, L"New Android companion release");
            show_download(dialog, state->release);
            return TRUE;
        }
        EnableWindow(GetDlgItem(dialog, IDC_ANDROID_DOWNLOAD_APK), FALSE);
        ShowWindow(GetDlgItem(dialog, IDC_ANDROID_DOWNLOAD_QR), SW_HIDE);
        SetTimer(dialog, 1, 100, nullptr);
        return TRUE;
    }
    case WM_TIMER:
        if (wp != 1 || !state->pending.valid() ||
            state->pending.wait_for(std::chrono::seconds(0)) != std::future_status::ready) break;
        KillTimer(dialog, 1);
        state->release = state->pending.get();
        if (state->release.url.empty()) {
            std::string error = "Could not find the latest Android APK: " + state->release.error + ".";
            SetDlgItemTextW(dialog, IDC_ANDROID_DOWNLOAD_INFO, to_wide(error).c_str());
        } else {
            show_download(dialog, state->release);
        }
        return TRUE;
    case WM_DRAWITEM:
        if (wp == IDC_ANDROID_DOWNLOAD_QR && state) {
            draw_android_qr(*reinterpret_cast<DRAWITEMSTRUCT *>(lp), state->release.url);
            return TRUE;
        }
        break;
    case WM_COMMAND:
        if (LOWORD(wp) == IDCANCEL) {
            EndDialog(dialog, 0);
            return TRUE;
        }
        if (LOWORD(wp) == IDC_ANDROID_DOWNLOAD_APK && !state->release.url.empty()) {
            auto result = ShellExecuteW(dialog, L"open", to_wide(state->release.url).c_str(), nullptr, nullptr,
                                        SW_SHOWNORMAL);
            if (reinterpret_cast<INT_PTR>(result) <= 32)
                MessageBoxW(dialog, L"Could not open the APK download in your browser.", L"Get the Android app",
                            MB_ICONWARNING);
            return TRUE;
        }
        break;
    }
    return FALSE;
}

} // namespace

std::future<AndroidDownload> find_android_download_async() {
    std::packaged_task<AndroidDownload()> lookup([] {
        AndroidDownload release;
        if (!fetch_latest_android_apk(&release.version, &release.url, &release.error)) release.url.clear();
        return release;
    });
    auto result = lookup.get_future();
    std::thread(std::move(lookup)).detach();
    return result;
}

void show_android_download_dialog(HWND parent) {
    DownloadDialog state{find_android_download_async(), {}};
    DialogBoxParamW(GetModuleHandleW(nullptr), MAKEINTRESOURCEW(IDD_ANDROID_DOWNLOAD), parent, dialog_proc,
                    reinterpret_cast<LPARAM>(&state));
}

void show_android_update_dialog(HWND parent, AndroidDownload release) {
    DownloadDialog state{{}, std::move(release)};
    DialogBoxParamW(GetModuleHandleW(nullptr), MAKEINTRESOURCEW(IDD_ANDROID_DOWNLOAD), parent, dialog_proc,
                    reinterpret_cast<LPARAM>(&state));
}

void draw_android_qr(const DRAWITEMSTRUCT &item, const std::string &text) {
    FillRect(item.hDC, &item.rcItem, theme_page_brush());
    if (text.empty()) return;

    try {
        const auto qr = qrcodegen::QrCode::encodeText(text.c_str(), qrcodegen::QrCode::Ecc::MEDIUM);
        const int width = item.rcItem.right - item.rcItem.left;
        const int height = item.rcItem.bottom - item.rcItem.top;
        const int modules = qr.getSize();
        const int scale = std::min(width, height) / (modules + 8); // Four-module quiet zone.
        if (scale < 1) return;
        const int x0 = item.rcItem.left + (width - scale * modules) / 2;
        const int y0 = item.rcItem.top + (height - scale * modules) / 2;
        RECT card{x0 - 4 * scale, y0 - 4 * scale, x0 + (modules + 4) * scale, y0 + (modules + 4) * scale};
        FillRect(item.hDC, &card, reinterpret_cast<HBRUSH>(GetStockObject(WHITE_BRUSH)));
        auto black = reinterpret_cast<HBRUSH>(GetStockObject(BLACK_BRUSH));
        for (int y = 0; y < modules; ++y) {
            for (int x = 0; x < modules; ++x) {
                if (!qr.getModule(x, y)) continue;
                RECT module{x0 + x * scale, y0 + y * scale, x0 + (x + 1) * scale, y0 + (y + 1) * scale};
                FillRect(item.hDC, &module, black);
            }
        }
    } catch (const std::exception &) {
        // Keep the QR area blank if the data cannot be encoded.
    }
}
