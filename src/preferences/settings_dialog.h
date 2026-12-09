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

#include <functional>
#include "keybinds.h"
#include <string>
#include <vector>

class SessionLog;

// What the Settings dialog needs from the rest of the app.
struct SettingsHost {
    std::function<std::string()> current_name;
    // Saves and re-advertises the receiver under a new name; false on failure.
    std::function<bool(const std::string &)> apply_name;
    // True while the running session is being recorded (its file can't be renamed).
    std::function<bool()> recording;
    std::function<bool()> always_on_top;
    std::function<bool(bool)> set_always_on_top;
    std::function<void()> toggle_fullscreen;
    std::function<void()> toggle_recording;
    std::function<void()> open_recordings_folder;
    std::function<std::vector<std::string>()> audio_output_devices;
    std::function<std::string()> audio_output_device;
    std::function<bool(const std::string &)> set_audio_output_device;
    std::function<bool()> android_support_enabled;
    std::function<bool(bool)> set_android_support_enabled;
    std::function<std::string(const std::string &)> android_pairing_code;
    std::function<std::string()> take_screenshot;
    KeybindSet keybinds = default_keybinds();
    std::function<bool(const KeybindSet &)> set_keybinds;
    std::function<void()> exit_app;      // quit after an update installed from Settings
    std::function<void()> theme_changed; // re-theme the app's other windows
    SessionLog *sessions = nullptr;
};

// Modal, native Windows window containing all app settings and actions.
void show_settings_dialog(void *parent_hwnd, SettingsHost &host);

// Opens a folder or file with its default app (Explorer, the video player).
void shell_open(const std::string &utf8_path);
