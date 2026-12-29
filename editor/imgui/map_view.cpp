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

#include "map_view.h"

#include <algorithm>

#include <SDL3/SDL_log.h>
#include <SDL3/SDL_error.h>

#include "imgui.h"

namespace rs_imgui_editor {

void MapView::setMission(rs_knl::Mission *pMission, int missionId) {
    mustCenter_ = true;
    // This click was for the previous mission
    isClickOnMap_ = false;
    EditingScene::setMission(pMission, missionId);
}

void MapView::show() {
    const ImVec2 size = ImGui::GetContentRegionAvail();
    if (size.x < 1.0f || size.y < 1.0f) return;

    // The texture has the resolution of the screen, whatever the scale of the desktop
    const float pixelsPerPoint = std::max(ImGui::GetIO().DisplayFramebufferScale.x, 1.0f);
    resize(static_cast<int>(size.x * pixelsPerPoint), static_cast<int>(size.y * pixelsPerPoint));
    if (mustCenter_) {
        centerOnSquadSpawn();
        mustCenter_ = false;
    }

    const ImVec2 origin = ImGui::GetCursorScreenPos();
    ImGui::InvisibleButton("map", size, ImGuiButtonFlags_MouseButtonLeft | ImGuiButtonFlags_MouseButtonMiddle |
                                            ImGuiButtonFlags_MouseButtonRight);
    // The second click of a double click may come after its dialog is closed: it is not for the map
    const bool isPressed = ImGui::IsItemClicked(ImGuiMouseButton_Left);
    if (ImGui::GetMouseClickedCount(ImGuiMouseButton_Left) == 1) isClickOnMap_ = isPressed;
    const ImVec2 mouse = ImGui::GetIO().MousePos;
    isMouseOver_ = mission() && ImGui::IsMousePosValid(&mouse) && (ImGui::IsItemHovered() || ImGui::IsItemActive());
    if (isMouseOver_) {
        handleMouse(static_cast<int>((mouse.x - origin.x) * pixelsPerPoint),
                    static_cast<int>((mouse.y - origin.y) * pixelsPerPoint));
    } else {
        if (ImGui::IsItemDeactivated() && !ImGui::IsPopupOpen(nullptr, ImGuiPopupFlags_AnyPopup)) {
            // The button was released outside of the map
            release(ImGui::GetIO().KeyCtrl);
        }
        // For example when a dialog opens while a button is held
        cancel();
        isPanning_ = false;
    }

    updateTexture();
    if (pTexture_) {
        ImGui::GetWindowDrawList()->AddImage(reinterpret_cast<ImTextureID>(pTexture_.get()), origin,
                                             ImVec2(origin.x + size.x, origin.y + size.y));
    }
}

void MapView::resize(int width, int height) {
    if (pTexture_ && width == viewWidth() && height == viewHeight()) return;

    setViewSize(width, height);
    mapPixels_.assign(static_cast<size_t>(width) * static_cast<size_t>(height), 0);
    pTexture_.reset(SDL_CreateTexture(pRenderer_, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_STREAMING, width, height));
    if (pTexture_) {
        // The map is opaque
        SDL_SetTextureBlendMode(pTexture_.get(), SDL_BLENDMODE_NONE);
    } else {
        SDL_Log("Could not create the map texture: %s", SDL_GetError());
    }
    viewChanged();
}

void MapView::startPanning(int x, int y) {
    isPanning_ = true;
    panStartMouse_ = { x, y };
    panStartCamera_ = camera();
}

void MapView::handleMouse(int x, int y) {
    if (ImGui::IsItemClicked(ImGuiMouseButton_Middle) || ImGui::IsItemClicked(ImGuiMouseButton_Right)) {
        startPanning(x, y);
    } else if (!ImGui::IsMouseDown(ImGuiMouseButton_Middle) && !ImGui::IsMouseDown(ImGuiMouseButton_Right)) {
        isPanning_ = false;
    }
    if (isPanning_ && (x != panStartMouse_.x || y != panStartMouse_.y)) {
        // From the start of the movement, so that rounding errors do not add up
        setCamera(panStartCamera_.x - static_cast<int>(static_cast<float>(x - panStartMouse_.x) / zoom()),
                  panStartCamera_.y - static_cast<int>(static_cast<float>(y - panStartMouse_.y) / zoom()));
    }

    const float wheel = ImGui::GetIO().MouseWheel;
    if (ImGui::IsItemHovered() && wheel != 0.0f) {
        zoomAt(wheel > 0.0f, x, y);
        if (isPanning_) startPanning(x, y);
    }
    if (ImGui::IsItemClicked(ImGuiMouseButton_Left) && isClickOnMap_) {
        press(x, y);
    } else {
        hover(x, y);
    }
    if (isBusy() && !ImGui::IsMouseDown(ImGuiMouseButton_Left)) {
        release(ImGui::GetIO().KeyCtrl);
    }
}

void MapView::updateTexture() {
    if (!areOverlaysOutdated_ || !pTexture_) return;

    if (isMapOutdated_) renderMap(mapPixels_.data());
    pixels_ = mapPixels_;
    renderObscuredEntities(pixels_.data());
    renderOverlays(pixels_.data());
    SDL_UpdateTexture(pTexture_.get(), nullptr, pixels_.data(), viewWidth() * static_cast<int>(sizeof(uint32_t)));
    isMapOutdated_ = areOverlaysOutdated_ = false;
}

} // namespace rs_imgui_editor
