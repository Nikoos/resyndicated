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

#ifndef EDITOR_TEST_SMALL_MISSION_H_
#define EDITOR_TEST_SMALL_MISSION_H_

#include <catch2/catch_test_macros.hpp>

#include <cstdint>
#include <cstdlib>
#include <vector>

#include "testcase.h"
#include "testfiles.h"
#include "tile_rasterizer.h"
#include "rs-kernel/model/map.h"
#include "rs-kernel/model/mission.h"
#include "rs-kernel/model/ped.h"

inline constexpr int kMapSize = 16;
inline constexpr int kMapHeight = 4;
inline constexpr uint8_t kGroundTile = 5;
inline constexpr uint8_t kWallTile = 10;
inline constexpr uint8_t kRoofTile = 11;

//! Writes tiles that look like a cube of one color, and a palette
inline void writeTileFiles(const TempFolder &folder) {
    constexpr int kNumTiles = 256;
    constexpr int kNumParts = 6;
    constexpr size_t kIndexSize = kNumTiles * kNumParts * 4;
    constexpr size_t kPartSize = 320;

    std::vector<uint8_t> tiles(kIndexSize, 0);
    std::vector<uint8_t> types(kNumTiles, 0);
    auto addTile = [&](uint8_t id, uint8_t type, uint8_t color) {
        types[id] = type;
        for (int part = 0; part < kNumParts; ++part) {
            const size_t offset = tiles.size();
            for (int i = 0; i < 4; ++i) {
                tiles[(id * kNumParts + part) * 4 + i] = static_cast<uint8_t>(offset >> (8 * i));
            }
            tiles.resize(offset + kPartSize, 0);
            for (int row = 0; row < 16; ++row) {
                for (int col = 0; col < 32; ++col) {
                    const int x = (part / 3) * 32 + col;
                    const int y = (part % 3) * 16 + row;
                    const int distance = std::abs(2 * x - 63);
                    const bool isOpaque = distance < 4 * y + 4 && distance < 4 * (47 - y) + 4;
                    // Four bytes for the transparency, then four for each bit of the color
                    uint8_t *pBytes = &tiles[offset + row * 20 + col / 8];
                    const auto mask = static_cast<uint8_t>(0x80 >> (col % 8));
                    if (!isOpaque) {
                        pBytes[0] |= mask;
                        continue;
                    }
                    for (int bit = 0; bit < 4; ++bit) {
                        if (color & (1 << bit)) pBytes[4 + bit * 4] |= mask;
                    }
                }
            }
        }
    };
    addTile(kGroundTile, 0x05, 1);
    addTile(kWallTile, 0x0A, 2);
    addTile(kRoofTile, 0x0D, 3);

    std::vector<uint8_t> palette(kNumTiles * 3);
    for (int i = 0; i < kNumTiles; ++i) {
        palette[i * 3] = palette[i * 3 + 1] = palette[i * 3 + 2] = static_cast<uint8_t>(i % 64);
    }
    folder.write("hblk01.dat", tiles);
    folder.write("col01.dat", types);
    folder.write("hpal01.dat", palette);
    folder.write("hpal04.dat", palette);
}

//! The tiles of the small mission are opaque, so that its roofs hide what is under them
class SmallTileManager : public MemoryTileManager {
public:
    SmallTileManager() {
        for (const uint8_t id : { kGroundTile, kWallTile, kRoofTile }) {
            const rs_eng::Tile::EType type = tiles_[id]->type();
            delete tiles_[id];
            tiles_[id] = new rs_eng::Tile(id, true, type, { 0, 0 });
        }
    }
};

//! A small mission made of generated tiles: ground everywhere, and some buildings
class SmallMission {
public:
    SmallMission() : folder_("resynd_map_scene_test"), map_(&tileManager_, 1) {
        writeTileFiles(folder_);
        rs_utl::File::setOriginalDataFolder(folder_.path().string());
        REQUIRE(rs_win_editor::TileRasterizer::instance().load());

        map_.setTiles(kMapSize, kMapSize, kMapHeight, nullptr);
        for (int x = 0; x < kMapSize; ++x) {
            for (int y = 0; y < kMapSize; ++y) {
                map_.patchMap(x, y, 0, kGroundTile);
                if ((x * 7 + y * 3) % 5 == 0) {
                    map_.patchMap(x, y, 1, kWallTile);
                    map_.patchMap(x, y, 2, kRoofTile);
                }
            }
        }
        REQUIRE(mission_.init(&map_));
    }

    rs_knl::PedInstance *addPed(rs_knl::PedInstance::PedType type, int x, int y, bool isOur = false) {
        auto *pPed = new rs_knl::PedInstance(static_cast<uint16_t>(mission_.numPeds()), &map_, type, isOur, 128);
        pPed->setPosition(rs_knl::TilePoint(x, y, 1));
        mission_.addPed(pPed);
        return pPed;
    }

    //! Writes a palette with other colors, which depend on a number. TileRasterizer::setPalette() reads it.
    void changePalette(int seed) const {
        std::vector<uint8_t> palette(256 * 3);
        for (size_t i = 0; i < palette.size(); ++i) palette[i] = static_cast<uint8_t>((i + 1) * seed % 64);
        folder_.write("hpal01.dat", palette);
    }

    rs_knl::Mission *get() { return &mission_; }
    rs_knl::Map &map() { return map_; }

private:
    DataFolderGuard guard_;
    TempFolder folder_;
    SmallTileManager tileManager_;
    rs_knl::Map map_;
    rs_knl::Mission mission_;
};

#endif // EDITOR_TEST_SMALL_MISSION_H_
