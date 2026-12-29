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

#include "attribute_form.h"

#include <algorithm>
#include <format>
#include <string>

#include "imgui.h"

#include "entity_templates.h"

namespace rs_imgui_editor {

using rs_win_editor::EntityAttributes;
using rs_win_editor::EntityKind;
using rs_win_editor::EntityTemplate;
using rs_win_editor::ModifyEntityAttributesCommand;
using rs_win_editor::OrientationChoice;

namespace {

struct IpaPreset {
    const char *label;
    uint8_t value;
};

//! The values that the original missions use
constexpr IpaPreset kIpaPresets[] = { { "None", 0x00 }, { "Low", 0x32 }, { "Medium", 0x50 }, { "High", 0x6E } };

void showDirection(AttributeDraft &draft) {
    const std::vector<OrientationChoice> &choices = draft.fields().directions;
    uint8_t &direction = draft.attributes().direction;
    const size_t current = rs_win_editor::findDirection(choices, *draft.entity(), direction);
    if (!ImGui::BeginCombo("Facing", choices[current].label)) return;
    for (size_t i = 0; i < choices.size(); ++i) {
        // The current choice may stand for a direction close to it, which must not change
        if (ImGui::Selectable(choices[i].label, i == current) && i != current) direction = choices[i].value;
    }
    ImGui::EndCombo();
}

void showHealth(AttributeDraft &draft) {
    int &health = draft.attributes().health;
    const bool isPed = dynamic_cast<rs_knl::PedInstance *>(draft.entity()) != nullptr;
    bool isDead = health <= 0;
    if (ImGui::Checkbox(isPed ? "Dead" : "Destroyed", &isDead)) {
        health = isDead ? rs_win_editor::kNoHealth : rs_win_editor::livingHealth(*draft.entity());
    }
    if (isDead) return;
    int value = health;
    // Take the number while it is typed: the next click may be on the Apply button or on the map
    ImGui::PushItemFlag(ImGuiItemFlags_LiveEditOnInputScalar, true);
    if (ImGui::InputInt("Health", &value, 1, 10)) {
        health = std::clamp(value, rs_win_editor::kMinHealth, rs_win_editor::kMaxHealth);
    }
    ImGui::PopItemFlag();
}

void showIpa(const char *label, uint8_t &value) {
    const auto it = std::find_if(std::begin(kIpaPresets), std::end(kIpaPresets),
                                 [value](const IpaPreset &preset) { return preset.value == value; });
    const std::string current = it != std::end(kIpaPresets) ? it->label : std::format("Other ({})", value);
    if (!ImGui::BeginCombo(label, current.c_str())) return;
    for (const IpaPreset &preset : kIpaPresets) {
        if (ImGui::Selectable(preset.label, preset.value == value)) value = preset.value;
    }
    ImGui::EndCombo();
}

void showWeapons(AttributeDraft &draft, bool hasAmericanRevolt) {
    using rs_knl::Weapon;
    const EntityAttributes &attributes = draft.attributes();
    const std::string count = attributes.weapons.empty() ? "None" : std::to_string(attributes.weapons.size());
    if (ImGui::BeginCombo("Weapons", count.c_str(), ImGuiComboFlags_HeightLargest)) {
        const bool isFull = attributes.weapons.size() >= rs_knl::WeaponHolder::kMaxHoldedWeapons;
        for (const EntityTemplate &weapon : rs_win_editor::entityTemplates(EntityKind::Weapon)) {
            const auto type = static_cast<Weapon::WeaponType>(weapon.typeId);
            bool isPresent = rs_win_editor::hasWeapon(attributes, type);
            if (!isPresent && !hasAmericanRevolt && Weapon::isAmericanRevoltOnly(type)) continue;
            ImGui::BeginDisabled(isFull && !isPresent);
            if (ImGui::Checkbox(weapon.name, &isPresent)) draft.setWeapon(type, isPresent);
            ImGui::EndDisabled();
        }
        ImGui::EndCombo();
    }
    for (const EntityTemplate &weapon : rs_win_editor::entityTemplates(EntityKind::Weapon)) {
        const auto number = std::count(attributes.weapons.begin(), attributes.weapons.end(),
                                       static_cast<Weapon::WeaponType>(weapon.typeId));
        if (number == 1) ImGui::BulletText("%s", weapon.name);
        if (number > 1) ImGui::BulletText("%s (%d)", weapon.name, static_cast<int>(number));
    }
}

void showDriver(AttributeDraft &draft, rs_knl::Mission &mission) {
    EntityAttributes &attributes = draft.attributes();
    auto describe = [](const rs_knl::PedInstance &ped) { return std::format("{} #{}", describePed(ped), ped.id()); };
    const bool isNew = attributes.driverChoice == ModifyEntityAttributesCommand::kNewDriver;
    const std::string current = attributes.pDriver ? describe(*attributes.pDriver) : isNew ? "New civilian" : "None";
    if (!ImGui::BeginCombo("Driver", current.c_str())) return;
    auto choose = [&attributes](int choice, rs_knl::PedInstance *pDriver) {
        attributes.driverChoice = choice;
        attributes.pDriver = pDriver;
    };
    if (ImGui::Selectable("None", !attributes.pDriver && !isNew)) choose(ModifyEntityAttributesCommand::kNoDriver, nullptr);
    if (ImGui::Selectable("New civilian", isNew)) choose(ModifyEntityAttributesCommand::kNewDriver, nullptr);
    ImGui::Separator();
    auto &vehicle = dynamic_cast<rs_knl::Vehicle &>(*draft.entity());
    for (rs_knl::PedInstance *pPed : rs_win_editor::driverChoices(mission, vehicle)) {
        if (ImGui::Selectable(describe(*pPed).c_str(), pPed == attributes.pDriver)) {
            choose(ModifyEntityAttributesCommand::kExistingDriver, pPed);
        }
    }
    ImGui::EndCombo();
}

} // namespace

const char *describePed(const rs_knl::PedInstance &ped) {
    switch (ped.type()) {
    case rs_knl::PedInstance::kPedTypeCivilian: return "Civilian";
    case rs_knl::PedInstance::kPedTypeAgent:    return ped.isOurAgent() ? "Player agent" : "Enemy agent";
    case rs_knl::PedInstance::kPedTypePolice:   return "Police officer";
    case rs_knl::PedInstance::kPedTypeGuard:    return "Guard";
    case rs_knl::PedInstance::kPedTypeCriminal: return "Criminal";
    }
    return "Character";
}

void showAttributeForm(AttributeDraft &draft, rs_knl::Mission &mission, bool hasAmericanRevolt) {
    if (!draft.entity()) return;

    const rs_win_editor::AttributeFields &fields = draft.fields();
    EntityAttributes &attributes = draft.attributes();
    // The names of the fields are on the right
    ImGui::PushItemWidth(-ImGui::GetFontSize() * 5.5f);
    if (!fields.directions.empty()) showDirection(draft);
    if (fields.health) showHealth(draft);
    if (fields.faction) {
        int faction = attributes.factionId - 1;
        if (ImGui::Combo("Faction", &faction, kFactions + 1, IM_ARRAYSIZE(kFactions) - 1)) attributes.factionId = faction + 1;
    }
    if (fields.movement && attributes.health > 0) {
        int movement = rs_win_editor::isWalking(attributes) ? 0 : 1;
        if (ImGui::Combo("Movement", &movement, "Walks around\0Stays there\0")) {
            rs_win_editor::setWalking(attributes, movement == 0);
        }
    }
    if (fields.ipa) {
        showIpa("Adrenaline", attributes.ipaAdrenaline);
        showIpa("Intelligence", attributes.ipaIntelligence);
        showIpa("Perception", attributes.ipaPerception);
    }
    if (fields.driver) showDriver(draft, mission);
    if (fields.weapons) showWeapons(draft, hasAmericanRevolt);
    ImGui::PopItemWidth();
}

} // namespace rs_imgui_editor
