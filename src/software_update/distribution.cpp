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

#include "distribution.h"

#include <windows.h>
#include <appmodel.h>

Distribution distribution_channel() {
#if OMP_STORE_DISTRIBUTION
    return Distribution::MicrosoftStore;
#else
    return Distribution::GitHub;
#endif
}

bool has_package_identity() {
    static const bool packaged = [] {
        UINT32 length = 0;
        // A packaged process returns ERROR_INSUFFICIENT_BUFFER for a null buffer.
        // Fail closed on any other unexpected result too.
        return GetCurrentPackageFullName(&length, nullptr) != APPMODEL_ERROR_NO_PACKAGE;
    }();
    return packaged;
}

bool github_updates_allowed() {
    return distribution_channel() == Distribution::GitHub && !has_package_identity();
}
