/*
 *  ReSyndicated - a modernized game engine and full map/mission editor for the
 *  classic Bullfrog game, Syndicate. ReSyndicated is forked off the open source
 *  project, FreeSynd.
 *
 *   Copyright (C) 2026  mork009 <mork009resynd@gmail.com>
 *
 *   This program is free software: you can redistribute it and/or
 *  modify it under the terms of the GNU General Public License as 
 *  published by the Free Software Foundation, either version 3 of the
 *  License, or (at your option) any later version.
 *
 *   This program is distributed in the hope that it will be useful,
 *  but WITHOUT ANY WARRANTY; without even the implied warranty of 
 *  MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.
 *  See the GNU General Public License for more details.
 *
 *   You should have received a copy of the GNU General Public License
 *  along with this program. If not, see <https://www.gnu.org/licenses/>. 
 * 
 */

#ifndef EDITOR_BITMAP_H_
#define EDITOR_BITMAP_H_

#include <cstddef>
#include <cstdint>
#include <vector>

namespace rs_win_editor {

//! A 32-bit image that does not depend on a window system. Pixels are 0xAARRGGBB, from top to bottom.
struct Bitmap {
    int width = 0;
    int height = 0;
    std::vector<uint32_t> pixels;

    Bitmap() = default;
    Bitmap(int w, int h, uint32_t color)
        : width(w), height(h), pixels(static_cast<size_t>(w) * static_cast<size_t>(h), color) {}

    bool empty() const { return pixels.empty(); }
};

} // namespace rs_win_editor

#endif // EDITOR_BITMAP_H_
