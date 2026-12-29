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
#include <memory>
#include <random>
#include <utility>
#include <vector>

#include <SDL3/SDL_render.h>
#include <SDL3/SDL_surface.h>

#include "imgui.h"

#include "entity_templates.h"
#include "map_view.h"
#include "smallmission.h"

using rs_imgui_editor::EditingScene;
using rs_imgui_editor::MapView;
using rs_imgui_editor::Tool;
using rs_knl::PedInstance;
using rs_knl::TilePoint;
using rs_win_editor::MapScene;

namespace {

constexpr int kMaxWidth = 640;
constexpr int kMaxHeight = 480;

//! Dear ImGui and a renderer that draws in memory: no window is needed
class Screen {
public:
    Screen() : pSurface_(SDL_CreateSurface(kMaxWidth, kMaxHeight, SDL_PIXELFORMAT_ARGB8888), SDL_DestroySurface),
               pRenderer_(SDL_CreateSoftwareRenderer(pSurface_.get()), SDL_DestroyRenderer) {
        REQUIRE(pRenderer_);
        ImGui::CreateContext();
        ImGuiIO &io = ImGui::GetIO();
        io.IniFilename = nullptr;
        // The text is never drawn, so its textures are not needed
        io.BackendFlags |= ImGuiBackendFlags_RendererHasTextures;
        io.DeltaTime = 1.0f / 60.0f;
        ImGui::GetStyle().WindowPadding = ImVec2(0.0f, 0.0f);
        ImGui::GetStyle().WindowBorderSize = 0.0f;
    }
    ~Screen() { ImGui::DestroyContext(); }
    Screen(const Screen &) = delete;
    Screen &operator=(const Screen &) = delete;

    SDL_Renderer *renderer() const { return pRenderer_.get(); }

    //! Draws one frame, where the view fills the window. Returns the picture that the user sees.
    std::vector<uint32_t> show(MapView &view, int width, int height) {
        ImGui::GetIO().DisplaySize = ImVec2(static_cast<float>(width), static_cast<float>(height));
        ImGui::NewFrame();
        ImGui::SetNextWindowPos(ImVec2(0.0f, 0.0f));
        ImGui::SetNextWindowSize(ImGui::GetIO().DisplaySize);
        ImGui::Begin("map", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings);
        view.show();
        SDL_Texture *pTexture = nullptr;
        for (const ImDrawCmd &command : ImGui::GetWindowDrawList()->CmdBuffer) {
            // The two triangles of an image
            if (command.ElemCount == 6) pTexture = reinterpret_cast<SDL_Texture *>(command.TexRef._TexID);
        }
        ImGui::End();
        ImGui::EndFrame();

        REQUIRE(pTexture != nullptr);
        REQUIRE(pTexture->w == width);
        REQUIRE(pTexture->h == height);
        const SDL_FRect area{ 0.0f, 0.0f, static_cast<float>(width), static_cast<float>(height) };
        REQUIRE(SDL_RenderTexture(pRenderer_.get(), pTexture, &area, &area));
        REQUIRE(SDL_FlushRenderer(pRenderer_.get()));
        std::vector<uint32_t> pixels;
        for (int y = 0; y < height; ++y) {
            const auto *pRow = reinterpret_cast<const uint32_t *>(static_cast<const uint8_t *>(pSurface_->pixels) + y * pSurface_->pitch);
            pixels.insert(pixels.end(), pRow, pRow + width);
        }
        return pixels;
    }

private:
    std::unique_ptr<SDL_Surface, decltype(&SDL_DestroySurface)> pSurface_;
    std::unique_ptr<SDL_Renderer, decltype(&SDL_DestroyRenderer)> pRenderer_;
};

class MapViewFixture {
public:
    MapViewFixture() : view(screen.renderer(), commands) {
        // Under the roof of a building, and in the open
        mission.addPed(PedInstance::kPedTypeAgent, 8, 8, true);
        mission.addPed(PedInstance::kPedTypeCivilian, 7, 8);
        view.setMission(mission.get(), 1);
        view.setBrush(kRoofTile);
        view.setPlacement({ &rs_win_editor::entityTemplates(rs_win_editor::EntityKind::Vehicle).front() });
        show();
        view.centerOnTile(TilePoint(8, 8, 1));
    }

    std::vector<uint32_t> show() { return screen.show(view, width, height); }

    //! What the view must show: everything drawn again, without anything kept.
    //! Call show() before, because the size of the view only changes there.
    std::vector<uint32_t> drawAll() const {
        REQUIRE(view.viewWidth() == width);
        REQUIRE(view.viewHeight() == height);
        EditingScene copy(view);
        std::vector<uint32_t> pixels(static_cast<size_t>(width) * height);
        copy.render(pixels.data());
        copy.renderOverlays(pixels.data());
        return pixels;
    }

    void moveTo(const Point2D &p) { ImGui::GetIO().AddMousePosEvent(static_cast<float>(p.x), static_cast<float>(p.y)); }
    Point2D point(int tx, int ty, int tz) const { return view.mapPointToScreen(TilePoint(tx, ty, tz, 128, 128)); }

    int width = 400;
    int height = 300;
    SmallMission mission;
    rs_win_editor::EditorCommandStack commands;
    Screen screen;
    MapView view;
};

} // namespace

TEST_CASE_METHOD(MapViewFixture, "The map view shows each change at once", "[editor][mapview]") {
    // The mouse stays over the map, as when the user presses a key
    view.setTool(Tool::Pencil);
    moveTo(point(6, 6, 0));
    std::vector<uint32_t> previous = show();
    REQUIRE(view.hasTarget());
    REQUIRE((previous == drawAll()));

    auto checkChange = [&] {
        const std::vector<uint32_t> pixels = show();
        CHECK((pixels != previous));
        CHECK((pixels == drawAll()));
        previous = pixels;
    };

    SECTION("The mouse leaves no trail") {
        for (int tx = 7; tx < 11; ++tx) {
            moveTo(point(tx, 6, 0));
            checkChange();
        }
        // Over the hidden character
        moveTo(point(8, 8, 2));
        checkChange();
    }
    SECTION("The window has another size") {
        for (const auto &[newWidth, newHeight] : { std::pair{ 640, 480 }, std::pair{ 300, 480 }, std::pair{ 301, 200 } }) {
            width = newWidth;
            height = newHeight;
            checkChange();
        }
    }
    SECTION("A filter") {
        for (void (MapScene::*setFilter)(bool) : { &MapScene::setFilterAgents, &MapScene::setFilterCivilians, &MapScene::setFilterBuildings }) {
            (view.*setFilter)(false);
            checkChange();
        }
        view.selectAllFilters(true);
        checkChange();
    }
    SECTION("The slice view and its layer") {
        view.setActiveZ(0);
        view.setSliceView(true);
        checkChange();
        view.setActiveZ(1);
        checkChange();
    }
    SECTION("Undo and redo just after a movement of the mouse") {
        // A cell without a building
        moveTo(point(7, 6, 0));
        show();
        ImGui::GetIO().AddMouseButtonEvent(ImGuiMouseButton_Left, true);
        show();
        ImGui::GetIO().AddMouseButtonEvent(ImGuiMouseButton_Left, false);
        show();
        REQUIRE(commands.canUndo());
        moveTo(point(9, 6, 0));
        previous = show();
        view.undo();
        checkChange();
        view.redo();
        checkChange();
    }
    SECTION("Another mission") {
        // As a new mission at the same address
        mission.map().patchMap(8, 7, 1, kWallTile);
        mission.map().patchMap(8, 7, 2, kRoofTile);
        view.setMission(mission.get(), 1);
        checkChange();
    }
    SECTION("The zoom and the camera") {
        ImGui::GetIO().AddMouseWheelEvent(0.0f, 1.0f);
        checkChange();
        view.setCamera(view.camera().x + 7, view.camera().y + 3);
        checkChange();
    }
}

TEST_CASE_METHOD(MapViewFixture, "The map view does not draw the map again when only the mouse moves", "[editor][mapview]") {
    view.setTool(Tool::Pencil);
    moveTo(point(6, 6, 0));
    show();

    // The view does not know about this change, so it only appears if the map is drawn again
    mission.map().patchMap(8, 7, 1, kWallTile);
    moveTo(point(9, 6, 0));
    std::vector<uint32_t> pixels = show();
    CHECK((pixels != drawAll()));
    view.setBrush(kGroundTile);
    pixels = show();
    CHECK((pixels == drawAll()));
}

TEST_CASE_METHOD(MapViewFixture, "The map view is right after any sequence of events", "[editor][mapview]") {
    std::minstd_rand random(GENERATE(1u, 2u, 3u));
    auto pick = [&random](int count) { return static_cast<int>(random() % static_cast<unsigned>(count)); };
    constexpr void (MapScene::*kFilters[])(bool) = {
        &MapScene::setFilterBuildings, &MapScene::setFilterVehicles, &MapScene::setFilterCivilians, &MapScene::setFilterAgents
    };
    ImGuiIO &io = ImGui::GetIO();

    for (int i = 0; i < 400; ++i) {
        const int action = pick(20);
        switch (action) {
        case 0: view.setTool(static_cast<Tool>(pick(5))); break;
        case 1: view.undo(); break;
        case 2: view.redo(); break;
        case 3: view.deleteSelection(); break;
        case 4: view.moveSelection(pick(3) - 1); break;
        case 5: view.setSliceView(!view.isSliceView()); break;
        case 6: view.setActiveZ(pick(kMapHeight)); break;
        case 7: io.AddMouseWheelEvent(0.0f, pick(2) == 0 ? 1.0f : -1.0f); break;
        case 8: (view.*kFilters[pick(4)])(pick(3) != 0); break;
        case 9: view.selectAllFilters(true); break;
        case 10:
            width = 100 + pick(kMaxWidth - 100);
            height = 100 + pick(kMaxHeight - 100);
            break;
        case 11: view.centerOnTile(TilePoint(pick(kMapSize), pick(kMapSize), 0)); break;
        case 12: case 13: io.AddMouseButtonEvent(ImGuiMouseButton_Left, true); break;
        case 14: io.AddMouseButtonEvent(ImGuiMouseButton_Left, false); break;
        case 15: moveTo(point(8, 8, 2)); break;
        default: moveTo({ pick(width), pick(height) }); break;
        }
        INFO("Step " << i << ", action " << action);
        const std::vector<uint32_t> pixels = show();
        REQUIRE((pixels == drawAll()));
    }
}
