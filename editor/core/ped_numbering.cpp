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

#include "ped_numbering.h"

#include <iterator>

#include "rs-kernel/model/ped.h"
#include "rs-utils/common.h"

namespace rs_win_editor {

void PedNumbering::begin(rs_knl::Mission &mission) {
    peds_.clear();
    tactics_.clear();
    for (size_t i = 0; i < mission.numPeds(); ++i) {
        if (rs_knl::PedInstance *pPed = mission.ped(i)) peds_.push_back({ pPed, pPed->id(), pPed->id() });
    }
    const auto &entries = mission.tactics().entries;
    for (size_t i = 0; i < std::size(entries); ++i) {
        const uint16_t target = rs_utl::READ_LE_UINT16(entries[i].param1);
        tactics_.push_back({ i, target, target });
    }
}

void PedNumbering::end(rs_knl::Mission &mission) {
    for (PedChange &change : peds_) change.newId = change.pPed->id();
    for (TacticChange &change : tactics_) {
        change.newTarget = rs_utl::READ_LE_UINT16(mission.tactics().entries[change.index].param1);
    }
    std::erase_if(peds_, [](const PedChange &change) { return change.oldId == change.newId; });
    std::erase_if(tactics_, [](const TacticChange &change) { return change.oldTarget == change.newTarget; });
}

void PedNumbering::revert(rs_knl::Mission &mission) const {
    for (const PedChange &change : peds_) change.pPed->setId(change.oldId);
    for (const TacticChange &change : tactics_) {
        rs_utl::WRITE_LE_UINT16(mission.tactics().entries[change.index].param1, change.oldTarget);
    }
}

void PedNumbering::apply(rs_knl::Mission &mission) const {
    for (const PedChange &change : peds_) change.pPed->setId(change.newId);
    for (const TacticChange &change : tactics_) {
        rs_utl::WRITE_LE_UINT16(mission.tactics().entries[change.index].param1, change.newTarget);
    }
}

} // namespace rs_win_editor
