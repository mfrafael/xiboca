// Dashboard looks - Folders of games on the drives plugged into the console.
// Copyright (C) 2026 mfrafael
// SPDX-License-Identifier: GPL-3.0-or-later
//
// A USB stick or disk, or extended storage, with a folder for each system
// in it ("PlayStation", "snes"): where those folders are is found by
// itself, two folders down at most, for the player to say yes to
// ("Where are your games?", looks/start_settings.cpp). The one chosen is
// kept as one of LibraryPrefs::rom_folders, which the library reads.

#pragma once

#include "core/stack_thread.hpp"
#include "library/emulators.hpp"

#include <atomic>
#include <string>
#include <vector>

namespace hui::looks
{

struct GamesOnDrive
{
    std::string path;                 // "/mnt/usb0/roms"
    std::string name;                 // "USB drive 1, roms"
    std::vector<std::string> systems; // the folders' systems, as people name them
};

// Where the console mounts what is plugged in.
std::vector<std::string> console_mounts();
// A drive that holds anything at all.
bool plugged(const std::string &mount);

std::vector<GamesOnDrive> find_games_on_drives(const std::vector<std::string> &mounts,
                                               const library::Emulator &emulator);

// The same on a thread: a disk asleep takes seconds to answer.
class DriveLook
{
  public:
    struct Result
    {
        int drives = 0;
        std::vector<GamesOnDrive> folders;
    };
    void start(std::vector<std::string> mounts, library::Emulator emulator);
    bool running() const
    {
        return thread_.joinable();
    }
    // True once, when it ended.
    bool take_finished(Result *result);

  private:
    Result result_;
    std::atomic<bool> done_{false};
    StackThread thread_; // last: it writes the others
};

} // namespace hui::looks
