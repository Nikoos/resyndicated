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
#include <array>
#include <cstdint>
#include <cstdlib>
#include <vector>

#include "map_scene.h"
#include "testcase.h"
#include "testfiles.h"
#include "tile_rasterizer.h"
#include "rs-kernel/model/map.h"
#include "rs-kernel/model/mission.h"
#include "rs-kernel/model/ped.h"

using rs_knl::PedInstance;
using rs_knl::TilePoint;
using rs_win_editor::MapScene;
using rs_win_editor::TileRasterizer;

namespace {

constexpr int kMapSize = 16;
constexpr int kMapHeight = 4;
constexpr int kViewWidth = 320;
constexpr int kViewHeight = 240;
constexpr uint32_t kGuard = 0x12345678;

constexpr uint8_t kGroundTile = 5;
constexpr uint8_t kWallTile = 10;
constexpr uint8_t kRoofTile = 11;

//! Writes tiles that look like a cube of one color, and a palette
void writeTileFiles(const TempFolder &folder) {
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

//! A small mission made of generated tiles: ground everywhere, and some buildings
class SmallMission {
public:
    SmallMission() : folder_("resynd_map_scene_test"), map_(&tileManager_, 1) {
        writeTileFiles(folder_);
        rs_utl::File::setOriginalDataFolder(folder_.path().string());
        REQUIRE(TileRasterizer::instance().load());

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

    PedInstance *addPed(PedInstance::PedType type, int x, int y, bool isOur = false) {
        auto *pPed = new PedInstance(static_cast<uint16_t>(mission_.numPeds()), &map_, type, isOur, 128);
        pPed->setPosition(TilePoint(x, y, 1));
        mission_.addPed(pPed);
        return pPed;
    }

    rs_knl::Mission *get() { return &mission_; }
    rs_knl::Map &map() { return map_; }

private:
    DataFolderGuard guard_;
    TempFolder folder_;
    MemoryTileManager tileManager_;
    rs_knl::Map map_;
    rs_knl::Mission mission_;
};

//! Draws the scene and checks that nothing is written after the end of the view
std::vector<uint32_t> render(MapScene &scene) {
    const size_t size = static_cast<size_t>(scene.viewWidth()) * static_cast<size_t>(scene.viewHeight());
    std::vector<uint32_t> pixels(size + 256, kGuard);
    scene.render(pixels.data());
    scene.renderSelectedEntityBox(pixels.data());
    CHECK(std::all_of(pixels.begin() + static_cast<std::ptrdiff_t>(size), pixels.end(),
                      [](uint32_t pixel) { return pixel == kGuard; }));
    pixels.resize(size);
    return pixels;
}

uint32_t tileColor(uint8_t tileId) {
    // The center of a tile is always opaque
    return TileRasterizer::instance().getTile(tileId).bgra[24 * 64 + 32];
}

bool hasColor(const std::vector<uint32_t> &pixels, uint32_t color) {
    return std::find(pixels.begin(), pixels.end(), color) != pixels.end();
}

} // namespace

TEST_CASE("The map scene works without a mission", "[editor][scene]") {
    MapScene scene;

    SECTION("The view has a single opaque color") {
        for (const Point2D size : { Point2D{ 320, 240 }, Point2D{ 1, 1 }, Point2D{ 1, 300 } }) {
            scene.setViewSize(size.x, size.y);
            const std::vector<uint32_t> pixels = render(scene);
            CHECK((pixels[0] >> 24) == 0xFF);
            CHECK(std::count(pixels.begin(), pixels.end(), pixels[0]) == static_cast<std::ptrdiff_t>(pixels.size()));
        }
    }

    SECTION("An empty view draws nothing") {
        scene.setViewSize(0, 0);
        CHECK(render(scene).empty());
    }

    SECTION("There is nothing to pick") {
        scene.setViewSize(kViewWidth, kViewHeight);
        scene.centerOnSquadSpawn();
        CHECK_FALSE(scene.findTileAtScreen(10, 10));
        CHECK(scene.hitTestEntityAtScreen(10, 10) == nullptr);
    }
}

TEST_CASE("The camera of the map scene has limits", "[editor][scene]") {
    MapScene scene;
    scene.setViewSize(kViewWidth, kViewHeight);

    SECTION("It does not go above or to the left of the map") {
        scene.setCamera(-1, 50);
        CHECK(scene.camera().x == 0);
        CHECK(scene.camera().y == 50);
        scene.setCamera(70, -100000);
        CHECK(scene.camera().x == 70);
        CHECK(scene.camera().y == 0);
    }

    SECTION("The zoom stops at 25% and 300%, and the view then stays in place") {
        scene.setCamera(500, 400);
        for (int i = 0; i < 50; ++i) scene.zoomAt(true, 100, 100);
        CHECK(scene.zoom() == 3.0f);
        const Point2D closest = scene.camera();
        scene.zoomAt(true, 300, 200);
        CHECK(scene.camera().x == closest.x);
        CHECK(scene.camera().y == closest.y);

        for (int i = 0; i < 50; ++i) scene.zoomOut();
        CHECK(scene.zoom() == 0.25f);
        scene.setZoom(1000.0f);
        CHECK(scene.zoom() == 3.0f);
        scene.setZoom(-1.0f);
        CHECK(scene.zoom() == 0.25f);
    }
}

TEST_CASE("Zooming keeps the point under the cursor in place", "[editor][scene]") {
    SmallMission mission;
    MapScene scene;
    scene.setViewSize(kViewWidth, kViewHeight);
    scene.setMission(mission.get(), 1);

    for (const Point2D cursor : { Point2D{ 0, 0 }, Point2D{ 200, 150 }, Point2D{ 319, 239 } }) {
        scene.setZoom(1.0f);
        // Far enough from the origin of the map to never reach it
        scene.setCamera(1500, 1500);
        auto checkZoom = [&](bool closer) {
            const TilePoint target = scene.screenToMapPointAtZ(cursor.x, cursor.y, 0);
            scene.zoomAt(closer, cursor.x, cursor.y);
            const Point2D moved = scene.mapPointToScreen(target);
            // The camera is in whole map pixels, so the error grows with the zoom
            const int tolerance = static_cast<int>(3 * scene.zoom()) + 1;
            INFO("Zoom " << scene.zoom() << ", cursor " << cursor.x << "," << cursor.y);
            CHECK(std::abs(moved.x - cursor.x) <= tolerance);
            CHECK(std::abs(moved.y - cursor.y) <= tolerance);
        };
        while (scene.zoom() < 3.0f) checkZoom(true);
        while (scene.zoom() > 0.25f) checkZoom(false);
    }
}

TEST_CASE("A mission is shown from the player's agents", "[editor][scene]") {
    SmallMission mission;
    mission.addPed(PedInstance::kPedTypeAgent, 14, 2);
    const PedInstance *pAgent = mission.addPed(PedInstance::kPedTypeAgent, 9, 7, true);

    MapScene scene;
    scene.setViewSize(kViewWidth, kViewHeight);
    scene.setMission(mission.get(), 1);

    const Point2D position = scene.entityPointToScreen(pAgent->position());
    CHECK(std::abs(position.x - kViewWidth / 2) <= 32);
    CHECK(std::abs(position.y - kViewHeight / 2) <= 32);
    CHECK(scene.activeZ() == pAgent->tileZ());
}

TEST_CASE("The tile under the cursor is the one that is drawn", "[editor][scene]") {
    SmallMission mission;
    MapScene scene;
    scene.setViewSize(kViewWidth, kViewHeight);
    const uint32_t background = render(scene)[0];
    scene.setMission(mission.get(), 1);

    auto countMismatches = [&]() {
        const std::vector<uint32_t> pixels = render(scene);
        int mismatches = 0;
        for (int y = 0; y < kViewHeight; ++y) {
            for (int x = 0; x < kViewWidth; ++x) {
                TilePoint tile;
                uint32_t expected = background;
                if (scene.findTileAtScreen(x, y, &tile)) {
                    expected = tileColor(static_cast<uint8_t>(mission.map().getTileIdAt(tile.tx, tile.ty, tile.tz)));
                }
                if (pixels[y * kViewWidth + x] != expected) ++mismatches;
            }
        }
        return mismatches;
    };

    SECTION("In the middle of the map") {
        CHECK(countMismatches() == 0);
    }
    SECTION("On the edge of the map") {
        // The upper corner, with some background around it
        scene.setCamera(kMapSize * 32 - kViewWidth / 2, 0);
        CHECK(countMismatches() == 0);
    }
    SECTION("Without the buildings") {
        scene.setFilterBuildings(false);
        CHECK(countMismatches() == 0);
    }
    SECTION("Outside of the map") {
        scene.setCamera(100000, 100000);
        CHECK(countMismatches() == 0);
        CHECK_FALSE(hasColor(render(scene), tileColor(kGroundTile)));
    }
}

TEST_CASE("The filters hide the entities and the buildings", "[editor][scene]") {
    SmallMission mission;
    struct FilteredPed {
        PedInstance *pPed;
        void (MapScene::*setFilter)(bool);
    };
    // Far enough from each other to be selected one by one
    const std::array<FilteredPed, 5> peds = { {
        { mission.addPed(PedInstance::kPedTypeCivilian, 2, 2), &MapScene::setFilterCivilians },
        { mission.addPed(PedInstance::kPedTypePolice, 2, 7), &MapScene::setFilterPolice },
        { mission.addPed(PedInstance::kPedTypeGuard, 7, 2), &MapScene::setFilterGuards },
        { mission.addPed(PedInstance::kPedTypeCriminal, 12, 12), &MapScene::setFilterCriminals },
        { mission.addPed(PedInstance::kPedTypeAgent, 7, 7), &MapScene::setFilterAgents },
    } };

    MapScene scene;
    // The whole map fits in the view
    scene.setViewSize(1100, 700);
    scene.setMission(mission.get(), 1);
    scene.setCamera(0, 0);
    auto isSelectable = [&](PedInstance *pPed) {
        const Point2D position = scene.entityPointToScreen(pPed->position());
        return scene.hitTestEntityAtScreen(position.x, position.y) == pPed;
    };

    SECTION("Each filter only hides its own type") {
        const std::vector<uint32_t> complete = render(scene);
        for (const FilteredPed &filtered : peds) {
            (scene.*filtered.setFilter)(false);
            CHECK(render(scene) != complete);
            for (const FilteredPed &other : peds) {
                CHECK(isSelectable(other.pPed) == (other.pPed != filtered.pPed));
            }
            (scene.*filtered.setFilter)(true);
        }
    }

    SECTION("Clear all only leaves the ground, and select all shows everything again") {
        const std::vector<uint32_t> complete = render(scene);
        const uint32_t background = complete[0];
        CHECK(hasColor(complete, tileColor(kWallTile)));

        scene.selectAllFilters(false);
        const std::vector<uint32_t> filtered = render(scene);
        CHECK(hasColor(filtered, tileColor(kGroundTile)));
        CHECK(std::all_of(filtered.begin(), filtered.end(), [&](uint32_t pixel) {
            return pixel == background || pixel == tileColor(kGroundTile);
        }));
        for (const FilteredPed &hidden : peds) CHECK_FALSE(isSelectable(hidden.pPed));

        scene.selectAllFilters(true);
        CHECK(render(scene) == complete);
    }
}

TEST_CASE("The slice view hides the entities above the active layer", "[editor][scene]") {
    SmallMission mission;
    PedInstance *pPed = mission.addPed(PedInstance::kPedTypeCivilian, 8, 8);
    MapScene scene;
    scene.setViewSize(kViewWidth, kViewHeight);
    scene.setMission(mission.get(), 1);
    scene.centerOnEntity(pPed);
    const Point2D position = scene.entityPointToScreen(pPed->position());

    scene.setSliceView(true);
    scene.setActiveZ(pPed->tileZ());
    CHECK(scene.hitTestEntityAtScreen(position.x, position.y) == pPed);
    scene.setActiveZ(pPed->tileZ() - 1);
    CHECK(scene.hitTestEntityAtScreen(position.x, position.y) == nullptr);
    scene.setSliceView(false);
    CHECK(scene.hitTestEntityAtScreen(position.x, position.y) == pPed);
}

TEST_CASE("The active layer stays on the map", "[editor][scene]") {
    SmallMission mission;
    MapScene scene;
    scene.setViewSize(kViewWidth, kViewHeight);
    scene.setMission(mission.get(), 1);

    scene.setActiveZ(1000);
    CHECK(scene.activeZ() == kMapHeight - 1);
    scene.setActiveZ(-1);
    CHECK(scene.activeZ() == 0);

    // The slice view hides the layers above the active one
    CHECK(hasColor(render(scene), tileColor(kWallTile)));
    scene.setSliceView(true);
    CHECK_FALSE(hasColor(render(scene), tileColor(kWallTile)));
    CHECK(hasColor(render(scene), tileColor(kGroundTile)));
    scene.setActiveZ(1);
    CHECK(hasColor(render(scene), tileColor(kWallTile)));
    CHECK_FALSE(hasColor(render(scene), tileColor(kRoofTile)));
}

TEST_CASE("The selected entity has a box around it", "[editor][scene]") {
    SmallMission mission;
    PedInstance *pPed = mission.addPed(PedInstance::kPedTypeAgent, 8, 8, true);
    MapScene scene;
    scene.setMission(mission.get(), 1);

    // Up to a view that is smaller than the box
    for (const Point2D size : { Point2D{ kViewWidth, kViewHeight }, Point2D{ 20, 20 }, Point2D{ 1, 1 } }) {
        for (const float zoom : { 0.25f, 1.0f, 3.0f }) {
            scene.setViewSize(size.x, size.y);
            scene.setZoom(zoom);
            scene.centerOnEntity(pPed);
            scene.setSelectedEntity(nullptr);
            const std::vector<uint32_t> unselected = render(scene);
            scene.setSelectedEntity(pPed);
            const std::vector<uint32_t> selected = render(scene);
            if (size.x == kViewWidth) CHECK(selected != unselected);
        }
    }

    // The box follows the entity out of the view
    scene.setCamera(100000, 100000);
    const std::vector<uint32_t> selected = render(scene);
    scene.setSelectedEntity(nullptr);
    CHECK(render(scene) == selected);
}
