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
#include <functional>
#include <numeric>
#include <random>
#include <string>
#include <utility>
#include <vector>

#include "editing_scene.h"
#include "mission_session.h"
#include "smallmission.h"
#include "rs-kernel/model/static.h"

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
    scene.setPlacement({ &rs_win_editor::entityTemplates(rs_win_editor::EntityKind::Actor).front() });
    std::vector<uint32_t> pixels(kViewWidth * kViewHeight);
    for (const Tool tool : { Tool::SelectEntity, Tool::SelectTile, Tool::Pencil, Tool::BoxFill, Tool::Place }) {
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
    SECTION("The line follows the mouse") {
        hover(screen(10, 9, 1));
        scene.release();
        std::vector<int> expected = before;
        auto paint = [&expected](int x, int y) { expected[static_cast<size_t>((kMapSize + y) * kMapSize + x)] = kBrush; };
        for (int x = 4; x <= 10; ++x) paint(x, 6);
        for (int y = 6; y <= 9; ++y) paint(10, y);
        CHECK(tiles() == expected);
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

TEST_CASE_METHOD(SceneFixture, "A click with the automatic layer paints a single tile", "[editor][editing]") {
    const std::vector<int> before = tiles();
    scene.setTool(GENERATE(Tool::Pencil, Tool::BoxFill));
    int numWrongClicks = 0;
    // All the places of a tile, on the ground and on the buildings
    for (int y = 200; y < 232; y += 5) {
        for (int x = 280; x < 344; x += 7) {
            scene.press(x, y);
            // The view calls it at each frame, even if the mouse does not move
            scene.hover(x, y);
            scene.release();
            const std::vector<int> after = tiles();
            const int numChanges = std::inner_product(before.begin(), before.end(), after.begin(), 0, std::plus<>(), std::not_equal_to<>());
            if (numChanges > 1) ++numWrongClicks;
            scene.undo();
            REQUIRE(tiles() == before);
        }
    }
    CHECK(numWrongClicks == 0);
}

TEST_CASE_METHOD(SceneFixture, "The edges of the map are exact", "[editor][editing]") {
    // The first tiles, and the empty space around them
    const Point2D corner = screen(0, 0, 1);

    SECTION("Nothing is painted outside of the map") {
        startPainting(Tool::Pencil, 1);
        int numTargets = 0;
        for (int y = corner.y - 60; y < corner.y + 60; y += 3) {
            for (int x = corner.x - 60; x < corner.x + 60; x += 3) {
                hover({ x, y });
                if (!scene.hasTarget()) continue;
                ++numTargets;
                const TilePoint &target = scene.target();
                CHECK((target.tx >= 0 && target.ty >= 0 && target.ox >= 0 && target.oy >= 0));
            }
        }
        CHECK(numTargets > 0);
    }
    SECTION("An entity does not leave the map") {
        rs_knl::PedInstance *pPed = mission.addPed(rs_knl::PedInstance::kPedTypeGuard, 1, 1);
        scene.setTool(Tool::SelectEntity);
        const Point2D mouse = scene.entityPointToScreen(pPed->position());
        press(mouse);
        REQUIRE(scene.selectedEntity() == pPed);
        for (int y = mouse.y - 60; y <= mouse.y; y += 3) {
            for (int x = mouse.x - 60; x <= mouse.x + 60; x += 3) {
                hover({ x, y });
                const TilePoint position = pPed->position();
                CHECK((position.tx >= 0 && position.ty >= 0 && position.ox >= 0 && position.oy >= 0));
            }
        }
        scene.cancel();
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
        SECTION("With the option") { scene.setLayerAutomatic(true); }
        SECTION("With another tool") {
            scene.setAutoLayerSwitchingEnabled(true);
            scene.setManualLayerOverride(true);
            REQUIRE_FALSE(scene.isLayerAutomatic());
            scene.setTool(Tool::BoxFill);
        }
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

TEST_CASE_METHOD(SceneFixture, "A click places an entity", "[editor][editing][placement]") {
    scene.setTool(Tool::Place);
    const Point2D mouse = screen(8, 8, 0);

    SECTION("Without a template, nothing happens") {
        press(mouse);
        scene.release();
        CHECK_FALSE(commands.canUndo());
        CHECK(scene.takeProblem().empty());
    }
    SECTION("On top of the tile under the mouse, and selected") {
        scene.setPlacement({ &rs_win_editor::entityTemplates(rs_win_editor::EntityKind::Actor).front() });
        TilePoint under;
        REQUIRE(scene.findTileAtScreen(mouse.x, mouse.y, &under));
        hover(mouse);
        const TilePoint target = scene.target();
        CHECK(target.tz == under.tz + 1);

        std::vector<uint32_t> pixels(kViewWidth * kViewHeight);
        scene.renderOverlays(pixels.data());
        CHECK(std::any_of(pixels.begin(), pixels.end(), [](uint32_t pixel) { return pixel != 0; }));

        press(mouse);
        scene.release();
        REQUIRE(mission.get()->numPeds() == 1);
        CHECK(isSamePosition(mission.get()->ped(0)->position(), target));
        CHECK(scene.selectedEntity() == mission.get()->ped(0));
        scene.undo();
        CHECK(mission.get()->numPeds() == 0);
        CHECK_FALSE(scene.hasSelection());
    }
    SECTION("The top layer can hold entities, but not tiles") {
        scene.setPlacement({ &rs_win_editor::entityTemplates(rs_win_editor::EntityKind::Actor).front() });
        startPainting(Tool::Place, kMapHeight - 1);
        press(screen(8, 8, kMapHeight - 1));
        REQUIRE(mission.get()->numPeds() == 1);
        CHECK(mission.get()->ped(0)->tileZ() == kMapHeight - 1);
    }
    SECTION("The reason of a refusal is given once") {
        rs_win_editor::EntityPlacement agent{ &rs_win_editor::entityTemplates(rs_win_editor::EntityKind::Actor).back() };
        agent.isPlayerAgent = true;
        scene.setPlacement(agent);
        for (int i = 0; i < 4; ++i) press(mouse);
        CHECK(scene.takeProblem().empty());
        press(mouse);
        CHECK_FALSE(scene.takeProblem().empty());
        CHECK(scene.takeProblem().empty());
        CHECK(commands.undoCount() == 4);
    }
}

namespace {

//! A scene where the Place tool adds a mailbox
struct PlaceFixture : SceneFixture {
    PlaceFixture() {
        // The whole map, and what is around it
        scene.setZoom(0.5f);
        scene.centerOnTile(TilePoint(8, 8, 1));
        scene.setTool(Tool::Place);
        for (const rs_win_editor::EntityTemplate &entity : rs_win_editor::entityTemplates(rs_win_editor::EntityKind::Static)) {
            if (std::string(entity.name) == "Mailbox") scene.setPlacement({ &entity });
        }
        REQUIRE(scene.placement().pTemplate != nullptr);
    }

    bool hasPreview() {
        std::vector<uint32_t> pixels(kViewWidth * kViewHeight);
        scene.renderOverlays(pixels.data());
        return std::any_of(pixels.begin(), pixels.end(), [](uint32_t pixel) { return pixel != 0; });
    }
};

} // namespace

TEST_CASE_METHOD(PlaceFixture, "The entity is placed where its preview was", "[editor][editing][placement]") {
    SECTION("With the automatic layer") {}
    SECTION("With a layer chosen by hand") {
        const int z = GENERATE(0, 1, kMapHeight - 1);
        scene.setLayerAutomatic(false);
        scene.setActiveZ(z);
        hover(screen(8, 8, z));
        CHECK(scene.target().tz == z);
    }
    SECTION("In the slice, which does not move") {
        const int z = GENERATE(0, 1, kMapHeight - 1);
        scene.setSliceView(true);
        scene.setActiveZ(z);
        hover(screen(8, 8, z));
        CHECK(scene.target().tz == z);
    }
    SECTION("In the slice of the automatic layer") {
        hover(screen(8, 8, 0));
        REQUIRE(scene.isLayerAutomatic());
        REQUIRE(scene.activeZ() > 0);
        scene.setSliceView(true);
    }
    const int oldZ = scene.isLayerAutomatic() && !scene.isSliceView() ? -1 : scene.activeZ();

    // Over the whole view: the buildings, the edges of the map and what is around it
    int numPlaced = 0, numOutside = 0;
    for (int y = 3; y < kViewHeight; y += 19) {
        for (int x = 1; x < kViewWidth; x += 23) {
            INFO("Mouse " << x << ", " << y);
            scene.hover(x, y);
            const bool hasTarget = scene.hasTarget();
            const TilePoint target = scene.target();
            REQUIRE(hasPreview() == hasTarget);
            scene.press(x, y);
            scene.release();
            REQUIRE(scene.takeProblem().empty());
            REQUIRE(mission.get()->numStatics() == (hasTarget ? 1u : 0u));
            if (oldZ >= 0) REQUIRE(scene.activeZ() == oldZ);
            if (!hasTarget) {
                ++numOutside;
                continue;
            }
            ++numPlaced;
            const TilePoint position = mission.get()->statics(0)->position();
            REQUIRE(isSamePosition(position, target));
            REQUIRE((position.tx >= 0 && position.tx < kMapSize && position.ty >= 0 && position.ty < kMapSize));
            REQUIRE((position.tz >= 0 && position.tz < kMapHeight));
            scene.undo();
            REQUIRE_FALSE(commands.canUndo());
        }
    }
    CHECK(numPlaced > 100);
    CHECK(numOutside > 100);
}

// Next to the first tiles of the map, the place inside the tile is negative: Map::screenToTilePoint() rounds towards zero
TEST_CASE_METHOD(PlaceFixture, "The place of a new entity fits in the file", "[editor][editing][placement]") {
    const bool isAutomatic = GENERATE(true, false);
    if (!isAutomatic) {
        scene.setLayerAutomatic(false);
        scene.setActiveZ(1);
    }
    int numTargets = 0, numWrong = 0;
    for (int y = 0; y < kViewHeight; y += 5) {
        for (int x = 0; x < kViewWidth; x += 7) {
            scene.hover(x, y);
            if (!scene.hasTarget()) continue;
            ++numTargets;
            const TilePoint target = scene.target();
            if (target.ox < 0 || target.ox > 255 || target.oy < 0 || target.oy > 255) ++numWrong;
        }
    }
    INFO(numTargets << " places");
    CHECK(numWrong == 0);
}

TEST_CASE("The preview is drawn again when it changes", "[editor][editing][placement]") {
    struct Scene : EditingScene {
        using EditingScene::EditingScene;
        void viewChanged() override { isOutdated = true; }
        bool isOutdated = false;
    };
    SmallMission mission;
    rs_win_editor::EditorCommandStack commands;
    Scene scene(commands);
    scene.setViewSize(kViewWidth, kViewHeight);
    scene.setMission(mission.get(), 1);
    scene.centerOnTile(TilePoint(8, 8, 1));
    scene.setTool(Tool::Place);
    const Point2D mouse = scene.mapPointToScreen(TilePoint(8, 8, 0, 128, 128));
    scene.hover(mouse.x, mouse.y);

    auto isOutdated = [&scene] { return std::exchange(scene.isOutdated, false); };
    isOutdated();
    scene.setPlacement({ &rs_win_editor::entityTemplates(rs_win_editor::EntityKind::Actor).front() });
    CHECK(isOutdated());
    scene.hover(mouse.x, mouse.y);
    CHECK_FALSE(isOutdated());
    // On the same tile
    scene.hover(mouse.x + 4, mouse.y);
    CHECK(isOutdated());
}

TEST_CASE_METHOD(PlaceFixture, "The palette keeps its choice when the mission changes", "[editor][editing][placement]") {
    const Point2D mouse = screen(8, 8, 0);
    hover(mouse);
    REQUIRE(hasPreview());

    SECTION("Without a mission") {
        scene.setMission(nullptr, 0);
        press(mouse);
        CHECK_FALSE(hasPreview());
        CHECK_FALSE(commands.canUndo());
    }
    scene.setMission(mission.get(), 2);
    // The mouse did not move over the new map yet
    CHECK_FALSE(scene.hasTarget());
    CHECK_FALSE(hasPreview());
    CHECK(scene.tool() == Tool::Place);
    scene.centerOnTile(TilePoint(8, 8, 1));
    press(mouse);
    CHECK(mission.get()->numStatics() == 1);
}

TEST_CASE_METHOD(PlaceFixture, "A refused entity does not change the selection nor the history", "[editor][editing][placement]") {
    rs_win_editor::EntityPlacement agent{ &rs_win_editor::entityTemplates(rs_win_editor::EntityKind::Actor).back() };
    agent.factionId = 3;
    scene.setPlacement(agent);
    const Point2D mouse = screen(8, 8, 0);
    for (int i = 0; i < 9; ++i) press(mouse);
    CHECK_FALSE(scene.takeProblem().empty());
    CHECK(scene.selectedEntity() == mission.get()->ped(7));
    scene.undo();
    press(mouse);
    REQUIRE(mission.get()->numPeds() == 8);
    scene.undo();
    scene.undo();
    agent.factionId = 99;
    scene.setPlacement(agent);
    press(mouse);
    CHECK_FALSE(scene.takeProblem().empty());
    CHECK(commands.undoCount() == 6);
    scene.redo();
    scene.redo();
    CHECK(mission.get()->numPeds() == 8);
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
    // The next tile to paint is the one that was picked
    REQUIRE(id != kBrush);
    CHECK(scene.brush() == id);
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

TEST_CASE_METHOD(SceneFixture, "Another action ends a change of the tiles", "[editor][editing]") {
    mission.map().setTileAt(8, 8, 2, kWallTile);
    const std::vector<int> before = tiles();
    // An older step, which the undo must find
    startPainting(Tool::Pencil, 1);
    press(screen(3, 3, 1));
    scene.release();
    const std::vector<int> painted = tiles();
    REQUIRE(painted != before);

    const Tool tool = GENERATE(Tool::Pencil, Tool::BoxFill, Tool::SelectTile);
    if (tool == Tool::SelectTile) {
        scene.setTool(tool);
    } else {
        startPainting(tool, 2);
    }
    press(screen(8, 8, 2));
    hover(screen(10, 9, 2));
    REQUIRE(scene.isBusy());

    SECTION("Undo") {
        scene.undo();
        CHECK(tiles() == before);
        scene.release();
        CHECK(tiles() == before);
        scene.redo();
    }
    SECTION("Redo") { scene.redo(); }
    SECTION("Another tool") { scene.setTool(Tool::SelectEntity); }
    SECTION("Another brush") { scene.setBrush(kGroundTile); }
    SECTION("Another way to choose the layer") { scene.setLayerAutomatic(false); }
    SECTION("No selection") { scene.clearSelection(); }
    SECTION("Another press") {
        scene.press(-5000, -5000);
    }
    CHECK_FALSE(scene.isBusy());
    scene.release();
    CHECK(tiles() == painted);
    CHECK(commands.undoCount() == 1);
}

TEST_CASE_METHOD(SceneFixture, "A line that was not finished is forgotten with its mission", "[editor][editing]") {
    startPainting(Tool::Pencil, 1);
    press(screen(4, 6, 1));
    hover(screen(7, 6, 1));
    scene.setMission(nullptr, 0);

    commands.clear();
    const std::vector<int> before = tiles();
    scene.setMission(mission.get(), 1);
    scene.centerOnTile(TilePoint(8, 8, 1));
    // Another tile than the ones of the first line, or nothing would be seen
    mission.map().setTileAt(5, 6, 1, kWallTile);
    const std::vector<int> changed = tiles();
    REQUIRE(changed != before);
    startPainting(Tool::Pencil, 1);
    press(screen(10, 10, 1));
    scene.release();
    CHECK(tile(5, 6, 1) == kWallTile);
    scene.undo();
    CHECK(tiles() == changed);
}

TEST_CASE_METHOD(SceneFixture, "A tile that the history removes is not selected any more", "[editor][editing]") {
    // There is no building on this cell
    mission.map().setTileAt(9, 8, 1, kWallTile);
    REQUIRE(tile(9, 8, 2) == 0);
    scene.setTool(Tool::SelectTile);
    press(screen(9, 8, 1));
    scene.release();
    REQUIRE(scene.hasSelectedTile());
    REQUIRE(scene.selectedTile().tz == 1);
    scene.moveSelection(1);
    CHECK(tile(9, 8, 2) == kWallTile);
    CHECK(scene.selectedTile().tz == 2);
    scene.undo();
    CHECK(tile(9, 8, 1) == kWallTile);
    CHECK_FALSE(scene.hasSelectedTile());
}

TEST_CASE_METHOD(SceneFixture, "The tile that is deleted leaves the right empty tile", "[editor][editing]") {
    mission.map().setTileAt(8, 8, 2, kWallTile);
    scene.setTool(Tool::SelectTile);
    press(screen(8, 8, 2));
    scene.release();
    REQUIRE(scene.hasSelectedTile());
    const TilePoint selected = scene.selectedTile();
    const std::vector<int> before = tiles();
    const int emptyTile = rs_win_editor::getEmptyTileIdForCell(&mission.map(), selected.tx, selected.ty, selected.tz);

    scene.deleteSelection();
    CHECK_FALSE(scene.hasSelection());
    CHECK(tile(selected.tx, selected.ty, selected.tz) == emptyTile);
    REQUIRE(commands.undoCount() == 1);

    // Nothing is left to delete
    scene.deleteSelection();
    CHECK(commands.undoCount() == 1);
    scene.undo();
    CHECK(tiles() == before);
}

TEST_CASE("The tools work up to the edges of the original maps", "[editor][editing][requires-data]") {
    const std::string dataDir = getTestVanillaDataFolder();
    if (dataDir.empty()) {
        SUCCEED("Isolated ./test original data folder not present; skipping the edges of the maps");
        return;
    }

    DataFolderGuard guard;
    rs_imgui_editor::MissionSession session;
    std::string error;
    REQUIRE(session.loadData(dataDir, error));
    REQUIRE(session.openMission(GENERATE(1, 22), error));
    rs_knl::Map *pMap = session.mission()->map();
    auto readTiles = [pMap]() {
        std::vector<int> ids;
        for (int z = 0; z < pMap->maxTz(); ++z) {
            for (int y = 0; y < pMap->maxTy(); ++y) {
                for (int x = 0; x < pMap->maxTx(); ++x) ids.push_back(pMap->getTileIdAt(x, y, z));
            }
        }
        return ids;
    };
    const std::vector<int> before = readTiles();

    EditingScene scene(session.commands());
    scene.setViewSize(kViewWidth, kViewHeight);
    scene.setMission(session.mission(), session.missionId());
    const int lastX = pMap->maxTx() - 1;
    const int lastY = pMap->maxTy() - 1;
    const int z = GENERATE_COPY(0, pMap->maxTz() - 2);
    for (const Point2D edge : { Point2D{ 0, 0 }, Point2D{ lastX, 0 }, Point2D{ 0, lastY }, Point2D{ lastX, lastY },
                                Point2D{ lastX / 2, 0 }, Point2D{ 0, lastY / 2 }, Point2D{ lastX, lastY / 2 }, Point2D{ lastX / 2, lastY } }) {
        for (const Tool tool : { Tool::Pencil, Tool::BoxFill, Tool::SelectTile, Tool::SelectEntity }) {
            INFO("Tile " << edge.x << ", " << edge.y << ", " << z << " with the tool " << static_cast<int>(tool));
            const TilePoint cell(edge.x, edge.y, z, 128, 128);
            scene.setTool(tool);
            scene.setActiveZ(z);
            scene.setManualLayerOverride(true);
            scene.setBrush(static_cast<uint8_t>(pMap->getTileIdAt(edge.x, edge.y, z) + 1));
            scene.centerOnTile(cell);
            const Point2D mouse = scene.mapPointToScreen(cell);
            // An entity can be brought to the edge, but not further
            rs_knl::PedInstance *pPed = session.mission()->ped(0);
            const TilePoint pedPosition = pPed->position();
            if (tool == Tool::SelectEntity) {
                pPed->setPosition(cell);
                const Point2D entity = scene.entityPointToScreen(cell);
                scene.press(entity.x, entity.y);
                REQUIRE(scene.hasSelectedEntity());
            } else {
                scene.press(mouse.x, mouse.y);
            }
            if (scene.isPaintingTool()) {
                REQUIRE(scene.hasTarget());
                CHECK(scene.target().tx == edge.x);
                CHECK(scene.target().ty == edge.y);
            }
            for (const Point2D move : { Point2D{ 400, 0 }, Point2D{ -400, 0 }, Point2D{ 0, 400 }, Point2D{ 0, -400 }, Point2D{ 0, 0 } }) {
                scene.hover(mouse.x + move.x, mouse.y + move.y);
                if (scene.hasSelectedEntity()) {
                    const TilePoint position = scene.selectedEntity()->position();
                    CHECK((position.tx >= 0 && position.tx <= lastX && position.ty >= 0 && position.ty <= lastY));
                }
            }
            scene.release();
            if (scene.isPaintingTool()) CHECK(pMap->getTileIdAt(edge.x, edge.y, z) == scene.brush());
            while (session.commands().canUndo()) scene.undo();
            pPed->setPosition(pedPosition);
            REQUIRE((readTiles() == before));
        }
    }
}

TEST_CASE("A ped is deleted in a mission with a train as soon as it is open", "[editor][editing][requires-data]") {
    const std::string dataDir = getTestVanillaDataFolder();
    if (dataDir.empty()) {
        SUCCEED("Isolated ./test original data folder not present; skipping the removal of a ped");
        return;
    }

    DataFolderGuard guard;
    rs_imgui_editor::MissionSession session;
    std::string error;
    REQUIRE(session.loadData(dataDir, error));
    for (const int id : { 3, 6, 14, 22, 35 }) {
        INFO("Mission " << id);
        REQUIRE(session.openMission(id, error));
        rs_knl::Mission *pMission = session.mission();
        EditingScene scene(session.commands());
        scene.setViewSize(kViewWidth, kViewHeight);
        scene.setMission(pMission, id);
        const size_t count = pMission->numPeds();
        rs_knl::PedInstance *pPed = pMission->ped(count - 1);
        scene.setSelectedEntity(pPed);
        scene.deleteSelection();
        CHECK(pMission->numPeds() == count - 1);
        scene.undo();
        REQUIRE(pMission->numPeds() == count);
        CHECK(pMission->ped(count - 1) == pPed);
    }
}

namespace {

//! Keeps the picture of the map while only the overlays change, as the native editor does
class KeptMapScene : public EditingScene {
public:
    using EditingScene::EditingScene;

    std::vector<uint32_t> draw() {
        if (std::exchange(isMapOutdated, false)) {
            map_.resize(kViewWidth * kViewHeight);
            renderMap(map_.data());
        }
        areOverlaysOutdated = false;
        std::vector<uint32_t> pixels = map_;
        renderObscuredEntities(pixels.data());
        renderOverlays(pixels.data());
        return pixels;
    }

    //! Draws everything again, without a change to what this scene keeps
    std::vector<uint32_t> drawAll() const {
        KeptMapScene copy(*this);
        std::vector<uint32_t> pixels(kViewWidth * kViewHeight);
        copy.render(pixels.data());
        copy.renderOverlays(pixels.data());
        return pixels;
    }

    bool isMapOutdated = true;
    bool areOverlaysOutdated = true;

protected:
    void viewChanged() override { isMapOutdated = areOverlaysOutdated = true; }
    void overlaysChanged() override { areOverlaysOutdated = true; }

private:
    std::vector<uint32_t> map_;
};

class KeptMapFixture {
public:
    KeptMapFixture() : scene(commands) {
        // Under the roof of a building, and in the open
        pHidden = mission.addPed(PedInstance::kPedTypeAgent, 8, 8, true);
        pVisible = mission.addPed(PedInstance::kPedTypeCivilian, 7, 8);
        scene.setViewSize(kViewWidth, kViewHeight);
        scene.setMission(mission.get(), 1);
        scene.centerOnTile(TilePoint(8, 8, 1));
        scene.setBrush(kBrush);
        scene.setPlacement({ &rs_win_editor::entityTemplates(rs_win_editor::EntityKind::Vehicle).front() });
    }

    Point2D screen(int tx, int ty, int tz) const { return scene.mapPointToScreen(TilePoint(tx, ty, tz, 128, 128)); }
    void hover(const Point2D &p) { scene.hover(p.x, p.y); }
    void press(const Point2D &p) { scene.press(p.x, p.y); }

    SmallMission mission;
    PedInstance *pHidden;
    PedInstance *pVisible;
    rs_win_editor::EditorCommandStack commands;
    KeptMapScene scene;
};

} // namespace

TEST_CASE_METHOD(KeptMapFixture, "The map is only drawn again when it changes", "[editor][editing][scene]") {
    enum class Change { None, Overlays, Map };
    auto lastChange = [this] {
        const Change change = scene.isMapOutdated ? Change::Map : scene.areOverlaysOutdated ? Change::Overlays : Change::None;
        scene.draw();
        return change;
    };
    const Point2D from = screen(6, 6, 0), to = screen(9, 6, 0);
    // What the fixture did is not checked here
    lastChange();

    SECTION("The mouse moves without a button") {
        for (const Tool tool : { Tool::SelectEntity, Tool::SelectTile, Tool::Pencil, Tool::BoxFill, Tool::Place }) {
            INFO("Tool " << static_cast<int>(tool));
            scene.setTool(tool);
            hover(from);
            lastChange();
            hover(from);
            CHECK(lastChange() == Change::None);
            hover(to);
            CHECK(lastChange() == Change::Overlays);
        }
    }
    SECTION("The preview of a box or of a tile that is moved") {
        for (const Tool tool : { Tool::BoxFill, Tool::SelectTile }) {
            INFO("Tool " << static_cast<int>(tool));
            scene.setTool(tool);
            hover(from);
            press(from);
            lastChange();
            hover(to);
            CHECK(lastChange() == Change::Overlays);
            scene.release();
            CHECK(lastChange() == Change::Map);
            scene.undo();
            CHECK(lastChange() == Change::Map);
        }
    }
    SECTION("A stroke changes the map at once") {
        scene.setTool(Tool::Pencil);
        hover(from);
        lastChange();
        press(from);
        CHECK(lastChange() == Change::Map);
        hover(to);
        CHECK(lastChange() == Change::Map);
        scene.cancel();
        CHECK(lastChange() == Change::Map);
    }
    SECTION("An entity that is moved") {
        const Point2D ped = scene.entityPointToScreen(pVisible->position());
        press(ped);
        REQUIRE(scene.selectedEntity() != nullptr);
        lastChange();
        hover({ ped.x + 64, ped.y });
        CHECK(lastChange() == Change::Map);
    }
    SECTION("The camera") {
        scene.setCamera(scene.camera().x + 5, scene.camera().y);
        CHECK(lastChange() == Change::Map);
        scene.zoomIn();
        CHECK(lastChange() == Change::Map);
        scene.centerOnTile(TilePoint(4, 4, 0));
        CHECK(lastChange() == Change::Map);
    }
    SECTION("The filters, the selection and the mission") {
        for (void (rs_win_editor::MapScene::*setFilter)(bool) :
             { &EditingScene::setFilterBuildings, &EditingScene::setFilterVehicles, &EditingScene::setFilterCivilians,
               &EditingScene::setFilterPolice, &EditingScene::setFilterGuards, &EditingScene::setFilterCriminals,
               &EditingScene::setFilterAgents, &EditingScene::setFilterWeapons, &EditingScene::selectAllFilters }) {
            (scene.*setFilter)(false);
            CHECK(lastChange() == Change::Map);
        }
        scene.setSelectedEntity(pHidden);
        CHECK(lastChange() == Change::Map);
        scene.setMission(mission.get(), 1);
        CHECK(lastChange() == Change::Map);
    }
}

TEST_CASE_METHOD(KeptMapFixture, "A hidden entity stands out under the mouse", "[editor][editing][scene]") {
    hover(screen(3, 3, 0));
    const std::vector<uint32_t> before = scene.draw();
    hover(screen(8, 8, 2));
    REQUIRE(scene.target().tx == 8);
    REQUIRE(scene.target().ty == 8);
    REQUIRE_FALSE(scene.isMapOutdated);
    const std::vector<uint32_t> after = scene.draw();
    CHECK((after != before));
    CHECK((after == scene.drawAll()));

    // Not for another tile of the same row or column
    for (const Point2D &other : { screen(8, 10, 0), screen(10, 8, 0) }) {
        hover(other);
        REQUIRE((scene.target().tx == 8) != (scene.target().ty == 8));
        CHECK((scene.draw() == before));
    }

    // A line joins the selected one to the roof
    constexpr uint32_t kGold = 0xFFFFD700;
    std::vector<uint32_t> pixels(kViewWidth * kViewHeight);
    scene.render(pixels.data());
    CHECK(std::count(pixels.begin(), pixels.end(), kGold) == 0);
    scene.setSelectedEntity(pHidden);
    scene.render(pixels.data());
    CHECK(std::count(pixels.begin(), pixels.end(), kGold) > 0);
}

TEST_CASE_METHOD(KeptMapFixture, "The kept map gives the same picture as a complete drawing", "[editor][editing][scene]") {
    std::minstd_rand random(GENERATE(1u, 2u, 3u, 4u));
    auto pick = [&random](int count) { return static_cast<int>(random() % static_cast<unsigned>(count)); };

    int numKept = 0;
    for (int i = 0; i < 400; ++i) {
        const Point2D mouse{ pick(kViewWidth), pick(kViewHeight) };
        const int action = pick(16);
        switch (action) {
        case 0: scene.setTool(static_cast<Tool>(pick(5))); break;
        case 1: scene.undo(); break;
        case 2: scene.redo(); break;
        case 3: scene.deleteSelection(); break;
        case 4: scene.moveSelection(pick(3) - 1); break;
        case 5: scene.setSliceView(!scene.isSliceView()); break;
        case 6: scene.setActiveZ(pick(kMapHeight)); break;
        case 7: scene.zoomAt(pick(2) == 0, mouse.x, mouse.y); break;
        case 8: case 9: scene.press(mouse.x, mouse.y); break;
        case 10: scene.release(pick(2) == 0); break;
        // Often over the hidden character
        case 11: hover(screen(8, 8, 2)); break;
        default: hover(mouse); break;
        }
        if (!scene.isMapOutdated) ++numKept;
        INFO("Step " << i << ", action " << action);
        REQUIRE((scene.draw() == scene.drawAll()));
    }
    CHECK(numKept > 100);
}
