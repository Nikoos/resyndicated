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

#ifndef EDITOR_TEST_FILES_H_
#define EDITOR_TEST_FILES_H_

#include <cstdint>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

#include "rs-utils/io/file.h"

//! Creates an empty temporary folder, and deletes it at the end of the test
class TempFolder {
public:
    explicit TempFolder(const std::string &name) : path_(std::filesystem::temp_directory_path() / name) {
        std::filesystem::remove_all(path_);
        std::filesystem::create_directories(path_);
    }
    ~TempFolder() {
        std::error_code ec;
        std::filesystem::remove_all(path_, ec);
    }
    TempFolder(const TempFolder &) = delete;
    TempFolder &operator=(const TempFolder &) = delete;

    const std::filesystem::path &path() const { return path_; }

    void write(const std::string &name, const std::vector<uint8_t> &content) const {
        std::ofstream file(path_ / name, std::ios::binary);
        file.write(reinterpret_cast<const char *>(content.data()), static_cast<std::streamsize>(content.size()));
    }

private:
    std::filesystem::path path_;
};

//! Restores the original data folder at the end of the test
class DataFolderGuard {
public:
    DataFolderGuard() : previous_(rs_utl::File::getOriginalDataFolder()) {}
    ~DataFolderGuard() { rs_utl::File::setOriginalDataFolder(previous_.string()); }
    DataFolderGuard(const DataFolderGuard &) = delete;
    DataFolderGuard &operator=(const DataFolderGuard &) = delete;

private:
    std::filesystem::path previous_;
};

#endif // EDITOR_TEST_FILES_H_
