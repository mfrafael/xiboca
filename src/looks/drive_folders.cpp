// Dashboard looks - Folders of games on the drives plugged into the console.
// Copyright (C) 2026 mfrafael
// SPDX-License-Identifier: GPL-3.0-or-later

#include "looks/drive_folders.hpp"

#include "core/save_file.hpp"
#include "looks/content.hpp"
#include "orion/drives.hpp"

#include <algorithm>
#include <utility>

namespace hui::looks
{
namespace
{

// Folders opened on one drive: one full of everything else is not read whole.
constexpr int kMostFolders = 300;

void look_in(const std::string &folder, const std::string &name, int deeper,
             const library::Emulator &emulator, int *left, std::vector<GamesOnDrive> *found)
{
    if (--*left < 0)
        return;
    GamesOnDrive here;
    here.path = folder;
    here.name = name;
    std::vector<std::string> others;
    for (const save::DirectoryEntry &entry : save::list_directory(folder))
    {
        if (!entry.directory || entry.name.front() == '.')
            continue;
        const std::string system = library::system_of_folder(entry.name, emulator);
        if (system.empty())
            others.push_back(entry.name);
        else if (const std::string label = system_label(system);
                 std::find(here.systems.begin(), here.systems.end(), label) == here.systems.end())
            here.systems.push_back(label);
    }
    std::sort(here.systems.begin(), here.systems.end());
    if (!here.systems.empty())
        found->push_back(std::move(here));
    std::sort(others.begin(), others.end());
    for (const std::string &other : others)
    {
        if (deeper > 0)
            look_in(folder + "/" + other, name + ", " + other, deeper - 1, emulator, left, found);
    }
}

} // namespace

std::vector<std::string> console_mounts()
{
    std::vector<std::string> mounts;
    for (int i = 0; i < 8; ++i)
        mounts.push_back("/mnt/usb" + std::to_string(i));
    mounts.emplace_back("/mnt/ext0");
    mounts.emplace_back("/mnt/ext1");
    return mounts;
}

bool plugged(const std::string &mount)
{
    const std::vector<save::DirectoryEntry> entries = save::list_directory(mount);
    return std::any_of(entries.begin(), entries.end(), [](const save::DirectoryEntry &entry)
                       { return entry.name != "." && entry.name != ".."; });
}

std::vector<GamesOnDrive> find_games_on_drives(const std::vector<std::string> &mounts,
                                               const library::Emulator &emulator)
{
    std::vector<GamesOnDrive> found;
    for (const std::string &mount : mounts)
    {
        const std::string drive = orion::drive_name(mount);
        int left = kMostFolders;
        look_in(mount, drive.empty() ? mount.substr(mount.rfind('/') + 1) : drive, 2, emulator,
                &left, &found);
    }
    return found;
}

void DriveLook::start(std::vector<std::string> mounts, library::Emulator emulator)
{
    if (thread_.joinable())
        return;
    result_ = {};
    done_ = false;
    const auto work = [this, mounts = std::move(mounts), emulator = std::move(emulator)]()
    {
        std::vector<std::string> there;
        std::copy_if(mounts.begin(), mounts.end(), std::back_inserter(there), plugged);
        result_.drives = static_cast<int>(there.size());
        result_.folders = find_games_on_drives(there, emulator);
        done_ = true;
    };
    thread_.start(work);
}

bool DriveLook::take_finished(Result *result)
{
    if (!thread_.joinable() || !done_.load())
        return false;
    thread_.join();
    *result = std::move(result_);
    return true;
}

} // namespace hui::looks
