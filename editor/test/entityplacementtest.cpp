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

#include <catch2/catch_test_macros.hpp>

#include <cstdlib>
#include <format>
#include <memory>
#include <set>
#include <string>
#include <vector>

#include "entity_placement.h"
#include "smallmission.h"
#include "rs-kernel/model/squad.h"
#include "rs-kernel/model/static.h"
#include "rs-kernel/model/train.h"
#include "rs-utils/common.h"

using rs_knl::PedInstance;
using rs_knl::TilePoint;
using namespace rs_win_editor;

namespace {

constexpr EntityKind kKinds[] = { EntityKind::Actor, EntityKind::Vehicle, EntityKind::Static, EntityKind::Weapon };

const EntityTemplate &findTemplate(EntityKind kind, const std::string &name) {
    for (const EntityTemplate &entity : entityTemplates(kind)) {
        if (entity.name == name) return entity;
    }
    FAIL("There is no template named " << name);
    return entityTemplates(kind).front();
}

EntityPlacement placementOf(EntityKind kind, const std::string &name, uint8_t orientation = 0) {
    EntityPlacement placement;
    placement.pTemplate = &findTemplate(kind, name);
    placement.orientation = orientation;
    return placement;
}

struct PlacementFixture {
    SmallMission mission;
    EditorCommandStack commands;
    std::string problem;

    rs_knl::ShootableMapObject *place(const EntityPlacement &placement, const TilePoint &position = TilePoint(8, 8, 1, 30, 200)) {
        return placeEntity(commands, *mission.get(), placement, position, problem);
    }

    EntityPlacement agentOf(int factionId) {
        EntityPlacement agent = placementOf(EntityKind::Actor, "Agent");
        agent.factionId = factionId;
        return agent;
    }

    //! The objects, their numbers and the squad
    std::vector<std::string> describe() {
        rs_knl::Mission *m = mission.get();
        std::vector<std::string> lines;
        auto add = [&lines](const char *kind, const void *pObject, int id, const TilePoint &p) {
            lines.push_back(std::format("{} {} #{} ({} {} {} {} {})", kind, pObject, id, p.tx, p.ty, p.tz, p.ox, p.oy));
        };
        for (size_t i = 0; i < m->numPeds(); ++i) add("ped", m->ped(i), m->ped(i)->id(), m->ped(i)->position());
        for (size_t i = 0; i < m->numVehicles(); ++i) add("vehicle", m->vehicle(i), m->vehicle(i)->id(), m->vehicle(i)->position());
        for (size_t i = 0; i < m->numStatics(); ++i) add("static", m->statics(i), m->statics(i)->id(), m->statics(i)->position());
        for (int i = 0; i < 4; ++i) add("agent", m->getSquad()->member(i), m->getSquadSpawnOrientation(i), m->getSquadSpawnPoint(i));
        return lines;
    }

    bool mentions(const std::string &text) const { return problem.find(text) != std::string::npos; }

    //! Tries to place something: nothing may change, not even what can be done again
    void checkRefused(const EntityPlacement &placement, const TilePoint &position = TilePoint(8, 8, 1, 30, 200)) {
        const std::vector<std::string> before = describe();
        const size_t undoCount = commands.undoCount();
        const bool canRedo = commands.canRedo();
        problem.clear();
        CHECK(place(placement, position) == nullptr);
        CHECK_FALSE(problem.empty());
        CHECK((describe() == before));
        CHECK(commands.undoCount() == undoCount);
        CHECK(commands.canRedo() == canRedo);
    }
};

} // namespace

TEST_CASE("The templates are complete", "[editor][placement]") {
    std::set<std::string> names;
    for (const EntityKind kind : kKinds) {
        CHECK_FALSE(entityTemplates(kind).empty());
        for (const EntityTemplate &entity : entityTemplates(kind)) {
            INFO(entity.name);
            CHECK(entity.kind == kind);
            CHECK(entity.baseAnim != 0);
            CHECK(names.insert(entity.name).second);

            // Each direction has its own picture
            std::set<uint16_t> animations;
            const auto orientations = placementOrientations(entity);
            for (const OrientationChoice &choice : orientations) {
                animations.insert(placementAnimation({ &entity, choice.value }));
            }
            // The cars of a train look the same from both ends
            const bool isCarriage = kind == EntityKind::Vehicle && entity.typeId == rs_knl::Vehicle::kVehicleTypeTrainBody;
            CHECK(animations.size() == (isCarriage ? 2 : orientations.size()));
        }
    }
}

TEST_CASE_METHOD(PlacementFixture, "An entity is placed in one step", "[editor][placement]") {
    rs_knl::Mission *m = mission.get();
    const TilePoint position(8, 8, 1, 30, 200);

    SECTION("Character") {
        auto *pPed = dynamic_cast<PedInstance *>(place(placementOf(EntityKind::Actor, "Police Officer", 96)));
        REQUIRE(pPed != nullptr);
        CHECK(pPed->type() == PedInstance::kPedTypePolice);
        CHECK(pPed->direction() == 96);
        CHECK(pPed->position().ox == position.ox);
        CHECK(pPed->position().oy == position.oy);
        CHECK(pPed->health() > 0);
        CHECK(pPed->initialLevelState() == LevelData::kPeopleStateWalking);
    }
    SECTION("Agent of a faction") {
        EntityPlacement placement = placementOf(EntityKind::Actor, "Agent");
        placement.factionId = 3;
        auto *pPed = dynamic_cast<PedInstance *>(place(placement));
        REQUIRE(pPed != nullptr);
        CHECK_FALSE(pPed->isOurAgent());
        CHECK(pPed->factionId() == 3);
        // He waits for the orders of his squad
        CHECK(pPed->initialLevelState() == 0);
    }
    SECTION("Car with a driver") {
        EntityPlacement placement = placementOf(EntityKind::Vehicle, "Police Car", 64);
        placement.pDriver = &findTemplate(EntityKind::Actor, "Police Officer");
        auto *pCar = dynamic_cast<rs_knl::Vehicle *>(place(placement));
        REQUIRE(pCar != nullptr);
        REQUIRE(pCar->getDriver() != nullptr);
        CHECK(pCar->getDriver()->type() == PedInstance::kPedTypePolice);
        CHECK(m->numPeds() == 1);
    }
    SECTION("Car without a driver") {
        auto *pCar = dynamic_cast<rs_knl::Vehicle *>(place(placementOf(EntityKind::Vehicle, "Regular Car")));
        REQUIRE(pCar != nullptr);
        CHECK(pCar->getDriver() == nullptr);
    }
    SECTION("Static object") {
        auto *pDoor = dynamic_cast<rs_knl::Static *>(place(placementOf(EntityKind::Static, "Sliding Door (Glass)",
            static_cast<uint8_t>(rs_knl::Static::kStaticOrientationEW))));
        REQUIRE(pDoor != nullptr);
        CHECK(pDoor->baseAnim() == 1086);
    }

    CHECK(problem.empty());
    CHECK(commands.undoCount() == 1);
    commands.undo();
    CHECK(m->numPeds() + m->numVehicles() + m->numStatics() == 0);
}

TEST_CASE_METHOD(PlacementFixture, "The limits of a mission file are respected", "[editor][placement]") {
    rs_knl::Mission *m = mission.get();
    // Places the entity until it is refused, but not for ever
    auto fill = [this](const EntityPlacement &placement) {
        int count = 0;
        while (count < 1000 && place(placement)) ++count;
        CHECK_FALSE(problem.empty());
        return count;
    };

    SECTION("Characters, and drivers") {
        CHECK(fill(placementOf(EntityKind::Actor, "Civilian (Male)")) == 248);
        // The player's agents have their own places
        EntityPlacement agent = placementOf(EntityKind::Actor, "Agent");
        agent.isPlayerAgent = true;
        CHECK(place(agent) != nullptr);
        EntityPlacement car = placementOf(EntityKind::Vehicle, "Regular Car");
        CHECK(place(car) != nullptr);
        car.pDriver = &findTemplate(EntityKind::Actor, "Civilian (Male)");
        CHECK(place(car) == nullptr);
        CHECK(m->numVehicles() == 1);
    }
    SECTION("Agents") {
        EntityPlacement agent = placementOf(EntityKind::Actor, "Agent");
        CHECK(fill(agent) == 8);
        agent.factionId = 2;
        CHECK(place(agent) != nullptr);
        for (const int factionId : { 0, 8, -1 }) {
            agent.factionId = factionId;
            CHECK(place(agent) == nullptr);
        }
        agent.isPlayerAgent = true;
        CHECK(fill(agent) == 4);
        CHECK(m->countPlayerAgents() == 4);
    }
    SECTION("Vehicles, with room for a whole train") {
        for (int i = 0; i < 59; ++i) REQUIRE(place(placementOf(EntityKind::Vehicle, "Regular Car")));
        CHECK(place(placementOf(EntityKind::Vehicle, "Train (Full Group)")) == nullptr);
        CHECK(m->numVehicles() == 59);
        CHECK(fill(placementOf(EntityKind::Vehicle, "Regular Car")) == 5);
    }
    SECTION("Static objects") {
        CHECK(fill(placementOf(EntityKind::Static, "Mailbox")) == 400);
    }
}

TEST_CASE_METHOD(PlacementFixture, "The position of an entity fits in 8 bits", "[editor][placement]") {
    rs_knl::Map *pMap = mission.get()->map();
    pMap->setTiles(300, 8, kMapHeight, nullptr);
    CHECK(isEntityPosition(*pMap, 255, 7));
    CHECK_FALSE(isEntityPosition(*pMap, 256, 7));
    CHECK_FALSE(isEntityPosition(*pMap, 255, 8));
    CHECK(place(placementOf(EntityKind::Static, "Mailbox"), TilePoint(290, 4, 1)) == nullptr);
    CHECK_FALSE(problem.empty());
}

TEST_CASE_METHOD(PlacementFixture, "Nothing is placed outside of the map", "[editor][placement]") {
    rs_knl::Mission *m = mission.get();

    SECTION("An entity") {
        for (const TilePoint &position : { TilePoint(-1, 0, 1), TilePoint(0, -1, 1), TilePoint(kMapSize, 0, 1),
                                           TilePoint(0, kMapSize, 1), TilePoint(0, 0, -1), TilePoint(0, 0, kMapHeight) }) {
            CHECK(place(placementOf(EntityKind::Actor, "Agent"), position) == nullptr);
            CHECK_FALSE(problem.empty());
        }
        CHECK(place(EntityPlacement()) == nullptr);
    }
    SECTION("The end of a train") {
        for (const uint8_t orientation : { 0, 64, 128, 192 }) {
            for (int tile = 0; tile < kMapSize; ++tile) {
                const TilePoint position = orientation % 128 == 64 ? TilePoint(tile, 8, 1) : TilePoint(8, tile, 1);
                const auto *pTrain = place(placementOf(EntityKind::Vehicle, "Train (Full Group)", orientation), position);
                if (!pTrain) continue;

                INFO("Orientation " << int(orientation) << ", tile " << tile);
                std::set<std::pair<int, int>> places;
                for (size_t i = 0; i < m->numVehicles(); ++i) {
                    const TilePoint car = m->vehicle(i)->position();
                    CHECK((car.tx >= 0 && car.tx < kMapSize && car.ty >= 0 && car.ty < kMapSize));
                    places.insert({ car.tx * 256 + car.ox, car.ty * 256 + car.oy });
                }
                CHECK(places.size() == 6);
                // A car that does not fit is moved to the edge of the map
                const TilePoint first = m->vehicle(0)->position(), last = m->vehicle(5)->position();
                CHECK(std::abs((first.tx - last.tx) * 256 + first.ox - last.ox + (first.ty - last.ty) * 256 + first.oy - last.oy) == 1184);
                commands.undo();
            }
            // In the middle of the map, there is room for it
            CHECK(place(placementOf(EntityKind::Vehicle, "Train (Full Group)", orientation)) != nullptr);
            commands.undo();
        }
    }
    CHECK_FALSE(commands.canUndo());
}

TEST_CASE_METHOD(PlacementFixture, "A refused placement changes nothing", "[editor][placement]") {
    auto placeMany = [this](const EntityPlacement &placement, int count) {
        for (int i = 0; i < count; ++i) REQUIRE(place(placement) != nullptr);
    };
    const EntityPlacement civilian = placementOf(EntityKind::Actor, "Civilian (Male)");

    SECTION("A mission full of characters, with some of them in the places of the squads") {
        placeMany(civilian, 248);
        checkRefused(civilian);
        checkRefused(agentOf(1));
        EntityPlacement car = placementOf(EntityKind::Vehicle, "Regular Car");
        car.pDriver = civilian.pTemplate;
        checkRefused(car);
        CHECK(mentions("driver"));
        // The part of a train has no driver
        EntityPlacement carriage = placementOf(EntityKind::Vehicle, "Train Carriage (Door)");
        carriage.pDriver = civilian.pTemplate;
        CHECK(place(carriage) != nullptr);

        commands.undo();
        commands.undo();
        checkRefused(EntityPlacement());
        CHECK(place(agentOf(1)) != nullptr);
        CHECK_FALSE(commands.canRedo());
        checkRefused(agentOf(1));
    }
    SECTION("A squad that is full") {
        placeMany(agentOf(7), 8);
        checkRefused(agentOf(7));
        CHECK(mentions("Faction 7"));
        commands.undo();
        checkRefused(agentOf(8));
        CHECK(place(agentOf(7)) != nullptr);
    }
    SECTION("The agents of the player, who do not take the place of the others") {
        EntityPlacement agent = agentOf(1);
        agent.isPlayerAgent = true;
        placeMany(agent, 4);
        checkRefused(agent, TilePoint(3, 3, 1));
        placeMany(civilian, 248);
        checkRefused(civilian);
    }
    SECTION("Vehicles and trains") {
        const EntityPlacement car = placementOf(EntityKind::Vehicle, "Regular Car");
        const EntityPlacement train = placementOf(EntityKind::Vehicle, "Train (Full Group)");
        placeMany(car, 58);
        checkRefused(train, TilePoint(8, 1, 1));
        CHECK(mentions("outside"));
        CHECK(place(train) != nullptr);
        CHECK(mission.get()->numVehicles() == 64);
        checkRefused(car);
        checkRefused(train);
        CHECK(mentions("64"));
    }
    SECTION("Static objects") {
        placeMany(placementOf(EntityKind::Static, "Mailbox"), 400);
        checkRefused(placementOf(EntityKind::Static, "Phone Booth"));
        std::set<int> ids;
        for (size_t i = 0; i < mission.get()->numStatics(); ++i) ids.insert(mission.get()->statics(i)->id());
        CHECK(ids.size() == 400);
        CHECK(*ids.rbegin() == 399);
    }
    SECTION("A weapon of the expansion, without its data") {
        checkRefused(placementOf(EntityKind::Weapon, "Clone Shield (AR)"));
        CHECK(mentions("American Revolt"));
    }
}

TEST_CASE_METHOD(PlacementFixture, "The last free place is given to an agent", "[editor][placement]") {
    rs_knl::Mission *m = mission.get();
    // They fill all the places but one, which is in the part of the last squad
    for (int i = 0; i < 247; ++i) REQUIRE(place(placementOf(EntityKind::Actor, "Civilian (Male)")));
    const std::vector<std::string> before = describe();
    for (const int factionId : { 1, 4, 7 }) {
        const auto *pAgent = dynamic_cast<PedInstance *>(place(agentOf(factionId)));
        REQUIRE(pAgent != nullptr);
        CHECK(pAgent->id() / 8 == factionId);
        std::set<int> ids;
        for (size_t i = 0; i < m->numPeds(); ++i) ids.insert(m->ped(i)->id());
        CHECK(ids.size() == 248);
        CHECK(*ids.begin() == 8);
        CHECK(*ids.rbegin() == 255);
        const std::vector<std::string> after = describe();

        commands.undo();
        CHECK((describe() == before));
        commands.redo();
        CHECK((describe() == after));
        commands.undo();
    }
}

TEST_CASE_METHOD(PlacementFixture, "The player's agents fill the free slots of the squad", "[editor][placement]") {
    rs_knl::Mission *m = mission.get();
    EntityPlacement agent = placementOf(EntityKind::Actor, "Agent", 64);
    agent.isPlayerAgent = true;
    // Does not matter for the player
    agent.factionId = 99;
    for (int i = 0; i < 4; ++i) {
        const auto *pAgent = dynamic_cast<PedInstance *>(place(agent, TilePoint(i, 2, 1, 10, 20)));
        REQUIRE(pAgent != nullptr);
        CHECK(pAgent->isOurAgent());
        CHECK(pAgent->id() == i);
        CHECK(m->getSquad()->member(i) == pAgent);
        CHECK(m->getSquadSpawnPoint(i).tx == i);
        CHECK(m->getSquadSpawnPoint(i).oy == 20);
        CHECK(m->getSquadSpawnOrientation(i) == 64);
    }
    const std::vector<std::string> full = describe();

    REQUIRE(commands.pushAndExecute(std::make_unique<DeletePedCommand>(m, m->ped(2))));
    REQUIRE(commands.pushAndExecute(std::make_unique<DeletePedCommand>(m, m->ped(0))));
    CHECK(m->getSquad()->member(0) == nullptr);
    CHECK(m->getSquadSpawnPoint(0).tx < 0);
    const std::vector<std::string> withoutTwo = describe();
    agent.orientation = 192;
    for (const int slot : { 0, 2 }) {
        const auto *pAgent = dynamic_cast<PedInstance *>(place(agent, TilePoint(5, slot, 1)));
        REQUIRE(pAgent != nullptr);
        CHECK(pAgent->id() == slot);
        CHECK(m->getSquad()->member(slot) == pAgent);
        CHECK(m->getSquadSpawnPoint(slot).tx == 5);
        CHECK(m->getSquadSpawnOrientation(slot) == 192);
    }
    checkRefused(agent);
    const std::vector<std::string> last = describe();

    commands.undo();
    commands.undo();
    CHECK((describe() == withoutTwo));
    commands.undo();
    commands.undo();
    CHECK((describe() == full));
    while (commands.canRedo()) commands.redo();
    CHECK((describe() == last));
    while (commands.canUndo()) commands.undo();
    CHECK(m->numPeds() == 0);
}

// Mission::allocateFactionSlot() prefers an empty record to the one that the agent had
TEST_CASE_METHOD(PlacementFixture, "An agent gets his number back when a change of faction is undone", "[editor][placement]") {
    rs_knl::Mission *m = mission.get();
    auto *pAgent = dynamic_cast<PedInstance *>(place(agentOf(1)));
    REQUIRE(pAgent != nullptr);
    const int oldId = pAgent->id();
    // As if the agent came from a level file
    auto pLevel = std::make_unique<LevelData::LevelDataAll>(m->getRawLevelData());
    pLevel->people[oldId].type = 1;
    pLevel->people[oldId].type_ped = PedInstance::kPedTypeAgent;
    m->setRawLevelData(*pLevel);

    ModifyEntityAttributesCommand::Attrs oldAttrs;
    oldAttrs.health = pAgent->health();
    oldAttrs.factionId = 1;
    ModifyEntityAttributesCommand::Attrs newAttrs = oldAttrs;
    newAttrs.factionId = 2;
    REQUIRE(commands.pushAndExecute(std::make_unique<ModifyEntityAttributesCommand>(m, pAgent, oldAttrs, newAttrs)));
    REQUIRE(pAgent->id() / 8 == 2);
    commands.undo();
    CHECK(pAgent->id() == oldId);
}

TEST_CASE_METHOD(PlacementFixture, "The AI tactics keep their targets when an agent changes faction", "[editor][placement]") {
    rs_knl::Mission *m = mission.get();
    LevelData::AITactic &tactic = m->tactics().entries[1];
    tactic.mode = LevelData::kAITacticModeAssassinatePed;
    auto target = [&] { return m->resolveTacticPed(rs_utl::READ_LE_UINT16(tactic.param1)); };
    auto setTarget = [&](const PedInstance *pPed) {
        rs_utl::WRITE_LE_UINT16(tactic.param1, static_cast<uint16_t>(2 + pPed->id() * sizeof(LevelData::People)));
    };
    auto *pAgent = dynamic_cast<PedInstance *>(place(agentOf(1)));
    REQUIRE(pAgent != nullptr);
    auto joinSecondFaction = [&] {
        ModifyEntityAttributesCommand::Attrs oldAttrs;
        oldAttrs.health = pAgent->health();
        oldAttrs.factionId = 1;
        ModifyEntityAttributesCommand::Attrs newAttrs = oldAttrs;
        newAttrs.factionId = 2;
        REQUIRE(commands.pushAndExecute(std::make_unique<ModifyEntityAttributesCommand>(m, pAgent, oldAttrs, newAttrs)));
        REQUIRE(pAgent->id() / 8 == 2);
    };
    const int oldId = pAgent->id();

    SECTION("The target takes the old place of the agent") {
        while (place(placementOf(EntityKind::Actor, "Civilian (Male)"))) {}
        PedInstance *pTarget = nullptr;
        for (size_t i = 0; i < m->numPeds(); ++i) {
            if (m->ped(i)->id() == 16) pTarget = m->ped(i);
        }
        REQUIRE(pTarget != nullptr);
        setTarget(pTarget);
        joinSecondFaction();
        CHECK(pTarget->id() == oldId);
        CHECK(target() == pTarget);
        commands.undo();
        CHECK(pTarget->id() == 16);
        CHECK(target() == pTarget);
    }
    SECTION("The agent takes the place of a target that was removed") {
        std::vector<PedInstance *> squad;
        for (int i = 0; i < 8; ++i) squad.push_back(dynamic_cast<PedInstance *>(place(agentOf(2))));
        setTarget(squad[4]);
        REQUIRE(commands.pushAndExecute(std::make_unique<DeletePedCommand>(m, squad[4])));
        joinSecondFaction();
        commands.undo();
        commands.undo();
        CHECK(target() == squad[4]);
    }
    CHECK(pAgent->id() == oldId);
}
