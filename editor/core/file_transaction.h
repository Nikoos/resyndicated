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

#ifndef EDITOR_FILE_TRANSACTION_H_
#define EDITOR_FILE_TRANSACTION_H_

#include <filesystem>
#include <vector>

namespace rs_win_editor {

/*!
 * Replaces several files at once. The new contents are written to temporary
 * files, which only take the place of the old files when all are complete.
 * If one of them can not be replaced, the others get their old content back.
 */
class FileTransaction {
public:
    FileTransaction() = default;
    //! Removes the temporary files that were not committed
    ~FileTransaction();
    FileTransaction(const FileTransaction &) = delete;
    FileTransaction &operator=(const FileTransaction &) = delete;

    //! Returns the path of the temporary file to write in place of the target.
    //! It is in the same folder, so that it can replace the target in one step.
    //! Throws std::filesystem::filesystem_error if the target can not be replaced.
    std::filesystem::path add(const std::filesystem::path &target);

    //! Returns true if the file exists and nobody may write to it
    static bool isReadOnly(const std::filesystem::path &file);

    //! Replaces the targets. Throws std::filesystem::filesystem_error.
    void commit();

private:
    struct Entry {
        std::filesystem::path target;
        std::filesystem::path temporary;
        //! Copy of the old file while the targets are replaced
        std::filesystem::path backup;
    };

    static std::filesystem::path unusedName(const std::filesystem::path &target, const char *suffix);
    //! Puts the old files back in place of the first new ones
    void rollBack(size_t count);

    std::vector<Entry> entries_;
};

} // namespace rs_win_editor

#endif // EDITOR_FILE_TRANSACTION_H_
