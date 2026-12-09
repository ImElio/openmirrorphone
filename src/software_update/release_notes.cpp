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

#include "release_notes.h"

#include "network.h"
#include "windows_ui/theme.h"

#include <richedit.h>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <sstream>
#include <vector>

void load_release_notes_control() {
    static const HMODULE module = LoadLibraryExW(L"Msftedit.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);
    (void)module;
}

std::string bundled_release_notes() {
    std::wstring executable(32768, L'\0');
    const DWORD length = GetModuleFileNameW(nullptr, executable.data(), static_cast<DWORD>(executable.size()));
    if (length == 0 || length >= executable.size()) return {};
    executable.resize(length);
    auto path = std::filesystem::path(executable).parent_path() / L"StoreReleaseNotes.txt";
    std::ifstream input(path, std::ios::binary);
    std::string notes((std::istreambuf_iterator<char>(input)), {});
    if (notes.compare(0, 3, "\xEF\xBB\xBF") == 0) notes.erase(0, 3);
    return notes;
}

void theme_release_notes(HWND edit) {
    SendMessageW(edit, EM_SETBKGNDCOLOR, FALSE, theme_colors().field);
    CHARFORMAT2W color{};
    color.cbSize = sizeof color;
    color.dwMask = CFM_COLOR;
    color.crTextColor = theme_colors().text;
    SendMessageW(edit, EM_SETCHARFORMAT, SCF_ALL, reinterpret_cast<LPARAM>(&color));
}

void set_release_notes(HWND edit, const std::string &notes) {
    struct Paragraph {
        LONG start;
        bool heading;
        bool bullet;
    };
    std::vector<Paragraph> paragraphs;
    std::wistringstream input(to_wide(notes));
    std::wstring display, line;
    while (std::getline(input, line)) {
        if (!line.empty() && line.back() == L'\r') line.pop_back();
        const auto first = line.find_first_not_of(L" \t");
        if (first == std::wstring::npos) continue;
        line.erase(0, first);
        const bool bullet = line.compare(0, 2, L"\u2022 ") == 0;
        const bool heading = line.compare(0, 8, L"Version ") == 0 || line == L"Added" || line == L"Changed" ||
                             line == L"Fixed" || line == L"Removed" || line == L"Security" || line == L"Deprecated";
        if (!display.empty()) display += L'\r';
        paragraphs.push_back({static_cast<LONG>(display.size()), heading, bullet});
        display += bullet ? line.substr(2) : line;
    }

    const bool visible = (GetWindowLongPtrW(edit, GWL_STYLE) & WS_VISIBLE) != 0;
    if (visible) SendMessageW(edit, WM_SETREDRAW, FALSE, 0);
    SetWindowTextW(edit, display.c_str());
    theme_release_notes(edit);
    for (size_t i = 0; i < paragraphs.size(); ++i) {
        const auto &p = paragraphs[i];
        const LONG end = i + 1 < paragraphs.size() ? paragraphs[i + 1].start - 1
                                                    : static_cast<LONG>(display.size());
        SendMessageW(edit, EM_SETSEL, p.start, end);

        PARAFORMAT2 layout{};
        layout.cbSize = sizeof layout;
        layout.dwMask = PFM_STARTINDENT | PFM_RIGHTINDENT | PFM_OFFSET | PFM_SPACEBEFORE | PFM_SPACEAFTER |
                        PFM_NUMBERING | PFM_NUMBERINGTAB;
        layout.dxStartIndent = 160;
        layout.dxRightIndent = 160;
        layout.dySpaceBefore = p.heading && i != 0 ? 160 : 0;
        layout.dySpaceAfter = 80;
        if (p.bullet) {
            layout.wNumbering = PFN_BULLET;
            layout.dxOffset = 220;
            layout.wNumberingTab = 220;
        }
        SendMessageW(edit, EM_SETPARAFORMAT, 0, reinterpret_cast<LPARAM>(&layout));

        CHARFORMAT2W font{};
        font.cbSize = sizeof font;
        font.dwMask = CFM_BOLD | CFM_SIZE;
        font.dwEffects = p.heading ? CFE_BOLD : 0;
        font.yHeight = p.heading ? 220 : 200;
        SendMessageW(edit, EM_SETCHARFORMAT, SCF_SELECTION, reinterpret_cast<LPARAM>(&font));
    }
    SendMessageW(edit, EM_SETSEL, 0, 0);
    SendMessageW(edit, EM_SCROLLCARET, 0, 0);
    if (visible) SendMessageW(edit, WM_SETREDRAW, TRUE, 0);
    InvalidateRect(edit, nullptr, TRUE);
}
