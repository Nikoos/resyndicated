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

#include <memory>
#include <string>
#include <vector>

#include <SDL3/SDL_render.h>
#include <SDL3/SDL_video.h>

#include "map_view.h"
#include "mission_session.h"

namespace rs_imgui_editor {

/*!
 * The main window: menus, map, information panel and status bar.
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

    //! Returns true if there was at least one event
    bool processEvents(bool wait);
    void drawFrame();

    void handleShortcuts();
    void showMenuBar();
    void showLayout();
    void showInformation();
    void showSelectedEntity();
    void showStatusBar();
    void showOpenDialog();
    void showErrorDialog();

    void closeMission();
    //! Shows the mission of the session, after an attempt to change it
    void updateMission(bool hasChanged);
    void chooseDataFolder();
    void changeLayer(int delta);

    MissionSession &session_;
    std::unique_ptr<SDL_Window, WindowDeleter> pWindow_;
    std::unique_ptr<SDL_Renderer, RendererDeleter> pRenderer_;
    std::unique_ptr<MapView> pMapView_;

    std::vector<int> missionIds_;
    std::string error_;
    bool mustShowOpenDialog_ = false;
    bool mustChooseDataFolder_ = false;
    bool isRunning_ = true;
};

} // namespace rs_imgui_editor

#endif // EDITOR_IMGUI_EDITOR_WINDOW_H_
