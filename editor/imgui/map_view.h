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

#ifndef EDITOR_IMGUI_MAP_VIEW_H_
#define EDITOR_IMGUI_MAP_VIEW_H_

#include <cstdint>
#include <memory>
#include <vector>

#include <SDL3/SDL_render.h>

#include "editing_scene.h"

namespace rs_imgui_editor {

/*!
 * Shows a mission in the current Dear ImGui window and handles the mouse.
 */
class MapView : public EditingScene {
public:
    MapView(SDL_Renderer *pRenderer, rs_win_editor::EditorCommandStack &commands)
        : EditingScene(commands), pRenderer_(pRenderer) {}

    void setMission(rs_knl::Mission *pMission, int missionId) override;

    //! Fills the space left in the current window
    void show();

    //! True when the mouse is over a tile of the map
    bool isTileHovered() const { return isMouseOver_ && hasTarget(); }

protected:
    void viewChanged() override { isMapOutdated_ = areOverlaysOutdated_ = true; }
    void overlaysChanged() override { areOverlaysOutdated_ = true; }

private:
    struct TextureDeleter {
        void operator()(SDL_Texture *pTexture) const { SDL_DestroyTexture(pTexture); }
    };

    void resize(int width, int height);
    void handleMouse(int x, int y);
    void startPanning(int x, int y);
    void updateTexture();

    SDL_Renderer *pRenderer_;
    std::unique_ptr<SDL_Texture, TextureDeleter> pTexture_;
    //! The map alone, kept because the overlays change with each movement of the mouse
    std::vector<uint32_t> mapPixels_;
    std::vector<uint32_t> pixels_;
    bool isMapOutdated_ = true;
    bool areOverlaysOutdated_ = true;
    //! The view can only be centered once its size is known
    bool mustCenter_ = false;
    bool isMouseOver_ = false;

    bool isPanning_ = false;
    //! True if the last series of clicks began on the map
    bool isClickOnMap_ = false;
    Point2D panStartMouse_ = { 0, 0 };
    Point2D panStartCamera_ = { 0, 0 };
};

} // namespace rs_imgui_editor

#endif // EDITOR_IMGUI_MAP_VIEW_H_
