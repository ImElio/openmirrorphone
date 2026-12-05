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

enum class UpdateChoice { Later, Skip, Installed };

// "Update available": the notes of every version newer than this one, and
// Install and restart / Later / Skip this version. Install downloads `zip_url`
// with a progress bar and calls install_update(); on Installed the caller must quit.
UpdateChoice show_update_dialog(void *parent_hwnd, const std::string &new_version, const std::string &notes,
                                const std::string &zip_url);

// "What's New": release notes under a one-line heading (after an update, what
// changed since the version used before; from the Help menu, the full history).
void show_whats_new_dialog(void *parent_hwnd, const std::string &heading, const std::string &notes);
