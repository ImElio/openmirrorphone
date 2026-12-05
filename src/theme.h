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

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

// Light or dark theme for the app's windows and dialogs ("theme" in settings.ini).
bool dark_theme();
void set_dark_theme(bool dark);

struct ThemeColors {
    COLORREF page;             // dialog background
    COLORREF sidebar;          // Settings sidebar
    COLORREF field;            // edit boxes, lists
    COLORREF text;
    COLORREF secondary_text;
    COLORREF divider;
    COLORREF selection_fill;   // selected page in the Settings sidebar
    COLORREF selection_border;
};
const ThemeColors &theme_colors();

// Brushes for the current theme, owned by the theme module.
HBRUSH theme_page_brush();
HBRUSH theme_sidebar_brush();
HBRUSH theme_field_brush();

// Applies the theme to a window: its title bar and every child control. Call it
// in WM_INITDIALOG, and again on every open window when the theme changes.
void apply_theme(HWND window);

// Handles WM_CTLCOLOR* for a dialog that uses the page colour everywhere.
// Returns true and sets *result when it handled the message.
bool theme_ctlcolor(UINT msg, WPARAM wp, LPARAM lp, INT_PTR *result);
