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

#include <chrono>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <string>
#include <thread>

#include <SDL3/SDL_events.h>
#include <SDL3/SDL_hints.h>

#include "folder_dialog.h"
#include "testfiles.h"

using rs_imgui_editor::FolderDialog;

namespace {

namespace fs = std::filesystem;

//! Puts a shell script in the place of zenity, which shows the dialogs when there is no desktop portal
class FakeZenity {
public:
    explicit FakeZenity(const std::string &script) : folder_("resynd_folder_dialog_test"), previousPath_(std::getenv("PATH")) {
        const fs::path program = folder_.path() / "zenity";
        std::ofstream(program) << "#!/bin/sh\n"
                               // SDL first checks that the program exists, and remembers it
                               << "[ \"$1\" = --version ] && exit 0\necho \"$@\" >> '" << folder_.path().string() << "/arguments'\n" << script << "\n";
        fs::permissions(program, fs::perms::owner_all);
        setenv("PATH", (folder_.path().string() + ":" + previousPath_).c_str(), 1);
        SDL_SetHint(SDL_HINT_FILE_DIALOG_DRIVER, "zenity");
    }
    ~FakeZenity() {
        SDL_ResetHint(SDL_HINT_FILE_DIALOG_DRIVER);
        setenv("PATH", previousPath_.c_str(), 1);
    }
    FakeZenity(const FakeZenity &) = delete;
    FakeZenity &operator=(const FakeZenity &) = delete;

    const fs::path &path() const { return folder_.path(); }
    std::string arguments() const { return readFile(folder_.path() / "arguments"); }

private:
    TempFolder folder_;
    std::string previousPath_;
};

//! Waits for the answer. Returns the result of the last update.
bool waitForAnswer(FolderDialog &dialog, std::string &folder, std::string &error) {
    for (int i = 0; i < 500 && dialog.isOpen(); ++i) {
        SDL_PumpEvents();
        if (dialog.update(folder, error)) return true;
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
    }
    return false;
}

} // namespace

TEST_CASE("The dialog of the desktop gives a folder", "[editor][folderdialog]") {
    FolderDialog dialog;
    std::string folder = "before", error;
    CHECK_FALSE(dialog.isOpen());
    CHECK_FALSE(dialog.update(folder, error));

    SECTION("The user chooses a folder") {
        FakeZenity zenity("echo '/some where/my \"DATA\"'");
        dialog.open(nullptr, zenity.path().string());
        CHECK(dialog.isOpen());
        CHECK(waitForAnswer(dialog, folder, error));
        CHECK(folder == "/some where/my \"DATA\"");
        // It starts in the current folder
        CHECK(zenity.arguments().find(zenity.path().string()) != std::string::npos);
    }
    SECTION("The start folder does not exist") {
        FakeZenity zenity("echo /chosen");
        dialog.open(nullptr, (zenity.path() / "missing").string());
        CHECK(waitForAnswer(dialog, folder, error));
        CHECK(folder == "/chosen");
        CHECK(zenity.arguments().find("missing") == std::string::npos);
    }
    SECTION("The user closes the dialog") {
        FakeZenity zenity("exit 1");
        dialog.open(nullptr, "");
        CHECK_FALSE(waitForAnswer(dialog, folder, error));
        CHECK(folder == "before");
    }
    SECTION("The answer comes after the editor gave up") {
        FakeZenity zenity("sleep 0.2; echo /too/late");
        dialog.open(nullptr, "");
        dialog.cancel();
        CHECK_FALSE(dialog.isOpen());
        std::this_thread::sleep_for(std::chrono::milliseconds(500));
        SDL_PumpEvents();
        CHECK_FALSE(dialog.update(folder, error));
        CHECK(folder == "before");
    }
    CHECK_FALSE(dialog.isOpen());
    CHECK(error.empty());
}

TEST_CASE("A problem with the dialog of the desktop is reported", "[editor][folderdialog]") {
    FakeZenity zenity("exit 5");
    FolderDialog dialog;
    std::string folder = "before", error;
    dialog.open(nullptr, "");
    CHECK_FALSE(waitForAnswer(dialog, folder, error));
    CHECK_FALSE(dialog.isOpen());
    CHECK(folder == "before");
    CHECK(error.find("exit code 5") != std::string::npos);
}
