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

#include "file_transaction.h"

#include <format>
#include <system_error>

namespace fs = std::filesystem;

namespace rs_win_editor {

FileTransaction::~FileTransaction() {
    for (const Entry &entry : entries_) {
        std::error_code ec;
        if (!entry.temporary.empty()) fs::remove(entry.temporary, ec);
        if (!entry.backup.empty()) fs::remove(entry.backup, ec);
    }
}

bool FileTransaction::isReadOnly(const fs::path &file) {
    constexpr fs::perms kWrite = fs::perms::owner_write | fs::perms::group_write | fs::perms::others_write;
    std::error_code ec;
    const fs::file_status status = fs::status(file, ec);
    return fs::exists(status) && (status.permissions() & kWrite) == fs::perms::none;
}

fs::path FileTransaction::unusedName(const fs::path &target, const char *suffix) {
    fs::path name;
    int number = 0;
    do {
        name = target;
        name += std::format(".{}{}", suffix, number++);
    } while (fs::exists(fs::symlink_status(name)));
    return name;
}

fs::path FileTransaction::add(const fs::path &target) {
    // A link must keep pointing to the file, and not be replaced by it
    const fs::path file = fs::weakly_canonical(target);
    auto refuse = [&file](const char *reason, std::errc code) {
        throw fs::filesystem_error(reason, file, std::make_error_code(code));
    };
    if (fs::is_symlink(fs::symlink_status(file))) refuse("The link is broken", std::errc::no_such_file_or_directory);
    if (fs::exists(file) && !fs::is_regular_file(file)) refuse("Not a file", std::errc::invalid_argument);
    // Replacing a file does not need the right to write to it, but it is protected for a reason
    if (isReadOnly(file)) refuse("The file is read-only", std::errc::permission_denied);
    for (const Entry &entry : entries_) {
        std::error_code ec;
        if (entry.target == file || fs::equivalent(entry.target, file, ec)) {
            refuse("Another file has the same place", std::errc::file_exists);
        }
    }

    entries_.push_back({ file, unusedName(file, "new"), {} });
    return entries_.back().temporary;
}

void FileTransaction::commit() {
    for (Entry &entry : entries_) {
        if (!fs::exists(entry.target)) continue;
        fs::permissions(entry.temporary, fs::status(entry.target).permissions());
        entry.backup = unusedName(entry.target, "old");
        fs::copy_file(entry.target, entry.backup);
    }
    for (size_t i = 0; i < entries_.size(); ++i) {
        try {
            fs::rename(entries_[i].temporary, entries_[i].target);
        } catch (...) {
            rollBack(i);
            throw;
        }
        entries_[i].temporary.clear();
    }
}

void FileTransaction::rollBack(size_t count) {
    fs::path keptBackup;
    std::error_code problem;
    for (size_t i = 0; i < count; ++i) {
        Entry &entry = entries_[i];
        std::error_code ec;
        if (entry.backup.empty()) {
            fs::remove(entry.target, ec);
        } else {
            fs::rename(entry.backup, entry.target, ec);
            // Moved, or the only copy of the old file: in both cases do not remove it
            if (ec) {
                keptBackup = entry.backup;
                problem = ec;
            }
            entry.backup.clear();
        }
    }
    if (problem) throw fs::filesystem_error("A file could not be restored, its old content is in", keptBackup, problem);
}

} // namespace rs_win_editor
