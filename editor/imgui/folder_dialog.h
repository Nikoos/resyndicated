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

#ifndef EDITOR_IMGUI_FOLDER_DIALOG_H_
#define EDITOR_IMGUI_FOLDER_DIALOG_H_

#include <memory>
#include <string>

struct SDL_Window;

namespace rs_imgui_editor {

/*!
 * Lets the user choose a folder with the dialog of the desktop.
 * The dialog does not block the editor, so its answer must be checked regularly.
 */
class FolderDialog {
public:
    //! \param pWindow The window below the dialog, or null
    //! \param startFolder Where to start, if it exists
    void open(SDL_Window *pWindow, const std::string &startFolder);
    //! Forgets the dialog: what the user chooses there is ignored
    void cancel() { pState_.reset(); }
    bool isOpen() const { return pState_ != nullptr; }
    //! Must be called regularly while the dialog is open. Returns true when the user has just chosen a folder.
    //! Describes the problem if the desktop can not show a dialog.
    bool update(std::string &folder, std::string &error);

private:
    struct State;
    static void onAnswer(void *pUserData, const char *const *ppFiles, int filter);

    //! Shared with the dialog, which can answer later and from another thread
    std::shared_ptr<State> pState_;
};

} // namespace rs_imgui_editor

#endif // EDITOR_IMGUI_FOLDER_DIALOG_H_
