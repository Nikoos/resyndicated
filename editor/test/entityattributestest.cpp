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

#include <algorithm>
#include <memory>
#include <string>
#include <vector>

#include "entity_attributes.h"
#include "smallmission.h"
#include "rs-engine/appcontext.h"
#include "rs-kernel/mgr/weaponmanager.h"
#include "rs-kernel/model/leveldata.h"
#include "rs-kernel/model/static.h"
#include "rs-kernel/model/vehicle.h"

using rs_knl::PedInstance;
using rs_knl::TilePoint;
using rs_knl::Vehicle;
using rs_knl::Weapon;
using namespace rs_win_editor;
using Command = ModifyEntityAttributesCommand;

namespace {

bool isSamePosition(const TilePoint &a, const TilePoint &b) {
    return a.tx == b.tx && a.ty == b.ty && a.tz == b.tz && a.ox == b.ox && a.oy == b.oy && a.oz == b.oz;
}

struct AttributesFixture {
    AttributesFixture() { weaponManager.reset(); }

    // The weapons need them
    rs_eng::AppContext appContext;
    rs_knl::WeaponManager weaponManager;
    SmallMission mission;
    EditorCommandStack commands;
    std::string problem;

    template <class Entity>
    Entity *place(EntityKind kind, const std::string &name, int factionId = 1, const TilePoint &position = TilePoint(8, 8, 1, 30, 200)) {
        const auto &templates = entityTemplates(kind);
        const auto it = std::find_if(templates.begin(), templates.end(), [&](const EntityTemplate &entity) { return entity.name == name; });
        REQUIRE(it != templates.end());
        EntityPlacement placement;
        placement.pTemplate = &*it;
        placement.isPlayerAgent = factionId == 0;
        placement.factionId = factionId;
        auto *pEntity = dynamic_cast<Entity *>(placeEntity(commands, *mission.get(), placement, position, problem));
        INFO(problem);
        REQUIRE(pEntity != nullptr);
        return pEntity;
    }

    bool apply(rs_knl::ShootableMapObject *pEntity, const EntityAttributes &attributes) {
        return applyAttributes(commands, *mission.get(), *pEntity, attributes, problem);
    }

    //! Nothing may change, not even what can be done again
    void checkRefused(rs_knl::ShootableMapObject *pEntity, const EntityAttributes &attributes) {
        const EntityAttributes before = readAttributes(*pEntity);
        const int id = pEntity->id();
        const size_t undoCount = commands.undoCount();
        CHECK_FALSE(apply(pEntity, attributes));
        CHECK_FALSE(problem.empty());
        CHECK(readAttributes(*pEntity) == before);
        CHECK(pEntity->id() == id);
        CHECK(commands.undoCount() == undoCount);
    }
};

} // namespace

TEST_CASE_METHOD(AttributesFixture, "Each entity has its own attributes", "[editor][attributes]") {
    auto check = [](rs_knl::ShootableMapObject *pEntity, const std::string &expected, size_t numDirections) {
        const AttributeFields fields = attributeFields(*pEntity);
        std::string names;
        if (fields.health) names += "health ";
        if (fields.movement) names += "movement ";
        if (fields.faction) names += "faction ";
        if (fields.weapons) names += "weapons ";
        if (fields.ipa) names += "ipa ";
        if (fields.driver) names += "driver ";
        CHECK(names == expected);
        CHECK(fields.directions.size() == numDirections);
        CHECK(fields.isEmpty() == (expected.empty() && numDirections == 0));
    };
    check(place<PedInstance>(EntityKind::Actor, "Civilian (Male)"), "health movement ipa ", 8);
    check(place<PedInstance>(EntityKind::Actor, "Platform Guard"), "health movement weapons ipa ", 8);
    check(place<PedInstance>(EntityKind::Actor, "Agent", 0), "", 8);
    check(place<PedInstance>(EntityKind::Actor, "Agent", 3), "health faction ", 8);
    check(place<Vehicle>(EntityKind::Vehicle, "Regular Car"), "health driver ", 4);
    check(place<Vehicle>(EntityKind::Vehicle, "Train Engine"), "health driver ", 4);
    check(place<Vehicle>(EntityKind::Vehicle, "Train Carriage (Door)"), "health ", 2);
    check(place<rs_knl::Static>(EntityKind::Static, "Large Gate Door"), "", 2);
    check(place<rs_knl::Static>(EntityKind::Static, "Tree (Palm)"), "", 0);
    check(place<rs_knl::WeaponInstance>(EntityKind::Weapon, "Uzi"), "", 0);
}

TEST_CASE_METHOD(AttributesFixture, "A direction is shown by the closest choice", "[editor][attributes]") {
    auto *pPed = place<PedInstance>(EntityKind::Actor, "Civilian (Male)");
    const auto pedChoices = attributeFields(*pPed).directions;
    CHECK(findDirection(pedChoices, *pPed, 0) == 0);
    CHECK(findDirection(pedChoices, *pPed, 15) == 0);
    CHECK(findDirection(pedChoices, *pPed, 16) == 1);
    CHECK(findDirection(pedChoices, *pPed, 224) == 7);
    CHECK(findDirection(pedChoices, *pPed, 255) == 0);
    auto *pCar = place<Vehicle>(EntityKind::Vehicle, "Regular Car");
    const auto carChoices = attributeFields(*pCar).directions;
    CHECK(findDirection(carChoices, *pCar, 192) == 3);
    CHECK(findDirection(carChoices, *pCar, 230) == 0);
    auto *pTrain = place<Vehicle>(EntityKind::Vehicle, "Train Carriage (Door)");
    const auto trainChoices = attributeFields(*pTrain).directions;
    CHECK(findDirection(trainChoices, *pTrain, 128) == 0);
    CHECK(findDirection(trainChoices, *pTrain, 192) == 1);
    CHECK(findDirection({}, *pPed, 64) == 0);
}

TEST_CASE_METHOD(AttributesFixture, "Attributes are applied in one step", "[editor][attributes]") {
    auto *pGuard = place<PedInstance>(EntityKind::Actor, "Platform Guard");
    const EntityAttributes before = readAttributes(*pGuard);
    EntityAttributes attributes = before;

    SECTION("Nothing is done without a change") {
        const size_t undoCount = commands.undoCount();
        CHECK(apply(pGuard, attributes));
        CHECK(commands.undoCount() == undoCount);
    }
    SECTION("All of them") {
        attributes.health = 77;
        attributes.direction = 96;
        setWalking(attributes, !isWalking(attributes));
        attributes.ipaAdrenaline = 0x6E;
        attributes.ipaIntelligence = 0;
        attributes.ipaPerception = 0x32;
        setWeapon(attributes, Weapon::Uzi, true);
        setWeapon(attributes, Weapon::MediKit, true);
        REQUIRE(apply(pGuard, attributes));
        CHECK(readAttributes(*pGuard) == attributes);
        commands.undo();
        CHECK(readAttributes(*pGuard) == before);
        commands.redo();
        CHECK(readAttributes(*pGuard) == attributes);
    }
    SECTION("Dead and alive again") {
        attributes.health = kNoHealth;
        REQUIRE(apply(pGuard, attributes));
        CHECK(pGuard->isDead());
        // As if the guard was already dead in the file
        pGuard->setInitialLevelState(LevelData::kPeopleStateDead);
        attributes = readAttributes(*pGuard);
        attributes.health = livingHealth(*pGuard);
        CHECK(attributes.health > 0);
        REQUIRE(apply(pGuard, attributes));
        CHECK(pGuard->isAlive());
        CHECK(pGuard->initialLevelState() == LevelData::kPeopleStateWalking);
        commands.undo();
        CHECK(pGuard->initialLevelState() == LevelData::kPeopleStateDead);
    }
    SECTION("What the entity does not have is ignored") {
        auto *pAgent = place<PedInstance>(EntityKind::Actor, "Agent", 0);
        const EntityAttributes agent = readAttributes(*pAgent);
        EntityAttributes changed = agent;
        changed.health = 1;
        changed.factionId = 3;
        setWeapon(changed, Weapon::Uzi, true);
        changed.direction = 64;
        REQUIRE(apply(pAgent, changed));
        CHECK(pAgent->health() == agent.health);
        CHECK(readAttributes(*pAgent).weapons == agent.weapons);
        CHECK(pAgent->direction() == 64);
        // This is what the file holds
        CHECK(mission.get()->getSquadSpawnOrientation(pAgent->id()) == 64);
        commands.undo();
        CHECK(mission.get()->getSquadSpawnOrientation(pAgent->id()) == agent.direction);
    }
}

TEST_CASE_METHOD(AttributesFixture, "Attributes that can not be saved are refused", "[editor][attributes]") {
    auto *pGuard = place<PedInstance>(EntityKind::Actor, "Platform Guard");
    EntityAttributes attributes = readAttributes(*pGuard);

    SECTION("Health") {
        for (const int health : { 0, -2, 256, 100000 }) {
            attributes.health = health;
            checkRefused(pGuard, attributes);
        }
        attributes.health = kMaxHealth;
        CHECK(apply(pGuard, attributes));
    }
    SECTION("Too many weapons") {
        attributes.weapons.assign(rs_knl::WeaponHolder::kMaxHoldedWeapons + 1, Weapon::Pistol);
        checkRefused(pGuard, attributes);
        attributes.weapons.pop_back();
        CHECK(apply(pGuard, attributes));
        CHECK(pGuard->numWeapons() == rs_knl::WeaponHolder::kMaxHoldedWeapons);
    }
    SECTION("No room for the weapons") {
        while (isRoomForWeapons(*mission.get(), 2)) {
            place<rs_knl::WeaponInstance>(EntityKind::Weapon, "Uzi");
        }
        setWeapon(attributes, Weapon::Uzi, true);
        setWeapon(attributes, Weapon::Laser, true);
        checkRefused(pGuard, attributes);
        setWeapon(attributes, Weapon::Laser, false);
        CHECK(apply(pGuard, attributes));
        // An exchange does not need more room
        setWeapon(attributes, Weapon::Laser, true);
        setWeapon(attributes, Weapon::Uzi, false);
        CHECK(apply(pGuard, attributes));
    }
    SECTION("Weapons of American Revolt") {
        setWeapon(attributes, Weapon::CloneShield, true);
        checkRefused(pGuard, attributes);
        // The ones that are already there can stay
        pGuard->addWeapon(rs_knl::WeaponInstance::createInstance(g_weaponMgr.getWeapon(Weapon::CloneShield)));
        attributes.health = 9;
        CHECK(apply(pGuard, attributes));
    }
    SECTION("Factions") {
        auto *pAgent = place<PedInstance>(EntityKind::Actor, "Agent", 1);
        for (int i = 0; i < 8; ++i) place<PedInstance>(EntityKind::Actor, "Agent", 2);
        attributes = readAttributes(*pAgent);
        for (const int factionId : { -1, 0, 2, 8 }) {
            attributes.factionId = factionId;
            checkRefused(pAgent, attributes);
        }
        attributes.factionId = 3;
        CHECK(apply(pAgent, attributes));
        CHECK(pAgent->factionId() == 3);
        CHECK(pAgent->id() / 8 == 3);
    }
    SECTION("A removed entity") {
        commands.undo();
        attributes.health = 5;
        checkRefused(pGuard, attributes);
    }
}

TEST_CASE_METHOD(AttributesFixture, "An agent takes the place of a civilian when the mission is full", "[editor][attributes]") {
    auto *pAgent = place<PedInstance>(EntityKind::Actor, "Agent", 1);
    // The civilians take all the places, also the ones of the other factions
    while (isRoomForPed(*mission.get())) place<PedInstance>(EntityKind::Actor, "Civilian (Male)");
    EntityAttributes attributes = readAttributes(*pAgent);
    attributes.factionId = 2;
    attributes.health = 3;
    CHECK(apply(pAgent, attributes));
    CHECK(pAgent->id() / 8 == 2);
}

// The Win32 editor does not check the attributes before
TEST_CASE_METHOD(AttributesFixture, "The command does nothing when a faction is full", "[editor][attributes]") {
    auto *pAgent = place<PedInstance>(EntityKind::Actor, "Agent", 1);
    for (int i = 0; i < 8; ++i) place<PedInstance>(EntityKind::Actor, "Agent", 2);
    const EntityAttributes before = readAttributes(*pAgent);
    const int id = pAgent->id();
    EntityAttributes attributes = before;
    attributes.factionId = 2;
    attributes.health = 3;
    CHECK_FALSE(commands.pushAndExecute(std::make_unique<Command>(mission.get(), pAgent, before, attributes)));
    CHECK(readAttributes(*pAgent) == before);
    CHECK(pAgent->id() == id);
}

TEST_CASE_METHOD(AttributesFixture, "The weapons come back with their ammunition", "[editor][attributes]") {
    auto *pGuard = place<PedInstance>(EntityKind::Actor, "Platform Guard");
    EntityAttributes attributes = readAttributes(*pGuard);
    setWeapon(attributes, Weapon::Uzi, true);
    setWeapon(attributes, Weapon::Laser, true);
    REQUIRE(apply(pGuard, attributes));
    rs_knl::WeaponInstance *pUzi = pGuard->weapon(0);
    rs_knl::WeaponInstance *pLaser = pGuard->weapon(1);

    attributes.health = 12;
    REQUIRE(apply(pGuard, attributes));
    CHECK(pGuard->weapon(0) == pUzi);

    setWeapon(attributes, Weapon::Uzi, false);
    setWeapon(attributes, Weapon::Shotgun, true);
    REQUIRE(apply(pGuard, attributes));
    CHECK(pGuard->weapon(0) == pLaser);
    rs_knl::WeaponInstance *pShotgun = pGuard->weapon(1);
    for (int i = 0; i < 2; ++i) {
        commands.undo();
        CHECK(pGuard->numWeapons() == 2);
        CHECK(pGuard->weapon(0) == pUzi);
        CHECK(pGuard->weapon(1) == pLaser);
        commands.redo();
        CHECK(pGuard->numWeapons() == 2);
        CHECK(pGuard->weapon(0) == pLaser);
        CHECK(pGuard->weapon(1) == pShotgun);
    }
}

TEST_CASE_METHOD(AttributesFixture, "A vehicle changes its driver", "[editor][attributes]") {
    auto *pCar = place<Vehicle>(EntityKind::Vehicle, "Regular Car", 1, TilePoint(5, 5, 1, 128, 128));
    auto *pGuard = place<PedInstance>(EntityKind::Actor, "Platform Guard", 1, TilePoint(3, 9, 1, 17, 44));
    auto *pDead = place<PedInstance>(EntityKind::Actor, "Civilian (Male)");
    auto *pAgent = place<PedInstance>(EntityKind::Actor, "Agent", 1);
    pDead->setHealth(kNoHealth);
    const TilePoint oldPosition = pGuard->position();
    EntityAttributes attributes = readAttributes(*pCar);
    CHECK(attributes.driverChoice == Command::kNoDriver);
    CHECK(driverChoices(*mission.get(), *pCar) == std::vector<PedInstance *>{ pGuard });

    for (PedInstance *pPed : { pDead, pAgent }) {
        attributes.driverChoice = Command::kExistingDriver;
        attributes.pDriver = pPed;
        checkRefused(pCar, attributes);
    }
    attributes.pDriver = pGuard;
    REQUIRE(apply(pCar, attributes));
    CHECK(pCar->getDriver() == pGuard);
    CHECK(pGuard->inVehicle() == pCar);
    CHECK(driverChoices(*mission.get(), *pCar) == std::vector<PedInstance *>{ pGuard });

    SECTION("The former pedestrian goes back to its place") {
        commands.undo();
        CHECK(pCar->getDriver() == nullptr);
        CHECK(pGuard->inVehicle() == nullptr);
        CHECK(isSamePosition(pGuard->position(), oldPosition));
    }
    SECTION("Another attribute does not move the driver") {
        const TilePoint seat(4, 4, 1, 1, 2);
        pGuard->setPosition(seat);
        attributes.health = 7;
        REQUIRE(apply(pCar, attributes));
        CHECK(isSamePosition(pGuard->position(), seat));
        commands.undo();
        CHECK(pCar->getDriver() == pGuard);
        CHECK(isSamePosition(pGuard->position(), seat));
    }
    SECTION("The driver leaves") {
        attributes.driverChoice = Command::kNoDriver;
        attributes.pDriver = nullptr;
        REQUIRE(apply(pCar, attributes));
        CHECK(pCar->getDriver() == nullptr);
        CHECK(pGuard->inVehicle() == nullptr);
        CHECK(isEntityPosition(mission.map(), pGuard->tileX(), pGuard->tileY()));
        commands.undo();
        CHECK(pCar->getDriver() == pGuard);
        CHECK(isSamePosition(pGuard->position(), pCar->position()));
    }
    SECTION("A new driver is created") {
        const size_t numPeds = mission.get()->numPeds();
        attributes.driverChoice = Command::kNewDriver;
        attributes.pDriver = nullptr;
        REQUIRE(apply(pCar, attributes));
        PedInstance *pNew = pCar->getDriver();
        CHECK(pNew != pGuard);
        CHECK(mission.get()->numPeds() == numPeds + 1);
        CHECK(pGuard->inVehicle() == nullptr);
        commands.undo();
        CHECK(pCar->getDriver() == pGuard);
        CHECK(mission.get()->numPeds() == numPeds);
        commands.redo();
        CHECK(pCar->getDriver() == pNew);
        CHECK(isSamePosition(pNew->position(), pCar->position()));
    }
    SECTION("The driver stays when there is a passenger") {
        auto *pPassenger = place<PedInstance>(EntityKind::Actor, "Civilian (Male)");
        pCar->addPassenger(pPassenger);
        attributes.pDriver = nullptr;
        for (const int choice : { Command::kNoDriver, Command::kNewDriver }) {
            attributes.driverChoice = choice;
            checkRefused(pCar, attributes);
        }
        attributes = readAttributes(*pCar);
        attributes.health = 7;
        CHECK(apply(pCar, attributes));
    }
    SECTION("A driver can not have two vehicles") {
        auto *pOther = place<Vehicle>(EntityKind::Vehicle, "Regular Car");
        EntityAttributes other = readAttributes(*pOther);
        other.driverChoice = Command::kExistingDriver;
        other.pDriver = pGuard;
        checkRefused(pOther, other);
    }
}

TEST_CASE_METHOD(AttributesFixture, "Each change of driver is undone", "[editor][attributes]") {
    auto *pCar = place<Vehicle>(EntityKind::Vehicle, "Regular Car", 1, TilePoint(5, 5, 1, 128, 128));
    std::vector<PedInstance *> peds;
    for (int i = 0; i < 3; ++i) {
        peds.push_back(place<PedInstance>(EntityKind::Actor, "Platform Guard", 1, TilePoint(3 + 2 * i, 9, 1, 17 * i, 44)));
    }
    rs_knl::ScriptStep step;
    step.type = LevelData::kScenarioTypeGoto;
    step.targetPos = TilePoint(2, 2, 1);
    // The second driver has its own route, the third one has none
    peds[0]->setScriptSteps({ step, step });
    peds[1]->setScriptSteps({ step });

    struct Seat {
        const PedInstance *pDriver;
        std::vector<TilePoint> positions;
        std::vector<size_t> numSteps;
    };
    auto read = [&] {
        Seat seat{ pCar->getDriver(), {}, {} };
        for (const PedInstance *pPed : peds) {
            seat.positions.push_back(pPed->position());
            seat.numSteps.push_back(pPed->scriptSteps().size());
        }
        return seat;
    };
    auto check = [&](const Seat &expected) {
        const Seat seat = read();
        CHECK(seat.pDriver == expected.pDriver);
        CHECK(seat.numSteps == expected.numSteps);
        for (size_t i = 0; i < peds.size(); ++i) {
            INFO("Ped " << i);
            CHECK(isSamePosition(seat.positions[i], expected.positions[i]));
            CHECK((peds[i]->inVehicle() == pCar) == (peds[i] == expected.pDriver));
        }
    };

    std::vector<Seat> seats = { read() };
    for (PedInstance *pDriver : { peds[0], peds[1], peds[2], static_cast<PedInstance *>(nullptr) }) {
        EntityAttributes attributes = readAttributes(*pCar);
        attributes.driverChoice = pDriver ? Command::kExistingDriver : Command::kNoDriver;
        attributes.pDriver = pDriver;
        REQUIRE(apply(pCar, attributes));
        // The driver may sit somewhere else than in the middle of the vehicle, as in some original missions
        if (pDriver == peds[1]) pDriver->setPosition(TilePoint(5, 5, 1, 3, 4));
        seats.push_back(read());
    }
    // The route stays with the vehicle, unless the new driver has one
    CHECK(seats[2].numSteps == std::vector<size_t>{ 0, 1, 0 });
    CHECK(seats[3].numSteps == std::vector<size_t>{ 0, 0, 1 });
    CHECK(seats[4].numSteps == std::vector<size_t>{ 0, 0, 0 });

    for (size_t i = seats.size() - 1; i-- > 0;) {
        INFO("Undo " << i);
        commands.undo();
        check(seats[i]);
    }
    commands.redo();
    check(seats[1]);
}

TEST_CASE_METHOD(AttributesFixture, "A vehicle only takes a new driver if there is room", "[editor][attributes]") {
    auto *pCar = place<Vehicle>(EntityKind::Vehicle, "Regular Car", 1, TilePoint(5, 5, 1, 128, 128));
    PedInstance *pLast = nullptr;
    while (isRoomForPed(*mission.get())) pLast = place<PedInstance>(EntityKind::Actor, "Civilian (Male)");
    EntityAttributes attributes = readAttributes(*pCar);
    attributes.driverChoice = Command::kNewDriver;
    checkRefused(pCar, attributes);
    attributes.driverChoice = Command::kExistingDriver;
    attributes.pDriver = pLast;
    REQUIRE(apply(pCar, attributes));
    // It would leave its seat, but still be in the mission
    attributes.driverChoice = Command::kNewDriver;
    attributes.pDriver = nullptr;
    checkRefused(pCar, attributes);
    // The Win32 editor does not check the attributes before
    CHECK_FALSE(commands.pushAndExecute(std::make_unique<Command>(mission.get(), pCar, readAttributes(*pCar), attributes)));
    CHECK(pCar->getDriver() == pLast);
    CHECK(isSamePosition(pLast->position(), pCar->position()));
}

TEST_CASE_METHOD(AttributesFixture, "A character who is alive again has the same health", "[editor][attributes]") {
    auto *pGuard = place<PedInstance>(EntityKind::Actor, "Platform Guard");
    pGuard->setStartHealth(20);
    pGuard->setHealth(5);
    CHECK(livingHealth(*pGuard) == 5);
    pGuard->setHealth(kNoHealth);
    CHECK(livingHealth(*pGuard) == 20);
}

TEST_CASE_METHOD(AttributesFixture, "The table of the weapons can be full", "[editor][attributes]") {
    auto *pGuard = place<PedInstance>(EntityKind::Actor, "Platform Guard");
    for (int i = 0; i < 511; ++i) place<rs_knl::WeaponInstance>(EntityKind::Weapon, "Uzi");
    EntityAttributes attributes = readAttributes(*pGuard);
    setWeapon(attributes, Weapon::Pistol, true);
    REQUIRE(apply(pGuard, attributes));
    setWeapon(attributes, Weapon::Laser, true);
    checkRefused(pGuard, attributes);
}

TEST_CASE_METHOD(AttributesFixture, "Only the engine of a train has a driver", "[editor][attributes]") {
    auto *pEngine = place<Vehicle>(EntityKind::Vehicle, "Train Engine", 1, TilePoint(5, 5, 1, 128, 128));
    auto *pCarriage = place<Vehicle>(EntityKind::Vehicle, "Train Carriage (Door)", 1, TilePoint(5, 9, 1, 128, 128));
    auto *pGuard = place<PedInstance>(EntityKind::Actor, "Platform Guard");
    const size_t undoCount = commands.undoCount();
    for (Vehicle *pVehicle : { pCarriage, pEngine }) {
        EntityAttributes attributes = readAttributes(*pVehicle);
        attributes.driverChoice = Command::kExistingDriver;
        attributes.pDriver = pGuard;
        CHECK(apply(pVehicle, attributes));
    }
    CHECK(commands.undoCount() == undoCount + 1);
    CHECK(pCarriage->getDriver() == nullptr);
    CHECK(pEngine->getDriver() == pGuard);
}

TEST_CASE_METHOD(AttributesFixture, "A character who drives does not choose how to move", "[editor][attributes]") {
    auto *pCar = place<Vehicle>(EntityKind::Vehicle, "Regular Car");
    auto *pGuard = place<PedInstance>(EntityKind::Actor, "Platform Guard");
    CHECK(attributeFields(*pGuard).movement);
    EntityAttributes attributes = readAttributes(*pCar);
    attributes.driverChoice = Command::kExistingDriver;
    attributes.pDriver = pGuard;
    REQUIRE(apply(pCar, attributes));
    CHECK_FALSE(attributeFields(*pGuard).movement);
    commands.undo();
    CHECK(attributeFields(*pGuard).movement);
}

TEST_CASE_METHOD(AttributesFixture, "A turned static shows its other picture", "[editor][attributes]") {
    int numTurned = 0;
    for (const EntityTemplate &entity : entityTemplates(EntityKind::Static)) {
        const auto directions = placementOrientations(entity);
        if (directions.empty()) continue;
        ++numTurned;
        for (size_t i = 0; i < 2; ++i) {
            INFO(entity.name << ", " << directions[i].label);
            EntityPlacement placement{ &entity };
            placement.orientation = directions[i].value;
            auto *pStatic = dynamic_cast<rs_knl::Static *>(placeEntity(commands, *mission.get(), placement, TilePoint(8, 8, 1), problem));
            REQUIRE(pStatic != nullptr);
            const int oldPicture = pStatic->getDrawAnimation();
            const int oldAnim = pStatic->baseAnim();
            CHECK(oldPicture == placementAnimation(placement));

            EntityAttributes attributes = readAttributes(*pStatic);
            attributes.direction = placement.orientation = directions[1 - i].value;
            REQUIRE(apply(pStatic, attributes));
            CHECK(pStatic->getDrawAnimation() == placementAnimation(placement));
            commands.undo();
            CHECK(pStatic->getDrawAnimation() == oldPicture);
            CHECK(pStatic->baseAnim() == oldAnim);
        }
    }
    CHECK(numTurned > 5);
}
