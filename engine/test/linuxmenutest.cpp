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

#include "rs-engine/enginecommon.h"
#include "ui/game_menu_linux.h"

using rs_eng::getLinuxShortcutCommand;
using rs_eng::toSdlFilterPattern;

namespace {

int commandFor(SDL_Keycode key, SDL_Keymod mod = SDL_KMOD_NONE) {
    SDL_KeyboardEvent evt{};
    evt.key = key;
    evt.mod = mod;
    return getLinuxShortcutCommand(evt);
}

//! Restores the map zoom, which is global to the process.
struct MapZoomGuard {
    double previous = rs_eng::g_mapZoom;
    ~MapZoomGuard() { rs_eng::g_mapZoom = previous; }
};

constexpr SDL_Keymod kAltShift = SDL_KMOD_LALT | SDL_KMOD_LSHIFT;

} // namespace

TEST_CASE("Windows file patterns are converted for SDL", "[engine][linux]") {
    // Pattern of the mission file dialog in game/menus/mainmenu.cpp
    REQUIRE(toSdlFilterPattern("game*.dat;map*.dat;miss*.dat;*.dat") == "dat;DAT");

    REQUIRE(toSdlFilterPattern("*.dat;*.tab") == "dat;DAT;tab;TAB");
    REQUIRE(toSdlFilterPattern("*.DAT") == "dat;DAT");
    REQUIRE(toSdlFilterPattern("*.Dat") == "dat;DAT");
    REQUIRE(toSdlFilterPattern("*.dat;;*.dat;") == "dat;DAT");

    // No restriction on the extension
    REQUIRE(toSdlFilterPattern(nullptr).empty());
    REQUIRE(toSdlFilterPattern("").empty());
    REQUIRE(toSdlFilterPattern("*.*").empty());
    REQUIRE(toSdlFilterPattern("*").empty());
}

TEST_CASE("Keyboard shortcuts run the menu commands", "[engine][linux]") {
    SECTION("Ctrl: application") {
        for (const SDL_Keymod ctrl : {SDL_KMOD_LCTRL, SDL_KMOD_RCTRL}) {
            REQUIRE(commandFor(SDLK_COMMA, ctrl) == 1002);
            REQUIRE(commandFor(SDLK_Q, ctrl) == 1001);
        }
    }

    SECTION("Alt: window size and view options") {
        REQUIRE(commandFor(SDLK_1, SDL_KMOD_LALT) == 2001);
        REQUIRE(commandFor(SDLK_2, SDL_KMOD_LALT) == 2002);
        REQUIRE(commandFor(SDLK_3, SDL_KMOD_LALT) == 2003);
        REQUIRE(commandFor(SDLK_4, SDL_KMOD_LALT) == 2004);
        REQUIRE(commandFor(SDLK_5, SDL_KMOD_LALT) == 0);
        REQUIRE(commandFor(SDLK_C, SDL_KMOD_LALT) == 5001);
        REQUIRE(commandFor(SDLK_P, SDL_KMOD_LALT) == 5002);
        REQUIRE(commandFor(SDLK_S, SDL_KMOD_LALT) == 5003);
        REQUIRE(commandFor(SDLK_O, SDL_KMOD_LALT) == 5004);
        REQUIRE(commandFor(SDLK_H, SDL_KMOD_LALT) == 6001);
    }

    SECTION("Alt+Shift: cheats") {
        REQUIRE(commandFor(SDLK_1, kAltShift) == 3001);
        REQUIRE(commandFor(SDLK_2, kAltShift) == 3002);
        REQUIRE(commandFor(SDLK_3, kAltShift) == 3003);
        REQUIRE(commandFor(SDLK_4, kAltShift) == 3004);
        REQUIRE(commandFor(SDLK_5, kAltShift) == 3005);
        REQUIRE(commandFor(SDLK_6, kAltShift) == 3006);
        REQUIRE(commandFor(SDLK_7, kAltShift) == 0);
        REQUIRE(commandFor(SDLK_I, kAltShift) == 3007);
    }

    SECTION("Num Lock and Caps Lock don't disable shortcuts") {
        const SDL_Keymod locks = SDL_KMOD_NUM | SDL_KMOD_CAPS;
        REQUIRE(commandFor(SDLK_Q, SDL_KMOD_LCTRL | locks) == 1001);
        REQUIRE(commandFor(SDLK_H, SDL_KMOD_LALT | locks) == 6001);
        REQUIRE(commandFor(SDLK_I, kAltShift | locks) == 3007);
    }
}

TEST_CASE("Other key presses are left to the game", "[engine][linux]") {
    SECTION("Keys used by the game") {
        for (const SDL_Keycode key : {SDLK_1, SDLK_2, SDLK_3, SDLK_4, SDLK_P, SDLK_F9}) {
            REQUIRE(commandFor(key) == 0);
        }
        REQUIRE(commandFor(SDLK_D, SDL_KMOD_LCTRL) == 0);
    }

    SECTION("AltGr types characters on many layouts") {
        for (const SDL_Keymod altGr : {SDL_KMOD_RALT, SDL_KMOD_MODE}) {
            for (const SDL_Keycode key : {SDLK_1, SDLK_Z, SDLK_C, SDLK_H}) {
                REQUIRE(commandFor(key, altGr) == 0);
            }
            REQUIRE(commandFor(SDLK_1, altGr | SDL_KMOD_LSHIFT) == 0);
        }
    }

    SECTION("Missing or extra modifiers") {
        REQUIRE(commandFor(SDLK_Q) == 0);
        REQUIRE(commandFor(SDLK_Q, SDL_KMOD_LALT) == 0);
        REQUIRE(commandFor(SDLK_Q, SDL_KMOD_LCTRL | SDL_KMOD_LSHIFT) == 0);
        REQUIRE(commandFor(SDLK_Q, SDL_KMOD_LCTRL | SDL_KMOD_LALT) == 0);
        REQUIRE(commandFor(SDLK_H, SDL_KMOD_LCTRL) == 0);
        REQUIRE(commandFor(SDLK_H, kAltShift) == 0);
        REQUIRE(commandFor(SDLK_I, SDL_KMOD_LALT) == 0);
        REQUIRE(commandFor(SDLK_I, SDL_KMOD_LSHIFT) == 0);
        REQUIRE(commandFor(SDLK_I, kAltShift | SDL_KMOD_LCTRL) == 0);
    }
}

TEST_CASE("Alt+Z cycles through the zoom levels", "[engine][linux]") {
    MapZoomGuard zoom;

    // Current zoom and the command of the next level: 1x, 1.5x, 2x, then back to 0.5x
    const struct { double current; int command; } steps[] = {
        {0.5, 4001}, {1.0, 4002}, {1.5, 4003}, {2.0, 4005},
        {0.75, 4001}, {3.0, 4005}, // custom zooms go to the next level, or to the first one
    };
    for (const auto &step : steps) {
        CAPTURE(step.current);
        rs_eng::g_mapZoom = step.current;
        REQUIRE(commandFor(SDLK_Z, SDL_KMOD_LALT) == step.command);
    }
}
