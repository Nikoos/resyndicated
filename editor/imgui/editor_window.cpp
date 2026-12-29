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

#include <algorithm>
#include <format>
#include <stdexcept>
#include <utility>

#include <SDL3/SDL_error.h>
#include <SDL3/SDL_events.h>
#include <SDL3/SDL_init.h>
#include <SDL3/SDL_timer.h>

#include "imgui.h"
#include "backends/imgui_impl_sdl3.h"
#include "backends/imgui_impl_sdlrenderer3.h"
#include "misc/cpp/imgui_stdlib.h"

#include "sprite_rasterizer.h"
#include "tile_rasterizer.h"
#include "rs-engine/ui/settings_dialog.h"
#include "rs-kernel/model/ped.h"
#include "rs-kernel/model/static.h"
#include "rs-kernel/model/vehicle.h"
#include "rs-kernel/model/weapon.h"
#include "rs-utils/io/file.h"
#include "rs-utils/version.h"

namespace rs_imgui_editor {

using rs_win_editor::EntityKind;
using rs_win_editor::EntityPlacement;
using rs_win_editor::EntityTemplate;
using rs_win_editor::MapScene;
using rs_win_editor::OrientationChoice;
using rs_win_editor::SpriteRasterizer;
using rs_win_editor::TileCategory;
using rs_win_editor::TileRasterizer;
using rs_win_editor::ValidationReport;
using rs_win_editor::ValidationSeverity;

namespace {

constexpr const char *kTitle = "ReSyndicated Editor - " RS_VERSION_STRING;
constexpr const char *kOpenDialog = "Open mission";
constexpr const char *kSaveDialog = "Save mission";
constexpr const char *kPlaytestDialog = "Test mission";
constexpr const char *kUnsavedDialog = "Unsaved changes";
constexpr const char *kErrorDialog = "Error";
//! Dear ImGui spreads fast key presses and clicks over several frames, and fades the background of the dialogs.
//! So the window is still drawn for a while after the last event, in frames and in milliseconds.
constexpr int kFramesAfterEvent = 10;
constexpr Uint64 kTimeAfterEvent = 500;
//! Time between two checks that the game still runs, in milliseconds
constexpr Sint32 kPlaytestCheckTime = 250;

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

//! Size of the pictures of the entities, in pixels
constexpr int kThumbnailWidth = 64;
constexpr int kThumbnailHeight = 48;

struct ToolButton {
    Tool tool;
    const char *label;
    const char *help;
};

constexpr ToolButton kTools[] = {
    { Tool::SelectEntity, "Entity (V)", "Click to select, drag to move" },
    { Tool::SelectTile, "Tile (T)", "Click to select, drag to move, hold Ctrl to copy" },
    { Tool::Pencil, "Pencil (P)", "Click or drag to paint tiles" },
    { Tool::BoxFill, "Box Fill (B)", "Drag to fill a rectangle of tiles" },
    { Tool::Place, "Place (E)", "Click to add the entity chosen in the palette" },
};

//! In the order of TileCategory
constexpr const char *kTileCategories[] = {
    "All Tiles", "Ground (Floors)", "Roads & Crossings", "Walls & Barriers", "Roofs", "Stairs & Slopes",
    "Specials (Rails / Empty)"
};

//! In the order of EntityKind
constexpr const char *kEntityKinds[] = { "Characters", "Vehicles", "Static objects", "Weapons" };

//! The first one is the player
constexpr const char *kFactions[] = {
    "Player", "1 - Blue", "2 - Orange", "3 - Yellow A", "4 - Yellow B", "5 - Purple", "6 - Grey", "7 - Cyan"
};

constexpr ImVec4 kErrorColor(1.0f, 0.4f, 0.4f, 1.0f);
constexpr ImVec4 kWarningColor(1.0f, 0.8f, 0.3f, 1.0f);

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

//! For the commands which are often used several times in a row
bool isKeyRepeated(ImGuiKeyChord chord) {
    return ImGui::Shortcut(chord, ImGuiInputFlags_RouteGlobal | ImGuiInputFlags_Repeat);
}

void showColoredText(const ImVec4 &color, const std::string &text) {
    ImGui::PushStyleColor(ImGuiCol_Text, color);
    ImGui::PushTextWrapPos(0.0f);
    showText(text);
    ImGui::PopTextWrapPos();
    ImGui::PopStyleColor();
}

//! Lists the mistakes. Returns the one that the user clicked, or null.
const rs_win_editor::ValidationIssue *showIssues(const ValidationReport &report) {
    const rs_win_editor::ValidationIssue *pClicked = nullptr;
    for (size_t i = 0; i < report.issues.size(); ++i) {
        const auto &issue = report.issues[i];
        const bool isError = issue.severity == ValidationSeverity::Error;
        ImGui::PushID(static_cast<int>(i));
        const ImVec2 position = ImGui::GetCursorPos();
        const std::string text = std::format("{}: {}: {}", isError ? "Error" : "Warning", issue.entityDesc, issue.message);
        const float height = ImGui::CalcTextSize(text.c_str(), nullptr, false, ImGui::GetContentRegionAvail().x).y;
        if (ImGui::Selectable("##issue", false, ImGuiSelectableFlags_None, ImVec2(0.0f, height))) pClicked = &issue;
        ImGui::SetCursorPos(position);
        showColoredText(isError ? kErrorColor : kWarningColor, text);
        ImGui::PopID();
    }
    return pClicked;
}

//! Lays out the images of a palette in rows
class PaletteGrid {
public:
    PaletteGrid() {
        const ImGuiStyle &style = ImGui::GetStyle();
        const float step = size_.x + 2.0f * style.FramePadding.x + style.ItemSpacing.x;
        columns_ = std::max(static_cast<int>((ImGui::GetContentRegionAvail().x + style.ItemSpacing.x) / step), 1);
    }

    //! Returns true if the user clicked the image
    bool add(SDL_Texture *pTexture, const std::string &label, bool isSelected) {
        if (count_ % columns_ != 0) ImGui::SameLine();
        ImGui::PushID(count_++);
        if (isSelected) ImGui::PushStyleColor(ImGuiCol_Button, ImGui::GetStyleColorVec4(ImGuiCol_CheckMark));
        const bool isClicked = ImGui::ImageButton("image", reinterpret_cast<ImTextureID>(pTexture), size_);
        if (isSelected) ImGui::PopStyleColor();
        ImGui::SetItemTooltip("%s", label.c_str());
        ImGui::PopID();
        return isClicked;
    }

private:
    const ImVec2 size_{ ImGui::GetFontSize() * 3.6f, ImGui::GetFontSize() * 2.7f };
    int columns_ = 1;
    int count_ = 0;
};

//! Shows a dialog. While canOpen is false, it waits for another one to be closed.
bool beginDialog(const char *name, bool &mustOpen, bool canOpen) {
    if (mustOpen && canOpen) {
        mustOpen = false;
        ImGui::OpenPopup(name);
    }
    ImGui::SetNextWindowPos(ImGui::GetMainViewport()->GetCenter(), ImGuiCond_Always, ImVec2(0.5f, 0.5f));
    return ImGui::BeginPopupModal(name, nullptr, ImGuiWindowFlags_AlwaysAutoResize);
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

    pMapView_ = std::make_unique<MapView>(pRenderer_.get(), session_.commands());
    missionIds_ = session_.availableMissions();
}

EditorWindow::~EditorWindow() {
    ImGui_ImplSDLRenderer3_Shutdown();
    ImGui_ImplSDL3_Shutdown();
    ImGui::DestroyContext();
}

void EditorWindow::leaveMission(std::function<void()> action) {
    pMapView_->cancel();
    if (session_.isModified()) {
        nextAction_ = std::move(action);
        mustShowUnsavedDialog_ = true;
    } else {
        readyAction_ = std::move(action);
    }
}

void EditorWindow::openMission(int missionId) {
    leaveMission([this, missionId]() { loadMission(missionId); });
}

void EditorWindow::loadMission(int missionId) {
    updateMission(session_.openMission(missionId, error_));
}

void EditorWindow::updateMission(bool hasChanged) {
    // When nothing changed, keep the position and the filters of the view
    if (hasChanged || !session_.mission()) {
        pMapView_->setMission(session_.mission(), session_.missionId());
        clearPaletteTextures();
        hasAmericanRevolt_ = rs_utl::File::hasAmericanRevoltData();
        report_ = {};
        isValidationOpen_ = false;
    }
}

void EditorWindow::closeMission() {
    session_.closeMission();
    updateMission(true);
}

SaveTarget EditorWindow::SaveForm::target() const {
    return { std::filesystem::path(folder), missionId, mapId };
}

void EditorWindow::startSaving(bool isSaveAs) {
    pMapView_->cancel();
    nextAction_ = nullptr;
    if (!session_.mission()) return;

    const SaveTarget target = session_.currentTarget();
    saveForm_ = { isSaveAs, target.folder.string(), target.missionId, target.mapId, session_.planSave(target), session_.validate() };
    mustShowSaveDialog_ = true;
}

void EditorWindow::save() {
    if (session_.save(saveForm_.target(), error_)) {
        missionIds_ = session_.availableMissions();
        readyAction_ = std::move(nextAction_);
    }
    nextAction_ = nullptr;
}

void EditorWindow::preparePlaytest() {
    pMapView_->cancel();
    if (!session_.mission()) return;

    playtestReport_ = session_.validate();
    if (playtest_.isRunning() || !playtestReport_.hasIssues()) {
        startPlaytest();
    } else {
        mustShowPlaytestDialog_ = true;
    }
}

void EditorWindow::startPlaytest() {
    playtest_.start(session_, error_);
}

void EditorWindow::updateTitle() {
    std::string title = kTitle;
    if (session_.mission()) {
        title = std::format("{}Mission {} - {}", session_.isModified() ? "* " : "", session_.missionId(), kTitle);
    }
    if (title != title_) {
        title_ = std::move(title);
        SDL_SetWindowTitle(pWindow_.get(), title_.c_str());
    }
}

void EditorWindow::clearPaletteTextures() {
    for (TexturePtr &pTexture : tileTextures_) pTexture.reset();
    entityTextures_.clear();
}

EditorWindow::TexturePtr EditorWindow::createTexture(const rs_win_editor::Bitmap &image) {
    TexturePtr pTexture(SDL_CreateTexture(pRenderer_.get(), SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_STATIC, image.width, image.height));
    if (pTexture) {
        SDL_UpdateTexture(pTexture.get(), nullptr, image.pixels.data(), image.width * static_cast<int>(sizeof(uint32_t)));
    }
    return pTexture;
}

SDL_Texture *EditorWindow::tileTexture(uint8_t tileId) {
    TexturePtr &pTexture = tileTextures_[tileId];
    if (!pTexture) pTexture = createTexture(TileRasterizer::instance().createThumbnail(tileId));
    return pTexture.get();
}

SDL_Texture *EditorWindow::entityTexture(const EntityTemplate &entity) {
    TexturePtr &pTexture = entityTextures_[&entity];
    if (!pTexture) {
        pTexture = createTexture(SpriteRasterizer::instance().createThumbnail(entity.baseAnim, 0, kThumbnailWidth, kThumbnailHeight));
    }
    return pTexture.get();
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

void EditorWindow::quit() {
    leaveMission([this]() { isRunning_ = false; });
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
        const bool hasEvent = processEvents(isIdle);
        if (playtest_.update(error_) || hasEvent) {
            framesToDraw = kFramesAfterEvent;
            lastEventTime = SDL_GetTicks();
        }
        if (readyAction_) std::exchange(readyAction_, nullptr)();
        drawFrame();
        if (framesToDraw > 0) --framesToDraw;
    }
}

bool EditorWindow::processEvents(bool wait) {
    SDL_Event event;
    bool hasEvent = false;
    if (!wait) {
        hasEvent = SDL_PollEvent(&event);
    } else if (playtest_.isRunning()) {
        // The end of the game is not an event
        hasEvent = SDL_WaitEventTimeout(&event, kPlaytestCheckTime);
    } else {
        hasEvent = SDL_WaitEvent(&event);
    }
    const bool hadEvents = hasEvent;
    while (hasEvent) {
        ImGui_ImplSDL3_ProcessEvent(&event);
        if (event.type == SDL_EVENT_QUIT) {
            quit();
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
    showValidation();
    showOpenDialog();
    showUnsavedDialog();
    showSaveDialog();
    showPlaytestDialog();
    showErrorDialog();
    updateTitle();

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
    if (isKeyPressed(ImGuiMod_Ctrl | ImGuiKey_W)) leaveMission([this]() { closeMission(); });
    if (isKeyPressed(ImGuiMod_Ctrl | ImGuiKey_S)) startSaving(false);
    if (isKeyPressed(ImGuiMod_Ctrl | ImGuiKey_Comma)) leaveMission([this]() { chooseDataFolder(); });
    if (isKeyPressed(ImGuiMod_Ctrl | ImGuiKey_Q)) quit();
    if (isKeyPressed(ImGuiKey_F5)) preparePlaytest();

    if (isKeyRepeated(ImGuiMod_Ctrl | ImGuiKey_Z)) pMapView_->undo();
    if (isKeyRepeated(ImGuiMod_Ctrl | ImGuiKey_Y)) pMapView_->redo();
    if (isKeyPressed(ImGuiKey_Delete)) pMapView_->deleteSelection();
    if (isKeyPressed(ImGuiKey_V)) pMapView_->setTool(Tool::SelectEntity);
    if (isKeyPressed(ImGuiKey_T)) pMapView_->setTool(Tool::SelectTile);
    if (isKeyPressed(ImGuiKey_P)) pMapView_->setTool(Tool::Pencil);
    if (isKeyPressed(ImGuiKey_B)) pMapView_->setTool(Tool::BoxFill);
    if (isKeyPressed(ImGuiKey_E)) pMapView_->setTool(Tool::Place);
    if (isKeyPressed(ImGuiMod_Shift | ImGuiKey_PageUp) || isKeyPressed(ImGuiMod_Shift | ImGuiKey_RightBracket)) {
        pMapView_->moveSelection(1);
    }
    if (isKeyPressed(ImGuiMod_Shift | ImGuiKey_PageDown) || isKeyPressed(ImGuiMod_Shift | ImGuiKey_LeftBracket)) {
        pMapView_->moveSelection(-1);
    }
    if (isKeyPressed(ImGuiMod_Alt | ImGuiKey_L)) pMapView_->setLayerAutomatic(!pMapView_->isLayerAutomatic());

    if (isKeyPressed(ImGuiKey_PageUp) || isKeyPressed(ImGuiKey_RightBracket)) changeLayer(1);
    if (isKeyPressed(ImGuiKey_PageDown) || isKeyPressed(ImGuiKey_LeftBracket)) changeLayer(-1);
    if (isKeyPressed(ImGuiKey_Z)) pMapView_->setSliceView(!pMapView_->isSliceView());
    if (isKeyPressed(ImGuiKey_Home)) pMapView_->centerOnSquadSpawn();
    if (isKeyPressed(ImGuiKey_Escape)) pMapView_->clearSelection();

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
        if (ImGui::MenuItem("Close Mission", "Ctrl+W", false, hasMission)) leaveMission([this]() { closeMission(); });
        if (ImGui::MenuItem("Save Mission...", "Ctrl+S", false, hasMission)) startSaving(false);
        if (ImGui::MenuItem("Save As...", nullptr, false, hasMission)) startSaving(true);
        ImGui::Separator();
        if (ImGui::MenuItem("Data Folder...", "Ctrl+,")) leaveMission([this]() { chooseDataFolder(); });
        ImGui::Separator();
        if (ImGui::MenuItem("Quit", "Ctrl+Q")) quit();
        ImGui::EndMenu();
    }
    if (ImGui::BeginMenu("Edit", hasMission)) {
        const auto &commands = session_.commands();
        const std::string undoLabel = std::format("Undo {}###undo", commands.getUndoDescription());
        const std::string redoLabel = std::format("Redo {}###redo", commands.getRedoDescription());
        if (ImGui::MenuItem(undoLabel.c_str(), "Ctrl+Z", false, commands.canUndo())) pMapView_->undo();
        if (ImGui::MenuItem(redoLabel.c_str(), "Ctrl+Y", false, commands.canRedo())) pMapView_->redo();
        ImGui::Separator();
        const bool hasSelection = pMapView_->hasSelection();
        if (ImGui::MenuItem("Delete", "Del", false, hasSelection)) pMapView_->deleteSelection();
        if (ImGui::MenuItem("Raise", "Shift+PgUp", false, hasSelection)) pMapView_->moveSelection(1);
        if (ImGui::MenuItem("Lower", "Shift+PgDn", false, hasSelection)) pMapView_->moveSelection(-1);
        if (ImGui::MenuItem("Deselect", "Esc", false, hasSelection)) pMapView_->clearSelection();
        ImGui::EndMenu();
    }
    if (ImGui::BeginMenu("Mission", hasMission)) {
        if (ImGui::MenuItem("Validate Mission")) {
            report_ = session_.validate();
            isValidationOpen_ = true;
        }
        if (ImGui::MenuItem("Test in the Game...", "F5", false, !playtest_.isRunning())) preparePlaytest();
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
        if (ImGui::MenuItem("Automatic Layer", "Alt+L", pMapView_->isLayerAutomatic())) {
            pMapView_->setLayerAutomatic(!pMapView_->isLayerAutomatic());
        }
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
            if (std::string problem = pMapView_->takeProblem(); !problem.empty()) error_ = std::move(problem);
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

    showTools();
    if (pMapView_->tool() == Tool::Place) {
        showEntityPalette();
        return;
    }
    if (pMapView_->tool() != Tool::SelectEntity) {
        showTilePalette();
        return;
    }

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

void EditorWindow::showTools() {
    ImGui::SeparatorText("Tools");
    int column = 0;
    for (const ToolButton &button : kTools) {
        if (column++ % 2 != 0) ImGui::SameLine(ImGui::GetContentRegionAvail().x / 2.0f);
        if (ImGui::RadioButton(button.label, pMapView_->tool() == button.tool)) pMapView_->setTool(button.tool);
        ImGui::SetItemTooltip("%s", button.help);
    }
}

void EditorWindow::showTilePalette() {
    TileRasterizer &tiles = TileRasterizer::instance();
    ImGui::SeparatorText("Tiles");
    if (pMapView_->hasSelectedTile()) {
        const rs_knl::TilePoint &tile = pMapView_->selectedTile();
        showText(std::format("Selected: {}, {}, {}", tile.tx, tile.ty, tile.tz));
    }
    const uint8_t brush = pMapView_->brush();
    showText(std::format("Tile #{:03}: {}{}", brush, tiles.getTileTypeName(tiles.getTile(brush).type),
                         tiles.isTileWalkableSurface(brush) ? ", walkable" : ""));

    ImGui::SetNextItemWidth(-FLT_MIN);
    ImGui::Combo("##category", &tileCategory_, kTileCategories, IM_ARRAYSIZE(kTileCategories));
    if (!ImGui::BeginChild("tiles")) {
        ImGui::EndChild();
        return;
    }

    const std::vector<uint8_t> ids = tiles.getTilesForCategory(static_cast<TileCategory>(tileCategory_));
    PaletteGrid grid;
    for (const uint8_t id : ids) {
        const std::string label = std::format("#{:03} {}", id, tiles.getTileTypeName(tiles.getTile(id).type));
        if (grid.add(tileTexture(id), label, id == brush)) {
            // Choosing a tile means that it is about to be painted
            if (!pMapView_->isPaintingTool()) pMapView_->setTool(Tool::Pencil);
            pMapView_->setBrush(id);
        }
    }
    ImGui::EndChild();
}

void EditorWindow::showEntityPalette() {
    EntityPlacement placement = pMapView_->placement();
    ImGui::SeparatorText("New entity");
    if (placement.pTemplate) {
        showText(placement.pTemplate->name);
        if (showPlacementOptions(placement)) pMapView_->setPlacement(placement);
    } else {
        ImGui::TextDisabled("Choose what to place");
    }

    ImGui::SeparatorText("Entities");
    ImGui::SetNextItemWidth(-FLT_MIN);
    ImGui::Combo("##kind", &entityKind_, kEntityKinds, IM_ARRAYSIZE(kEntityKinds));
    if (ImGui::BeginChild("entities")) {
        const auto kind = static_cast<EntityKind>(entityKind_);
        PaletteGrid grid;
        for (const EntityTemplate &entity : rs_win_editor::entityTemplates(kind)) {
            if (kind == EntityKind::Weapon && !hasAmericanRevolt_ &&
                rs_knl::Weapon::isAmericanRevoltOnly(static_cast<rs_knl::Weapon::WeaponType>(entity.typeId))) {
                continue;
            }
            if (grid.add(entityTexture(entity), entity.name, &entity == placement.pTemplate)) {
                placement.pTemplate = &entity;
                // The directions are not the same for all entities
                placement.orientation = 0;
                pMapView_->setPlacement(placement);
            }
        }
    }
    ImGui::EndChild();
}

bool EditorWindow::showPlacementOptions(EntityPlacement &placement) {
    const EntityTemplate &entity = *placement.pTemplate;
    bool hasChanged = false;

    const std::vector<OrientationChoice> orientations = rs_win_editor::placementOrientations(entity);
    if (!orientations.empty()) {
        const auto it = std::find_if(orientations.begin(), orientations.end(),
                                     [&](const OrientationChoice &choice) { return choice.value == placement.orientation; });
        if (ImGui::BeginCombo("Facing", it != orientations.end() ? it->label : "")) {
            for (const OrientationChoice &choice : orientations) {
                if (ImGui::Selectable(choice.label, choice.value == placement.orientation)) {
                    placement.orientation = choice.value;
                    hasChanged = true;
                }
            }
            ImGui::EndCombo();
        }
    }
    if (rs_win_editor::isAgent(entity)) {
        int owner = placement.isPlayerAgent ? 0 : placement.factionId;
        if (ImGui::Combo("Faction", &owner, kFactions, IM_ARRAYSIZE(kFactions))) {
            placement.isPlayerAgent = owner == 0;
            if (owner != 0) placement.factionId = owner;
            hasChanged = true;
        }
    }
    if (rs_win_editor::canHaveDriver(entity) &&
        ImGui::BeginCombo("Driver", placement.pDriver ? placement.pDriver->name : "None")) {
        if (ImGui::Selectable("None", !placement.pDriver)) {
            placement.pDriver = nullptr;
            hasChanged = true;
        }
        for (const EntityTemplate &driver : rs_win_editor::entityTemplates(EntityKind::Actor)) {
            // The agents belong to a squad
            if (rs_win_editor::isAgent(driver)) continue;
            if (ImGui::Selectable(driver.name, placement.pDriver == &driver)) {
                placement.pDriver = &driver;
                hasChanged = true;
            }
        }
        ImGui::EndCombo();
    }
    return hasChanged;
}

void EditorWindow::showValidation() {
    if (!isValidationOpen_) return;

    ImGui::SetNextWindowSize(ImVec2(ImGui::GetFontSize() * 36.0f, ImGui::GetFontSize() * 20.0f), ImGuiCond_Appearing);
    if (ImGui::Begin("Validation", &isValidationOpen_, ImGuiWindowFlags_NoCollapse)) {
        if (ImGui::Button("Check again")) report_ = session_.validate();
        ImGui::SameLine();
        showText(std::format("{} error(s), {} warning(s)", report_.errorCount, report_.warningCount));
        if (ImGui::BeginChild("issues", ImVec2(0.0f, 0.0f), ImGuiChildFlags_Borders)) {
            if (const auto *pIssue = showIssues(report_)) pMapView_->centerOnTile(pIssue->position);
        }
        ImGui::EndChild();
    }
    ImGui::End();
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

    const bool isAutomatic = pMapView_->isLayerTool() && pMapView_->isLayerAutomatic();
    std::string text = std::format("Layer {}{}   Zoom {:.0f}%", pMapView_->activeZ(),
                                   pMapView_->isSliceView() ? " (slice)" : isAutomatic ? " (automatic)" : "",
                                   pMapView_->zoom() * 100.0f);
    if (pMapView_->isTileHovered()) {
        const rs_knl::TilePoint &tile = pMapView_->target();
        text += std::format("   TX:{:02} TY:{:02} TZ:{:02}", tile.tx, tile.ty, tile.tz);
    }
    if (playtest_.isRunning()) text += "   The game is running";
    ImGui::AlignTextToFramePadding();
    showText(text);
}

void EditorWindow::showUnsavedDialog() {
    if (!beginDialog(kUnsavedDialog, mustShowUnsavedDialog_, error_.empty())) return;

    showText(std::format("Mission {} has changes that are not saved.", session_.missionId()));
    if (ImGui::Button("Save...")) {
        ImGui::CloseCurrentPopup();
        auto action = std::move(nextAction_);
        startSaving(false);
        nextAction_ = std::move(action);
    }
    ImGui::SameLine();
    const bool isDiscarded = ImGui::Button("Discard changes");
    ImGui::SameLine();
    if (ImGui::Button("Cancel") || ImGui::IsKeyPressed(ImGuiKey_Escape)) {
        nextAction_ = nullptr;
        ImGui::CloseCurrentPopup();
    }
    if (isDiscarded) {
        readyAction_ = std::exchange(nextAction_, nullptr);
        ImGui::CloseCurrentPopup();
    }
    ImGui::EndPopup();
}

void EditorWindow::showSaveDialog() {
    if (!beginDialog(kSaveDialog, mustShowSaveDialog_, error_.empty())) return;

    const float width = ImGui::GetFontSize() * 34.0f;
    ImGui::Dummy(ImVec2(width, 0.0f));
    if (saveForm_.isSaveAs) {
        bool hasChanged = ImGui::InputText("Folder", &saveForm_.folder);
        hasChanged |= ImGui::InputInt("Mission", &saveForm_.missionId);
        hasChanged |= ImGui::InputInt("Map", &saveForm_.mapId);
        if (hasChanged) saveForm_.plan = session_.planSave(saveForm_.target());
    } else {
        showText(saveForm_.folder);
    }

    const SavePlan &plan = saveForm_.plan;
    ImGui::SeparatorText("Files");
    for (const SavePlan::File &file : plan.files) {
        const std::string name = file.path.filename().string();
        if (file.exists) {
            showColoredText(kWarningColor, std::format("{} (will be replaced)", name));
        } else {
            showText(std::format("{} (new)", name));
        }
    }
    if (!plan.missionsWithSameMap.empty()) {
        std::string text = "The map is also used by the missions:";
        for (int id : plan.missionsWithSameMap) text += std::format(" {}", id);
        showColoredText(kWarningColor, text);
    }
    if (!plan.problem.empty()) showColoredText(kErrorColor, plan.problem);

    if (saveForm_.report.hasIssues()) {
        ImGui::SeparatorText("Validation");
        if (ImGui::BeginChild("issues", ImVec2(width, ImGui::GetFontSize() * 10.0f), ImGuiChildFlags_Borders)) {
            showIssues(saveForm_.report);
        }
        ImGui::EndChild();
    }

    ImGui::Separator();
    ImGui::BeginDisabled(!plan.problem.empty());
    const bool isConfirmed = ImGui::Button(saveForm_.report.hasIssues() ? "Save anyway" : "Save");
    ImGui::EndDisabled();
    ImGui::SameLine();
    const bool isCanceled = ImGui::Button("Cancel") || ImGui::IsKeyPressed(ImGuiKey_Escape);
    if (isConfirmed || isCanceled) ImGui::CloseCurrentPopup();
    ImGui::EndPopup();

    if (isConfirmed) {
        save();
    } else if (isCanceled) {
        nextAction_ = nullptr;
    }
}

void EditorWindow::showPlaytestDialog() {
    if (!beginDialog(kPlaytestDialog, mustShowPlaytestDialog_, error_.empty())) return;

    const bool hasErrors = playtestReport_.hasErrors();
    showText(hasErrors ? "The mission can not be tested before its errors are corrected."
                       : "The mission may not work as expected in the game.");
    const ImVec2 size(ImGui::GetFontSize() * 34.0f, ImGui::GetFontSize() * 10.0f);
    if (ImGui::BeginChild("issues", size, ImGuiChildFlags_Borders)) {
        if (const auto *pIssue = showIssues(playtestReport_)) pMapView_->centerOnTile(pIssue->position);
    }
    ImGui::EndChild();

    bool isConfirmed = false;
    if (!hasErrors) {
        isConfirmed = ImGui::Button("Test anyway");
        ImGui::SameLine();
    }
    const bool isClosed = ImGui::Button(hasErrors ? "Close" : "Cancel") || ImGui::IsKeyPressed(ImGuiKey_Escape);
    if (isConfirmed || isClosed) ImGui::CloseCurrentPopup();
    ImGui::EndPopup();

    if (isConfirmed) startPlaytest();
}

void EditorWindow::showOpenDialog() {
    if (!beginDialog(kOpenDialog, mustShowOpenDialog_, error_.empty())) return;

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
    ImGui::SetNextWindowPos(ImGui::GetMainViewport()->GetCenter(), ImGuiCond_Always, ImVec2(0.5f, 0.5f));
    if (!ImGui::BeginPopupModal(kErrorDialog, nullptr, ImGuiWindowFlags_AlwaysAutoResize)) return;

    showText(error_);
    if (ImGui::Button("OK") || ImGui::IsKeyPressed(ImGuiKey_Escape)) {
        error_.clear();
        ImGui::CloseCurrentPopup();
    }
    ImGui::EndPopup();
}

} // namespace rs_imgui_editor
