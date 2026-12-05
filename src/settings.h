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

// Settings in %APPDATA%\OpenMirrorPhone\settings.ini: "key=value" lines, UTF-8.
std::string load_setting(const std::string &key);
void save_setting(const std::string &key, const std::string &value);

// Receiver name chosen by the user ("name" key). Empty if never set.
std::string load_receiver_name();
void save_receiver_name(const std::string &name);

// Trims spaces and cuts the name to what Bonjour accepts: the RAOP service is
// advertised as "<12 hex digits>@<name>" and a DNS-SD label is at most 63 bytes.
std::string clean_receiver_name(const std::string &name);
