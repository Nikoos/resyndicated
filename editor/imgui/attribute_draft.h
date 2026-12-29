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

#ifndef EDITOR_IMGUI_ATTRIBUTE_DRAFT_H_
#define EDITOR_IMGUI_ATTRIBUTE_DRAFT_H_

#include "entity_attributes.h"

namespace rs_imgui_editor {

/*!
 * The new attributes of an entity while the user chooses them. The entity
 * itself only changes once they are applied.
 */
class AttributeDraft {
public:
    //! Starts again with the attributes of another entity, or none
    void open(rs_knl::ShootableMapObject *pEntity);
    //! Must be called after any change of the mission. The draft follows the entity: it starts again
    //! if its attributes were changed, for example by an undo, and is closed if it was removed.
    void update(rs_knl::Mission *pMission);
    //! Gives the changes up
    void discard() { attributes_ = original_; }

    rs_knl::ShootableMapObject *entity() const { return pEntity_; }
    const rs_win_editor::AttributeFields &fields() const { return fields_; }
    rs_win_editor::EntityAttributes &attributes() { return attributes_; }
    void setWeapon(rs_knl::Weapon::WeaponType type, bool isPresent);
    bool isModified() const { return pEntity_ && attributes_ != original_; }

private:
    rs_knl::ShootableMapObject *pEntity_ = nullptr;
    rs_win_editor::AttributeFields fields_;
    //! The attributes of the entity
    rs_win_editor::EntityAttributes original_;
    rs_win_editor::EntityAttributes attributes_;
};

} // namespace rs_imgui_editor

#endif // EDITOR_IMGUI_ATTRIBUTE_DRAFT_H_
