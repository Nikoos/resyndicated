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

#include "folder_dialog.h"

#include <atomic>
#include <filesystem>
#include <format>
#include <system_error>

#include <SDL3/SDL_dialog.h>
#include <SDL3/SDL_error.h>

namespace rs_imgui_editor {

struct FolderDialog::State {
    std::string startFolder;
    //! The other members can only be read once this is true
    std::atomic<bool> isAnswered = false;
    std::string folder;
    std::string error;
};

void FolderDialog::onAnswer(void *pUserData, const char *const *ppFiles, int) {
    const std::unique_ptr<std::shared_ptr<State>> pHolder(static_cast<std::shared_ptr<State> *>(pUserData));
    State &state = **pHolder;
    if (!ppFiles) {
        state.error = std::format("The dialog could not be opened ({}). It needs an XDG desktop portal or zenity.", SDL_GetError());
    } else if (*ppFiles) {
        state.folder = *ppFiles;
    }
    state.isAnswered = true;
}

void FolderDialog::open(SDL_Window *pWindow, const std::string &startFolder) {
    pState_ = std::make_shared<State>();
    std::error_code ec;
    if (std::filesystem::is_directory(startFolder, ec)) {
        pState_->startFolder = std::filesystem::absolute(startFolder, ec).string();
    }
    const char *pStart = pState_->startFolder.empty() ? nullptr : pState_->startFolder.c_str();
    SDL_ShowOpenFolderDialog(onAnswer, new std::shared_ptr<State>(pState_), pWindow, pStart, false);
}

bool FolderDialog::update(std::string &folder, std::string &error) {
    if (!pState_ || !pState_->isAnswered) return false;

    const std::shared_ptr<State> pState = std::move(pState_);
    if (!pState->error.empty()) error = pState->error;
    if (pState->folder.empty()) return false;
    folder = pState->folder;
    return true;
}

} // namespace rs_imgui_editor
