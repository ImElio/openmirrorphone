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

#include <SDL_scancode.h>

#include <array>
#include <cstddef>
#include <cstdint>
#include <string>

enum class KeybindAction : size_t { Fullscreen, ExitFullscreen, Recording, Screenshot, Settings, Count };

enum KeybindModifier : uint8_t { KeybindCtrl = 1, KeybindShift = 2, KeybindAlt = 4 };

struct Keybind {
    SDL_Scancode key = SDL_SCANCODE_UNKNOWN;
    uint8_t modifiers = 0;
};

using KeybindSet = std::array<Keybind, static_cast<size_t>(KeybindAction::Count)>;

KeybindSet default_keybinds();
KeybindSet load_keybinds();
void save_keybinds(const KeybindSet &keybinds);
bool same_keybind(const Keybind &a, const Keybind &b);
bool keybind_matches(const Keybind &binding, SDL_Scancode key, uint16_t sdl_modifiers);
std::string keybind_label(const Keybind &binding);
Keybind keybind_from_virtual_key(unsigned int virtual_key, uint8_t modifiers);
const char *keybind_action_name(KeybindAction action);
