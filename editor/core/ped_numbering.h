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

#ifndef EDITOR_PED_NUMBERING_H_
#define EDITOR_PED_NUMBERING_H_

#include <cstddef>
#include <cstdint>
#include <vector>

#include "rs-kernel/model/mission.h"

namespace rs_win_editor {

/*!
 * A new agent needs a place in the part of its squad, so another ped may have to
 * get a new id. The AI tactics refer to the peds with this id.
 * This class remembers these changes, to undo and redo them.
 */
class PedNumbering {
public:
    //! Must be called before the change
    void begin(rs_knl::Mission &mission);
    //! Must be called after the change, with the same peds and the new ones
    void end(rs_knl::Mission &mission);

    void revert(rs_knl::Mission &mission) const;
    void apply(rs_knl::Mission &mission) const;

private:
    struct PedChange {
        rs_knl::PedInstance *pPed;
        uint16_t oldId;
        uint16_t newId;
    };
    struct TacticChange {
        size_t index;
        uint16_t oldTarget;
        uint16_t newTarget;
    };

    std::vector<PedChange> peds_;
    std::vector<TacticChange> tactics_;
};

} // namespace rs_win_editor

#endif // EDITOR_PED_NUMBERING_H_
