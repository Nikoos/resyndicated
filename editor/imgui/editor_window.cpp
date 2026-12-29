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

#include "editor_window.h"

#include <format>
#include <stdexcept>

#include <SDL3/SDL_error.h>
#include <SDL3/SDL_events.h>
#include <SDL3/SDL_init.h>
#include <SDL3/SDL_timer.h>

#include "imgui.h"
#include "backends/imgui_impl_sdl3.h"
#include "backends/imgui_impl_sdlrenderer3.h"

#include "rs-engine/ui/settings_dialog.h"
#include "rs-kernel/model/ped.h"
#include "rs-kernel/model/static.h"
#include "rs-kernel/model/vehicle.h"
#include "rs-kernel/model/weapon.h"
#include "rs-utils/io/file.h"
#include "rs-utils/version.h"

namespace rs_imgui_editor {

using rs_win_editor::MapScene;

namespace {

constexpr const char *kTitle = "ReSyndicated Editor - " RS_VERSION_STRING;
constexpr const char *kOpenDialog = "Open mission";
constexpr const char *kErrorDialog = "Error";
//! Dear ImGui spreads fast key presses and clicks over several frames, and fades the background of the dialogs.
//! So the window is still drawn for a while after the last event, in frames and in milliseconds.
constexpr int kFramesAfterEvent = 10;
constexpr Uint64 kTimeAfterEvent = 500;

struct Filter {
    const char *label;
    bool (MapScene::*isEnabled)() const;
    void (MapScene::*enable)(bool);
};

constexpr Filter kFilters[] = {
    { "Buildings / Structures", &MapScene::isFilterBuildings, &MapScene::setFilterBuildings },
    { "Vehicles", &MapScene::isFilterVehicles, &MapScene::setFilterVehicles },
    { "Civilians", &MapScene::isFilterCivilians, &MapScene::setFilterCivilians },
    { "Police", &MapScene::isFilterPolice, &MapScene::setFilterPolice },
    { "Guards", &MapScene::isFilterGuards, &MapScene::setFilterGuards },
    { "Criminals", &MapScene::isFilterCriminals, &MapScene::setFilterCriminals },
    { "Agents", &MapScene::isFilterAgents, &MapScene::setFilterAgents },
    { "Weapon Drops", &MapScene::isFilterWeapons, &MapScene::setFilterWeapons },
};

//! Shows text as it is: it must never be used as a format string
void showText(const std::string &text) {
    ImGui::TextUnformatted(text.data(), text.data() + text.size());
}

const char *describePed(const rs_knl::PedInstance &ped) {
    switch (ped.type()) {
    case rs_knl::PedInstance::kPedTypeCivilian: return "Civilian";
    case rs_knl::PedInstance::kPedTypeAgent:    return ped.isOurAgent() ? "Player agent" : "Enemy agent";
    case rs_knl::PedInstance::kPedTypePolice:   return "Police officer";
    case rs_knl::PedInstance::kPedTypeGuard:    return "Guard";
    case rs_knl::PedInstance::kPedTypeCriminal: return "Criminal";
    }
    return "Character";
}

bool isKeyPressed(ImGuiKeyChord chord) {
    return ImGui::Shortcut(chord, ImGuiInputFlags_RouteGlobal);
}

} // namespace

EditorWindow::EditorWindow(MissionSession &session) : session_(session) {
    if (!SDL_Init(SDL_INIT_VIDEO)) {
        throw std::runtime_error(SDL_GetError());
    }
    pWindow_.reset(SDL_CreateWindow(kTitle, 1280, 800, SDL_WINDOW_RESIZABLE | SDL_WINDOW_HIGH_PIXEL_DENSITY));
    if (!pWindow_) {
        throw std::runtime_error(SDL_GetError());
    }
    pRenderer_.reset(SDL_CreateRenderer(pWindow_.get(), nullptr));
    if (!pRenderer_) {
        throw std::runtime_error(SDL_GetError());
    }
    SDL_SetRenderVSync(pRenderer_.get(), 1);

    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    // Do not write imgui.ini in the current folder
    ImGui::GetIO().IniFilename = nullptr;
    ImGui::StyleColorsDark();

    // The desktop scale, without the part that SDL already applies to the window
    const float scale = SDL_GetWindowDisplayScale(pWindow_.get()) / SDL_GetWindowPixelDensity(pWindow_.get());
    if (scale > 0.0f) {
        ImGui::GetStyle().ScaleAllSizes(scale);
        ImGui::GetStyle().FontScaleDpi = scale;
    }
    ImGui_ImplSDL3_InitForSDLRenderer(pWindow_.get(), pRenderer_.get());
    ImGui_ImplSDLRenderer3_Init(pRenderer_.get());

    pMapView_ = std::make_unique<MapView>(pRenderer_.get());
    missionIds_ = session_.availableMissions();
}

EditorWindow::~EditorWindow() {
    ImGui_ImplSDLRenderer3_Shutdown();
    ImGui_ImplSDL3_Shutdown();
    ImGui::DestroyContext();
}

void EditorWindow::openMission(int missionId) {
    updateMission(session_.openMission(missionId, error_));
}

void EditorWindow::updateMission(bool hasChanged) {
    // When nothing changed, keep the position and the filters of the view
    if (hasChanged || !session_.mission()) {
        pMapView_->setMission(session_.mission(), session_.missionId());
    }
}

void EditorWindow::closeMission() {
    pMapView_->setMission(nullptr, 0);
    session_.closeMission();
}

void EditorWindow::chooseDataFolder() {
    std::string folder;
    if (!rs_eng::showGameDataSetup(rs_utl::File::getOriginalDataFolder().string(), folder)) {
        return;
    }
    const bool isLoaded = session_.loadData(folder, error_);
    if (isLoaded) {
        rs_eng::saveOriginalDataDirToResyndConf(folder);
    }
    updateMission(isLoaded);
    missionIds_ = session_.availableMissions();
}

void EditorWindow::changeLayer(int delta) {
    if (session_.mission()) {
        pMapView_->setActiveZ(pMapView_->activeZ() + delta);
    }
}

void EditorWindow::run() {
    int framesToDraw = kFramesAfterEvent;
    Uint64 lastEventTime = SDL_GetTicks();
    while (isRunning_) {
        // Nothing moves on the map, so sleep until something happens
        const bool isIdle = framesToDraw <= 0 && SDL_GetTicks() - lastEventTime > kTimeAfterEvent;
        if (processEvents(isIdle)) {
            framesToDraw = kFramesAfterEvent;
            lastEventTime = SDL_GetTicks();
        }
        // The folder dialog has its own event loop, so it can not be opened while drawing
        if (mustChooseDataFolder_) {
            mustChooseDataFolder_ = false;
            chooseDataFolder();
        }
        drawFrame();
        if (framesToDraw > 0) --framesToDraw;
    }
}

bool EditorWindow::processEvents(bool wait) {
    SDL_Event event;
    bool hasEvent = wait ? SDL_WaitEvent(&event) : SDL_PollEvent(&event);
    const bool hadEvents = hasEvent;
    while (hasEvent) {
        ImGui_ImplSDL3_ProcessEvent(&event);
        if (event.type == SDL_EVENT_QUIT) {
            isRunning_ = false;
        }
        hasEvent = SDL_PollEvent(&event);
    }
    return hadEvents;
}

void EditorWindow::drawFrame() {
    ImGui_ImplSDLRenderer3_NewFrame();
    ImGui_ImplSDL3_NewFrame();
    ImGui::NewFrame();

    if (!ImGui::IsPopupOpen(nullptr, ImGuiPopupFlags_AnyPopup)) {
        handleShortcuts();
    }
    showMenuBar();
    showLayout();
    showOpenDialog();
    showErrorDialog();

    ImGui::Render();
    const ImVec2 scale = ImGui::GetIO().DisplayFramebufferScale;
    SDL_SetRenderScale(pRenderer_.get(), scale.x, scale.y);
    SDL_SetRenderDrawColor(pRenderer_.get(), 0, 0, 0, SDL_ALPHA_OPAQUE);
    SDL_RenderClear(pRenderer_.get());
    ImGui_ImplSDLRenderer3_RenderDrawData(ImGui::GetDrawData(), pRenderer_.get());
    SDL_RenderPresent(pRenderer_.get());
}

void EditorWindow::handleShortcuts() {
    // Same keys as the Win32 editor
    if (isKeyPressed(ImGuiMod_Ctrl | ImGuiKey_O)) mustShowOpenDialog_ = true;
    if (isKeyPressed(ImGuiMod_Ctrl | ImGuiKey_W)) closeMission();
    if (isKeyPressed(ImGuiMod_Ctrl | ImGuiKey_Comma)) mustChooseDataFolder_ = true;
    if (isKeyPressed(ImGuiMod_Ctrl | ImGuiKey_Q)) isRunning_ = false;

    if (isKeyPressed(ImGuiKey_PageUp) || isKeyPressed(ImGuiKey_RightBracket)) changeLayer(1);
    if (isKeyPressed(ImGuiKey_PageDown) || isKeyPressed(ImGuiKey_LeftBracket)) changeLayer(-1);
    if (isKeyPressed(ImGuiKey_Z)) pMapView_->setSliceView(!pMapView_->isSliceView());
    if (isKeyPressed(ImGuiKey_Home)) pMapView_->centerOnSquadSpawn();
    if (isKeyPressed(ImGuiKey_Escape)) pMapView_->setSelectedEntity(nullptr);

    if (isKeyPressed(ImGuiKey_Equal) || isKeyPressed(ImGuiKey_KeypadAdd)) pMapView_->zoomIn();
    if (isKeyPressed(ImGuiKey_Minus) || isKeyPressed(ImGuiKey_KeypadSubtract)) pMapView_->zoomOut();
    if (isKeyPressed(ImGuiKey_1)) pMapView_->setZoom(1.0f);
    if (isKeyPressed(ImGuiKey_2)) pMapView_->setZoom(1.5f);
    if (isKeyPressed(ImGuiKey_3)) pMapView_->setZoom(2.0f);
}

void EditorWindow::showMenuBar() {
    if (!ImGui::BeginMainMenuBar()) return;
    const bool hasMission = session_.mission() != nullptr;

    if (ImGui::BeginMenu("File")) {
        if (ImGui::MenuItem("Open Mission...", "Ctrl+O", false, session_.isDataLoaded())) mustShowOpenDialog_ = true;
        if (ImGui::MenuItem("Close Mission", "Ctrl+W", false, hasMission)) closeMission();
        ImGui::Separator();
        if (ImGui::MenuItem("Data Folder...", "Ctrl+,")) mustChooseDataFolder_ = true;
        ImGui::Separator();
        if (ImGui::MenuItem("Quit", "Ctrl+Q")) isRunning_ = false;
        ImGui::EndMenu();
    }
    if (ImGui::BeginMenu("View", hasMission)) {
        if (ImGui::MenuItem("Zoom In", "+")) pMapView_->zoomIn();
        if (ImGui::MenuItem("Zoom Out", "-")) pMapView_->zoomOut();
        if (ImGui::MenuItem("Zoom 100%", "1")) pMapView_->setZoom(1.0f);
        if (ImGui::MenuItem("Center on Player's Agents", "Home")) pMapView_->centerOnSquadSpawn();
        ImGui::Separator();
        if (ImGui::MenuItem("Layer Up", "PgUp / ]")) changeLayer(1);
        if (ImGui::MenuItem("Layer Down", "PgDn / [")) changeLayer(-1);
        if (ImGui::MenuItem("Slice View", "Z", pMapView_->isSliceView())) {
            pMapView_->setSliceView(!pMapView_->isSliceView());
        }
        ImGui::Separator();
        if (ImGui::BeginMenu("Filters")) {
            for (const Filter &filter : kFilters) {
                const bool isEnabled = (*pMapView_.*filter.isEnabled)();
                if (ImGui::MenuItem(filter.label, nullptr, isEnabled)) {
                    (*pMapView_.*filter.enable)(!isEnabled);
                }
            }
            ImGui::Separator();
            if (ImGui::MenuItem("Select All")) pMapView_->selectAllFilters(true);
            if (ImGui::MenuItem("Clear All")) pMapView_->selectAllFilters(false);
            ImGui::EndMenu();
        }
        ImGui::EndMenu();
    }
    ImGui::EndMainMenuBar();
}

void EditorWindow::showLayout() {
    const ImGuiViewport *pViewport = ImGui::GetMainViewport();
    ImGui::SetNextWindowPos(pViewport->WorkPos);
    ImGui::SetNextWindowSize(pViewport->WorkSize);
    ImGui::Begin("layout", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove |
                                        ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoBringToFrontOnFocus);

    const float statusHeight = ImGui::GetFrameHeightWithSpacing();
    const float panelWidth = ImGui::GetFontSize() * 18.0f;
    const float spacing = ImGui::GetStyle().ItemSpacing.x;

    if (ImGui::BeginChild("map", ImVec2(-(panelWidth + spacing), -statusHeight), ImGuiChildFlags_None,
                          ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse)) {
        if (session_.mission()) {
            pMapView_->show();
        } else {
            showText(session_.isDataLoaded() ? "Use File > Open Mission (Ctrl+O) to begin."
                                             : "Use File > Data Folder (Ctrl+,) to choose the original game data.");
        }
    }
    ImGui::EndChild();
    ImGui::SameLine();
    if (ImGui::BeginChild("information", ImVec2(0.0f, -statusHeight), ImGuiChildFlags_Borders)) {
        showInformation();
    }
    ImGui::EndChild();

    showStatusBar();
    ImGui::End();
}

void EditorWindow::showInformation() {
    rs_knl::Mission *pMission = session_.mission();
    if (!pMission) return;

    ImGui::SeparatorText("Mission");
    showText(std::format("Mission: {}", session_.missionId()));
    showText(std::format("Map: {}", pMission->map()->id()));
    showText(std::format("Characters: {}", pMission->numPeds()));
    showText(std::format("Vehicles: {}", pMission->numVehicles()));
    showText(std::format("Static objects: {}", pMission->numStatics()));
    showText(std::format("Weapon drops: {}", pMission->numWeaponsOnGround()));
    showText(std::format("Objectives: {}", pMission->numObjectives()));

    ImGui::SeparatorText("Selection");
    showSelectedEntity();
}

void EditorWindow::showSelectedEntity() {
    rs_knl::ShootableMapObject *pEntity = pMapView_->selectedEntity();
    if (!pEntity) {
        ImGui::TextDisabled("Click an entity on the map");
        return;
    }

    if (auto *pPed = dynamic_cast<rs_knl::PedInstance *>(pEntity)) {
        showText(std::format("{} #{}", describePed(*pPed), pPed->id()));
        for (size_t i = 0; i < pPed->numWeapons(); ++i) {
            ImGui::Bullet();
            showText(pPed->weapon(i)->name());
        }
    } else if (dynamic_cast<rs_knl::Vehicle *>(pEntity)) {
        showText(std::format("Vehicle #{}", pEntity->id()));
    } else if (auto *pWeapon = dynamic_cast<rs_knl::WeaponInstance *>(pEntity)) {
        showText(std::format("Weapon: {}", pWeapon->name()));
    } else {
        showText(std::format("Static object #{}", pEntity->id()));
    }
    showText(std::format("Tile: {}, {}, {}", pEntity->tileX(), pEntity->tileY(), pEntity->tileZ()));
    showText(std::format("Health: {} / {}", pEntity->health(), pEntity->startHealth()));
    if (ImGui::Button("Center")) pMapView_->centerOnEntity(pEntity);
}

void EditorWindow::showStatusBar() {
    if (!session_.mission()) return;

    std::string text = std::format("Layer {}{}   Zoom {:.0f}%", pMapView_->activeZ(),
                                   pMapView_->isSliceView() ? " (slice)" : "", pMapView_->zoom() * 100.0f);
    if (pMapView_->isTileHovered()) {
        const rs_knl::TilePoint &tile = pMapView_->hoveredTile();
        text += std::format("   TX:{:02} TY:{:02} TZ:{:02}", tile.tx, tile.ty, tile.tz);
    }
    ImGui::AlignTextToFramePadding();
    showText(text);
}

void EditorWindow::showOpenDialog() {
    if (mustShowOpenDialog_) {
        mustShowOpenDialog_ = false;
        ImGui::OpenPopup(kOpenDialog);
    }
    ImGui::SetNextWindowPos(ImGui::GetMainViewport()->GetCenter(), ImGuiCond_Appearing, ImVec2(0.5f, 0.5f));
    if (!ImGui::BeginPopupModal(kOpenDialog, nullptr, ImGuiWindowFlags_AlwaysAutoResize)) return;

    int chosenId = 0;
    if (ImGui::BeginChild("missions", ImVec2(ImGui::GetFontSize() * 16.0f, ImGui::GetFontSize() * 20.0f),
                          ImGuiChildFlags_Borders)) {
        for (int id : missionIds_) {
            const std::string label = std::format("Mission {:02}", id);
            if (ImGui::Selectable(label.c_str(), id == session_.missionId())) chosenId = id;
        }
    }
    ImGui::EndChild();

    if (ImGui::Button("Cancel") || ImGui::IsKeyPressed(ImGuiKey_Escape) || chosenId != 0) {
        ImGui::CloseCurrentPopup();
    }
    ImGui::EndPopup();

    if (chosenId != 0) openMission(chosenId);
}

void EditorWindow::showErrorDialog() {
    if (!error_.empty() && !ImGui::IsPopupOpen(kErrorDialog)) {
        ImGui::OpenPopup(kErrorDialog);
    }
    ImGui::SetNextWindowPos(ImGui::GetMainViewport()->GetCenter(), ImGuiCond_Appearing, ImVec2(0.5f, 0.5f));
    if (!ImGui::BeginPopupModal(kErrorDialog, nullptr, ImGuiWindowFlags_AlwaysAutoResize)) return;

    showText(error_);
    if (ImGui::Button("OK") || ImGui::IsKeyPressed(ImGuiKey_Escape)) {
        error_.clear();
        ImGui::CloseCurrentPopup();
    }
    ImGui::EndPopup();
}

} // namespace rs_imgui_editor
