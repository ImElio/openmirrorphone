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

#include <string>

// MAC address of the first active, non-loopback adapter, as "AA:BB:CC:DD:EE:FF".
// AirPlay uses it as the receiver's device ID, so it must stay stable across runs.
std::string find_mac_address();

// IPv4 address on the first active LAN adapter with a gateway.
std::string find_ipv4_address();

// Windows computer name, used as the default AirPlay receiver name.
std::string computer_name();

// %APPDATA%\OpenMirrorPhone, created if missing.
std::string app_data_dir();


// UTF-8 <-> UTF-16 for the wide Windows APIs (file names may have accents).
std::wstring to_wide(const std::string &utf8);
std::string to_utf8(const std::wstring &wide);

// The user's Videos folder (normally %USERPROFILE%\Videos) + \OpenMirrorPhone,
// created if missing. UTF-8, since it goes to FFmpeg.
std::string recordings_dir();
