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
#include <catch2/generators/catch_generators.hpp>

#include <algorithm>
#include <cstdint>
#include <vector>

#include "editing_scene.h"
#include "smallmission.h"

using rs_imgui_editor::EditingScene;
using rs_imgui_editor::Tool;
using rs_knl::PedInstance;
using rs_knl::TilePoint;

namespace {

constexpr int kViewWidth = 640;
constexpr int kViewHeight = 480;
constexpr uint8_t kBrush = kRoofTile;
//! The top layer is not saved
constexpr int kHighestZ = kMapHeight - 2;

bool isSamePosition(const TilePoint &a, const TilePoint &b) {
    return a.tx == b.tx && a.ty == b.ty && a.tz == b.tz && a.ox == b.ox && a.oy == b.oy && a.oz == b.oz;
}

//! A scene that shows the middle of the small mission, where a layer is chosen by hand
class SceneFixture {
public:
    SceneFixture() : scene(commands) {
        scene.setViewSize(kViewWidth, kViewHeight);
        scene.setMission(mission.get(), 1);
        scene.centerOnTile(TilePoint(8, 8, 1));
        scene.setBrush(kBrush);
    }

    //! Uses a painting tool on one layer
    void startPainting(Tool tool, int z) {
        scene.setTool(tool);
        scene.setActiveZ(z);
        scene.setManualLayerOverride(true);
    }

    Point2D screen(int tx, int ty, int tz) const { return scene.mapPointToScreen(TilePoint(tx, ty, tz, 128, 128)); }
    void press(const Point2D &p) { scene.press(p.x, p.y); }
    void hover(const Point2D &p) { scene.hover(p.x, p.y); }
    int tile(int tx, int ty, int tz) { return mission.map().getTileIdAt(tx, ty, tz); }

    std::vector<int> tiles() {
        std::vector<int> ids;
        for (int z = 0; z < kMapHeight; ++z) {
            for (int y = 0; y < kMapSize; ++y) {
                for (int x = 0; x < kMapSize; ++x) ids.push_back(tile(x, y, z));
            }
        }
        return ids;
    }

    SmallMission mission;
    rs_win_editor::EditorCommandStack commands;
    EditingScene scene;
};

} // namespace

TEST_CASE("The editing scene works without a mission", "[editor][editing]") {
    rs_win_editor::EditorCommandStack commands;
    EditingScene scene(commands);
    scene.setViewSize(kViewWidth, kViewHeight);
    std::vector<uint32_t> pixels(kViewWidth * kViewHeight);
    for (const Tool tool : { Tool::SelectEntity, Tool::SelectTile, Tool::Pencil, Tool::BoxFill }) {
        scene.setTool(tool);
        scene.press(100, 100);
        scene.hover(200, 200);
        scene.release();
        scene.deleteSelection();
        scene.moveSelection(1);
        scene.undo();
        scene.redo();
        scene.renderOverlays(pixels.data());
    }
    CHECK_FALSE(commands.canUndo());
}

TEST_CASE_METHOD(SceneFixture, "An entity is moved with the mouse", "[editor][editing]") {
    PedInstance *pPed = mission.addPed(PedInstance::kPedTypeCivilian, 8, 8);
    const TilePoint start(8, 8, 1, 40, 200, 17);
    pPed->setPosition(start);
    const Point2D mouse = scene.entityPointToScreen(start);
    press(mouse);
    REQUIRE(scene.selectedEntity() == pPed);

    SECTION("A click does not move it, even if the mouse trembles") {
        scene.hover(mouse.x + 4, mouse.y - 4);
        scene.release();
        CHECK(isSamePosition(pPed->position(), start));
        CHECK_FALSE(commands.canUndo());
    }
    SECTION("A drag follows the mouse and is a single step of the history") {
        // One tile along X is 32 pixels to the right and 16 down
        scene.hover(mouse.x + 32, mouse.y + 16);
        scene.hover(mouse.x + 64, mouse.y + 32);
        scene.release();
        CHECK(isSamePosition(pPed->position(), TilePoint(10, 8, 1, 40, 200, 17)));
        scene.undo();
        CHECK(isSamePosition(pPed->position(), start));
        CHECK_FALSE(commands.canUndo());
        scene.redo();
        CHECK(isSamePosition(pPed->position(), TilePoint(10, 8, 1, 40, 200, 17)));
    }
    SECTION("It never leaves the map") {
        for (const Point2D far : { Point2D{ -5000, 0 }, Point2D{ 5000, 0 }, Point2D{ 0, -5000 }, Point2D{ 0, 5000 } }) {
            scene.hover(far.x, far.y);
            const TilePoint position = pPed->position();
            CHECK((position.tx >= 0 && position.tx < kMapSize && position.ty >= 0 && position.ty < kMapSize));
        }
    }
    SECTION("A canceled drag, or an undo in the middle of it, puts it back") {
        scene.hover(mouse.x + 64, mouse.y + 32);
        REQUIRE_FALSE(isSamePosition(pPed->position(), start));
        SECTION("Cancel") { scene.cancel(); }
        SECTION("Undo") { scene.undo(); }
        SECTION("Another tool") { scene.setTool(Tool::Pencil); }
        CHECK(isSamePosition(pPed->position(), start));
        scene.release();
        CHECK_FALSE(commands.canUndo());
    }
    SECTION("Another mission forgets the drag") {
        scene.hover(mouse.x + 64, mouse.y + 32);
        scene.setMission(nullptr, 0);
        CHECK_FALSE(scene.isBusy());
        CHECK_FALSE(scene.hasSelection());
        scene.release();
        CHECK_FALSE(commands.canUndo());
    }
}

TEST_CASE_METHOD(SceneFixture, "Clicking again selects the next entity that overlaps", "[editor][editing]") {
    PedInstance *pFirst = mission.addPed(PedInstance::kPedTypeCivilian, 8, 8);
    PedInstance *pSecond = mission.addPed(PedInstance::kPedTypeCivilian, 8, 8);
    const Point2D mouse = scene.entityPointToScreen(pFirst->position());
    std::vector<const void *> selected;
    for (int i = 0; i < 3; ++i) {
        press(mouse);
        scene.release();
        selected.push_back(scene.selectedEntity());
    }
    CHECK(selected[0] != selected[1]);
    CHECK(selected[0] == selected[2]);
    CHECK((selected[0] == pFirst || selected[0] == pSecond));
    CHECK((selected[1] == pFirst || selected[1] == pSecond));
}

TEST_CASE_METHOD(SceneFixture, "The selection is deleted and moved to another layer", "[editor][editing]") {
    PedInstance *pPed = mission.addPed(PedInstance::kPedTypeCivilian, 8, 8);
    scene.setSelectedEntity(pPed);

    SECTION("A deleted entity comes back with an undo") {
        scene.deleteSelection();
        CHECK(mission.get()->numPeds() == 0);
        CHECK_FALSE(scene.hasSelection());
        scene.undo();
        REQUIRE(mission.get()->numPeds() == 1);
        CHECK(mission.get()->ped(0) == pPed);

        // Selected, then removed by the history
        scene.setSelectedEntity(pPed);
        scene.redo();
        CHECK_FALSE(scene.hasSelection());
    }
    SECTION("An entity stays between the first and the last layer") {
        for (int i = 0; i < 2 * kMapHeight; ++i) scene.moveSelection(1);
        CHECK(pPed->tileZ() == kMapHeight - 1);
        for (int i = 0; i < 2 * kMapHeight; ++i) scene.moveSelection(-1);
        CHECK(pPed->tileZ() == 0);
    }
    SECTION("A tile stays on the layers that are saved") {
        const std::vector<int> before = tiles();
        scene.setTool(Tool::SelectTile);
        const Point2D mouse = screen(8, 8, 0);
        press(mouse);
        scene.release();
        REQUIRE(scene.hasSelectedTile());
        CHECK(scene.brush() == tile(scene.selectedTile().tx, scene.selectedTile().ty, scene.selectedTile().tz));
        for (int i = 0; i < 2 * kMapHeight; ++i) scene.moveSelection(1);
        CHECK(scene.selectedTile().tz == kHighestZ);
        while (commands.canUndo()) scene.undo();
        CHECK(tiles() == before);
    }
}

TEST_CASE_METHOD(SceneFixture, "The pencil paints a continuous line", "[editor][editing]") {
    const std::vector<int> before = tiles();
    startPainting(Tool::Pencil, 1);
    press(screen(4, 6, 1));
    // The mouse jumps over several tiles
    hover(screen(10, 6, 1));

    SECTION("The line is a single step of the history") {
        scene.release();
        for (int x = 4; x <= 10; ++x) {
            INFO("Tile " << x);
            CHECK(tile(x, 6, 1) == kBrush);
        }
        const std::vector<int> after = tiles();
        scene.undo();
        CHECK(tiles() == before);
        CHECK_FALSE(commands.canUndo());
        scene.redo();
        CHECK(tiles() == after);
    }
    SECTION("A canceled line is erased") {
        scene.cancel();
        CHECK(tiles() == before);
        CHECK_FALSE(commands.canUndo());
    }
    SECTION("A line that leaves the map paints its last tiles") {
        hover({ -5000, 100 });
        hover({ 5000, 5000 });
        scene.release();
        scene.undo();
        CHECK(tiles() == before);
    }
}

TEST_CASE_METHOD(SceneFixture, "Painting the same tile again changes nothing", "[editor][editing]") {
    startPainting(Tool::Pencil, 1);
    press(screen(6, 6, 1));
    scene.release();
    REQUIRE(commands.canUndo());
    commands.markSaved();
    press(screen(6, 6, 1));
    scene.release();
    CHECK_FALSE(commands.isModified());
}

TEST_CASE_METHOD(SceneFixture, "The painting tools choose the layer", "[editor][editing]") {
    scene.setTool(Tool::Pencil);
    SECTION("On top of the tile under the mouse") {
        TilePoint under;
        const Point2D mouse = screen(8, 8, 0);
        REQUIRE(scene.findTileAtScreen(mouse.x, mouse.y, &under));
        hover(mouse);
        REQUIRE(scene.hasTarget());
        CHECK(scene.target().tx == under.tx);
        CHECK(scene.target().ty == under.ty);
        CHECK(scene.target().tz == std::min(under.tz + 1, kHighestZ));
    }
    SECTION("The layer in use is kept without the automatic layer, until it is back") {
        const Point2D ground = screen(8, 8, 0);
        hover(ground);
        const int automaticZ = scene.activeZ();
        REQUIRE(automaticZ > 0);
        scene.setLayerAutomatic(false);
        hover(screen(9, 9, 0));
        CHECK(scene.target().tz == automaticZ);

        scene.setActiveZ(0);
        scene.setLayerAutomatic(true);
        CHECK(scene.isLayerAutomatic());
        hover(ground);
        CHECK(scene.target().tz == automaticZ);
    }
    SECTION("Never the layer that is not saved") {
        startPainting(Tool::Pencil, kMapHeight - 1);
        hover(screen(8, 8, kHighestZ));
        CHECK(scene.target().tz == kHighestZ);
    }
    SECTION("The slice does not move with the mouse") {
        scene.setSliceView(true);
        scene.setActiveZ(1);
        hover(screen(8, 8, 1));
        CHECK(scene.activeZ() == 1);
        CHECK(scene.target().tz == 1);
    }
}

TEST_CASE_METHOD(SceneFixture, "The box fills a rectangle", "[editor][editing]") {
    const std::vector<int> before = tiles();
    startPainting(Tool::BoxFill, 1);
    // From the last corner to the first one
    press(screen(9, 8, 1));
    hover(screen(6, 5, 1));
    // Nothing changes before the button is released
    CHECK(tiles() == before);

    std::vector<uint32_t> pixels(kViewWidth * kViewHeight);
    scene.renderOverlays(pixels.data());
    CHECK(std::any_of(pixels.begin(), pixels.end(), [](uint32_t pixel) { return pixel != 0; }));

    scene.release();
    for (int y = 0; y < kMapSize; ++y) {
        for (int x = 0; x < kMapSize; ++x) {
            const bool isInside = x >= 6 && x <= 9 && y >= 5 && y <= 8;
            INFO("Tile " << x << ", " << y);
            CHECK(tile(x, y, 1) == (isInside ? kBrush : before[static_cast<size_t>((kMapSize + y) * kMapSize + x)]));
        }
    }
    scene.undo();
    CHECK(tiles() == before);
}

TEST_CASE_METHOD(SceneFixture, "A tile is moved or copied with the mouse", "[editor][editing]") {
    // Only one tile on this layer, so that the mouse finds it
    mission.map().setTileAt(8, 8, 2, kWallTile);
    const std::vector<int> before = tiles();
    scene.setTool(Tool::SelectTile);
    const Point2D mouse = screen(8, 8, 2);
    press(mouse);
    REQUIRE(scene.hasSelectedTile());
    const TilePoint source = scene.selectedTile();
    const int id = tile(source.tx, source.ty, source.tz);
    hover({ mouse.x + 32, mouse.y + 16 });
    CHECK(tiles() == before);

    const bool isCopy = GENERATE(false, true);
    scene.release(isCopy);
    CHECK(scene.selectedTile().tx == source.tx + 1);
    CHECK(tile(source.tx + 1, source.ty, source.tz) == id);
    CHECK((tile(source.tx, source.ty, source.tz) == id) == isCopy);
    scene.undo();
    CHECK(tiles() == before);
}
