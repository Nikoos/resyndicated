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

#ifndef EDITOR_OBJECTIVE_DIALOG_H_
#define EDITOR_OBJECTIVE_DIALOG_H_

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include "rs-kernel/model/mission.h"
#include "objective_factory.h"

namespace rs_win_editor {

class WinMapViewport;

class ObjectiveDialog {
public:
    static bool show(HWND hParent, WinMapViewport *pViewport, rs_knl::Mission *pMission, ObjectiveDialogData &data, bool isEdit = false, int editingIndex = -1);
};

} // namespace rs_win_editor

#endif // EDITOR_OBJECTIVE_DIALOG_H_
