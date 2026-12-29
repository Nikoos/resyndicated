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

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <vector>

#include "tile_rasterizer.h"
#include "rs-utils/io/file.h"

using rs_win_editor::TileRasterizer;

namespace {

constexpr size_t kIndexTableSize = 256 * 24;
constexpr size_t kSubTileSize = 320;

//! Uses a temporary folder as the original data folder
class TempDataFolder {
public:
    TempDataFolder() : previous_(rs_utl::File::getOriginalDataFolder()),
                       path_(std::filesystem::temp_directory_path() / "resynd_tile_rasterizer_test") {
        std::filesystem::remove_all(path_);
        std::filesystem::create_directories(path_);
        rs_utl::File::setOriginalDataFolder(path_.string());
    }
    ~TempDataFolder() {
        rs_utl::File::setOriginalDataFolder(previous_.string());
        std::error_code ec;
        std::filesystem::remove_all(path_, ec);
    }

    void writeTiles(const std::vector<uint8_t> &content) const {
        std::ofstream file(path_ / "hblk01.dat", std::ios::binary);
        file.write(reinterpret_cast<const char *>(content.data()), static_cast<std::streamsize>(content.size()));
    }

private:
    std::filesystem::path previous_;
    std::filesystem::path path_;
};

void setFirstOffset(std::vector<uint8_t> &content, uint32_t offset) {
    for (int i = 0; i < 4; ++i) {
        content[i] = static_cast<uint8_t>(offset >> (8 * i));
    }
}

bool isTransparent(const rs_win_editor::WinTile &tile) {
    return std::all_of(tile.pixels.begin(), tile.pixels.end(), [](uint8_t pixel) { return pixel == 255; });
}

} // namespace

TEST_CASE("Tile files are read within their limits", "[editor][tiles]") {
    TempDataFolder folder;
    TileRasterizer &rasterizer = TileRasterizer::instance();

    SECTION("A file shorter than its index is refused") {
        folder.writeTiles(std::vector<uint8_t>(kIndexTableSize - 1, 0));
        CHECK_FALSE(rasterizer.load());
    }

    SECTION("The last complete part of the file is read") {
        std::vector<uint8_t> content(kIndexTableSize + kSubTileSize, 0);
        setFirstOffset(content, kIndexTableSize);
        folder.writeTiles(content);
        REQUIRE(rasterizer.load());
        CHECK_FALSE(isTransparent(rasterizer.getTile(0)));
    }

    SECTION("Parts outside of the file are left transparent") {
        for (uint32_t offset : { static_cast<uint32_t>(kIndexTableSize + 1), 0x7FFFFFFFu, 0xFFFFFFFFu }) {
            std::vector<uint8_t> content(kIndexTableSize + kSubTileSize, 0);
            setFirstOffset(content, offset);
            folder.writeTiles(content);
            REQUIRE(rasterizer.load());
            CHECK(isTransparent(rasterizer.getTile(0)));
        }
    }
}
