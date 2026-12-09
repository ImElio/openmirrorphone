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

#pragma once

#include <windows.h>
#include <future>
#include <string>

struct AndroidDownload {
    std::string version;
    std::string url;
    std::string error;
};

std::future<AndroidDownload> find_android_download_async();
void show_android_download_dialog(HWND parent);
void show_android_update_dialog(HWND parent, AndroidDownload release);
void draw_android_qr(const DRAWITEMSTRUCT &item, const std::string &text);
