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

#include <set>
#include <string>

#include "entity_placement.h"
#include "smallmission.h"
#include "rs-kernel/model/static.h"
#include "rs-kernel/model/train.h"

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
    }
    SECTION("Agent of a faction") {
        EntityPlacement placement = placementOf(EntityKind::Actor, "Agent");
        placement.factionId = 3;
        auto *pPed = dynamic_cast<PedInstance *>(place(placement));
        REQUIRE(pPed != nullptr);
        CHECK_FALSE(pPed->isOurAgent());
        CHECK(pPed->factionId() == 3);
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
                commands.undo();
            }
            // In the middle of the map, there is room for it
            CHECK(place(placementOf(EntityKind::Vehicle, "Train (Full Group)", orientation)) != nullptr);
            commands.undo();
        }
    }
    CHECK_FALSE(commands.canUndo());
}
