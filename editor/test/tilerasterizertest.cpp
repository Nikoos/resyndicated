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
#include <limits>
#include <vector>

#include "smallmission.h"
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

namespace {

//! Draws a tile one pixel at a time, without anything kept from the previous one
std::vector<uint32_t> drawSlowly(std::vector<uint32_t> pixels, int width, uint8_t tileId, int x, int y, float scale, int alpha) {
    const auto &image = TileRasterizer::instance().getTile(tileId).bgra;
    const int height = static_cast<int>(pixels.size()) / width;
    for (int row = 0; row < static_cast<int>(48 * scale); ++row) {
        for (int col = 0; col < static_cast<int>(64 * scale); ++col) {
            if (x + col < 0 || x + col >= width || y + row < 0 || y + row >= height) continue;
            const uint32_t source = image[std::min(47, static_cast<int>(row * (1.0f / scale))) * 64 +
                                          std::min(63, static_cast<int>(col * (1.0f / scale)))];
            if ((source & 0xFF000000) == 0) continue;
            uint32_t &pixel = pixels[(y + row) * width + x + col];
            uint32_t result = 0xFF000000;
            for (int shift : { 0, 8, 16 }) {
                result |= (((source >> shift & 0xFF) * alpha + (pixel >> shift & 0xFF) * (255 - alpha)) >> 8) << shift;
            }
            pixel = alpha == 255 ? source : result;
        }
    }
    return pixels;
}

} // namespace

TEST_CASE("Tiles are drawn at any scale and place", "[editor][tiles]") {
    SmallMission mission;
    TileRasterizer &rasterizer = TileRasterizer::instance();
    constexpr int kWidth = 100;
    constexpr int kHeight = 80;
    constexpr uint8_t kNoTile = 200;
    constexpr uint8_t kDetailedTile = 201;
    const std::vector<uint32_t> background(kWidth * kHeight, 0xFF336699);

    // The tiles of the small mission are plain, grey and symmetrical: this one shows a wrong row, column or color
    rs_win_editor::WinTile &detailed = rasterizer.getTile(kDetailedTile);
    detailed.notAlpha = true;
    for (int i = 0; i < 64 * 48; ++i) {
        detailed.pixels[i] = static_cast<uint8_t>(i % 7 == 0 ? 255 : (i * 5 + i / 64 * 3) % 16);
    }
    mission.changePalette(11);
    REQUIRE(rasterizer.setPalette(1));

    auto check = [&](float scale) {
        // Inside, over each side, and outside of the picture
        for (const Point2D place : { Point2D{ 10, 10 }, Point2D{ -20, -15 }, Point2D{ 70, 60 }, Point2D{ -400, 0 },
                                     Point2D{ 0, -400 }, Point2D{ kWidth, 0 }, Point2D{ 0, kHeight }, Point2D{ 0, 0 } }) {
            for (const uint8_t tileId : { kGroundTile, kRoofTile, kNoTile, kDetailedTile }) {
                INFO("Tile " << int(tileId) << " at " << place.x << "," << place.y << ", scale " << scale);
                std::vector<uint32_t> pixels = background;
                rasterizer.drawTileScaled(pixels.data(), kWidth, kHeight, tileId, place.x, place.y, scale);
                CHECK((pixels == drawSlowly(background, kWidth, tileId, place.x, place.y, scale, 255)));
                for (const uint8_t alpha : { 150, 190 }) {
                    pixels = background;
                    rasterizer.drawTileScaledAlpha(pixels.data(), kWidth, kHeight, tileId, place.x, place.y, scale, alpha);
                    CHECK((pixels == drawSlowly(background, kWidth, tileId, place.x, place.y, scale, alpha)));
                }
            }
        }
    };

    // Back to a scale that was already used, as when the user zooms in and out
    for (const float scale : { 0.25f, 1.0f, 1.25f, 3.0f, 1.25f, 0.75f }) check(scale);

    // Far away, where the size of the tile can not be added to the position
    constexpr int kMin = std::numeric_limits<int>::min();
    constexpr int kMax = std::numeric_limits<int>::max();
    for (const Point2D place : { Point2D{ kMin, 0 }, Point2D{ 0, kMin }, Point2D{ kMax, 0 }, Point2D{ 0, kMax } }) {
        for (const float scale : { 1.0f, 1.25f }) {
            std::vector<uint32_t> pixels = background;
            rasterizer.drawTileScaled(pixels.data(), kWidth, kHeight, kGroundTile, place.x, place.y, scale);
            rasterizer.drawTileScaledAlpha(pixels.data(), kWidth, kHeight, kGroundTile, place.x, place.y, scale, 150);
            CHECK((pixels == background));
        }
    }

    // Another palette at the same scale
    const uint32_t oldColor = rasterizer.getTile(kGroundTile).bgra[24 * 64 + 32];
    mission.changePalette(23);
    REQUIRE(rasterizer.setPalette(1));
    REQUIRE(rasterizer.getTile(kGroundTile).bgra[24 * 64 + 32] != oldColor);
    check(0.75f);
}
