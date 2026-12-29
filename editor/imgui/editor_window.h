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

#ifndef EDITOR_IMGUI_EDITOR_WINDOW_H_
#define EDITOR_IMGUI_EDITOR_WINDOW_H_

#include <array>
#include <cstdint>
#include <functional>
#include <map>
#include <memory>
#include <string>
#include <vector>

#include <SDL3/SDL_render.h>
#include <SDL3/SDL_video.h>

#include "attribute_draft.h"
#include "bitmap.h"
#include "folder_dialog.h"
#include "map_view.h"
#include "mission_session.h"
#include "playtest.h"

namespace rs_imgui_editor {

/*!
 * The main window: menus, map, tools, information panel and status bar.
 */
class EditorWindow {
public:
    //! Throws std::runtime_error if the window can not be created
    explicit EditorWindow(MissionSession &session);
    ~EditorWindow();
    EditorWindow(const EditorWindow &) = delete;
    EditorWindow &operator=(const EditorWindow &) = delete;

    void openMission(int missionId);

    //! Runs until the user closes the window
    void run();

private:
    struct WindowDeleter {
        void operator()(SDL_Window *pWindow) const { SDL_DestroyWindow(pWindow); }
    };
    struct RendererDeleter {
        void operator()(SDL_Renderer *pRenderer) const { SDL_DestroyRenderer(pRenderer); }
    };
    struct TextureDeleter {
        void operator()(SDL_Texture *pTexture) const { SDL_DestroyTexture(pTexture); }
    };
    using TexturePtr = std::unique_ptr<SDL_Texture, TextureDeleter>;

    //! State of the save dialog
    struct SaveForm {
        bool isSaveAs = false;
        std::string folder;
        int missionId = 0;
        int mapId = 0;
        SavePlan plan;
        rs_win_editor::ValidationReport report;

        SaveTarget target() const;
    };

    void setIcon();
    //! Returns true if there was at least one event
    bool processEvents(bool wait);
    void drawFrame();

    void handleShortcuts();
    void showMenuBar();
    void showLayout();
    //! What to do when there is no mission
    void showWelcome();
    void showToolbar();
    //! Explains the current tool
    void showToolHelp();
    void showTilePalette();
    void showEntityPalette();
    //! Returns true if the user changed an option
    bool showPlacementOptions(rs_win_editor::EntityPlacement &placement);
    void showInformation();
    void showMissionProperties(rs_knl::Mission &mission);
    void showSelection();
    void showSelectedEntity();
    //! The buttons under the attributes
    void showDraftButtons();
    void showValidation();
    void showStatusBar();
    void showOpenDialog();
    void showSaveDialog();
    void showPlaytestDialog();
    void showDraftDialog();
    void showUnsavedDialog();
    void showErrorDialog();

    //! Makes the draft follow the selection, once the user agrees
    void updateDraft();
    //! Does something once the new attributes are applied or given up
    void leaveDraft(std::function<void()> action);
    //! Does something that loses the changes which are not saved, once the user agrees
    void leaveMission(std::function<void()> action);
    void loadMission(int missionId);
    void startSaving(bool isSaveAs);
    void openSaveDialog(bool isSaveAs);
    void save();
    //! Checks the game and the dialog of the desktop. Returns true if the window must be drawn.
    bool updateOtherWindows();
    //! Checks the mission, then starts the game or shows the mistakes
    void preparePlaytest();
    void checkPlaytest();
    void startPlaytest();
    void updateTitle();
    TexturePtr createTexture(const rs_win_editor::Bitmap &image);
    SDL_Texture *tileTexture(uint8_t tileId);
    SDL_Texture *entityTexture(const rs_win_editor::EntityTemplate &entity);
    //! The colors depend on the mission
    void clearPaletteTextures();
    void closeMission();
    //! Shows the mission of the session, after an attempt to change it
    void updateMission(bool hasChanged);
    void chooseDataFolder();
    void quit();
    void changeLayer(int delta);

    MissionSession &session_;
    std::unique_ptr<SDL_Window, WindowDeleter> pWindow_;
    std::unique_ptr<SDL_Renderer, RendererDeleter> pRenderer_;
    std::unique_ptr<MapView> pMapView_;

    std::vector<int> missionIds_;
    std::string error_;
    std::string title_;
    std::array<TexturePtr, 256> tileTextures_;
    std::map<const rs_win_editor::EntityTemplate *, TexturePtr> entityTextures_;
    int tileCategory_ = 0;
    //! An EntityKind
    int entityKind_ = 0;
    //! Some weapons only exist in this expansion
    bool hasAmericanRevolt_ = false;

    //! The attributes of the selected entity
    AttributeDraft draft_;
    //! What to do after the dialog about the draft
    std::function<void()> draftAction_;

    Playtest playtest_{ Playtest::findGame() };
    SaveForm saveForm_;
    //! For the folder of the save dialog
    FolderDialog folderDialog_;
    //! What to do once the changes are saved or given up
    std::function<void()> nextAction_;
    //! What to do before the next frame. An action can destroy textures that the current frame uses,
    //! or open a system dialog which has its own event loop.
    std::function<void()> readyAction_;
    rs_win_editor::ValidationReport report_;
    rs_win_editor::ValidationReport playtestReport_;
    bool isValidationOpen_ = false;
    bool mustShowOpenDialog_ = false;
    bool mustShowSaveDialog_ = false;
    bool mustShowPlaytestDialog_ = false;
    bool mustShowDraftDialog_ = false;
    bool mustShowUnsavedDialog_ = false;
    bool isRunning_ = true;
};

} // namespace rs_imgui_editor

#endif // EDITOR_IMGUI_EDITOR_WINDOW_H_
