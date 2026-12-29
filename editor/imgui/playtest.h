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

#ifndef EDITOR_IMGUI_PLAYTEST_H_
#define EDITOR_IMGUI_PLAYTEST_H_

#include <filesystem>
#include <memory>
#include <string>
#include <vector>

struct SDL_Process;

namespace rs_imgui_editor {

class MissionSession;

/*!
 * Starts the game with a temporary copy of the open mission.
 * The game also gets a copy of the settings, so a test changes neither the original data
 * nor the settings and saved games of the user.
 */
class Playtest {
public:
    //! \param gameFile The program of the game
    explicit Playtest(std::filesystem::path gameFile);
    //! Stops the game if it still runs
    ~Playtest();
    Playtest(const Playtest &) = delete;
    Playtest &operator=(const Playtest &) = delete;

    //! Returns the game that was built or installed with the editor, or an empty path
    static std::filesystem::path findGame();

    //! Returns false and describes the problem if the game can not be started
    bool start(const MissionSession &session, std::string &error);
    //! Must be called regularly while the game runs. Returns true when the game has just ended,
    //! and describes the problem if it crashed.
    bool update(std::string &error);
    bool isRunning() const { return pProcess_ != nullptr; }

private:
    struct ProcessDeleter {
        void operator()(SDL_Process *pProcess) const;
    };

    //! Writes the files for the game. Returns its command line.
    std::vector<std::string> prepare(const MissionSession &session);
    void removeFiles();

    std::filesystem::path gameFile_;
    //! Holds the temporary files, or empty
    std::filesystem::path folder_;
    std::unique_ptr<SDL_Process, ProcessDeleter> pProcess_;
};

} // namespace rs_imgui_editor

#endif // EDITOR_IMGUI_PLAYTEST_H_
