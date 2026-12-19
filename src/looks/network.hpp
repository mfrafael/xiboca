// Dashboard looks - Games on network drives: listed, and copied here to play.
// Copyright (C) 2026 mfrafael
// SPDX-License-Identifier: GPL-3.0-or-later
//
// What every look shares of the player's network drives (orion/shares.hpp):
// the drives themselves, the search for new ones, the look through them for
// games, and the copy of the one being started. All of it waits on the
// network, so each runs on a thread of its own; update() hears the ends.
// The app makes one and lends it to the looks (app::Context::network).

#pragma once

#include "orion/shares.hpp"

#include <atomic>
#include <cstdint>
#include <functional>
#include <string>
#include <thread>
#include <utility>
#include <vector>

namespace hui::looks
{

class Network
{
  public:
    using Copy = std::function<bool(
        const std::string &url, const std::string &path, std::atomic<std::uint64_t> *done,
        std::atomic<std::uint64_t> *size, const std::atomic<bool> *cancel, std::string *error)>;
    // How it reaches the network; the tests hand in their own.
    struct Ways
    {
        orion::SmbLister list;
        orion::DriveFinder::FindServers find;
        orion::DriveFinder::ListShares shares;
        Copy copy;
        // Whether the emulator could open the drive itself (sys::smb_opens_plain).
        std::function<bool(const std::string &url, std::string *error)> direct = {};
    };

    Network(std::string state_dir, Ways ways);
    ~Network();
    Network(const Network &) = delete;
    Network &operator=(const Network &) = delete;

    // Every frame: takes what the threads finished.
    void update();
    // Grows whenever what a page would show changed.
    int revision() const
    {
        return revision_;
    }

    const std::vector<orion::Share> &drives() const
    {
        return drives_;
    }
    // Why a drive could not be read the last time; empty when it was.
    std::string problem(const std::string &id) const;
    // The drive's id (the one it has, when it was there already); "" when it
    // could not be saved.
    std::string add(orion::Share drive, const std::string &password = "");
    // One of folders(), signed in to as they were asked for.
    std::string add_folder(const std::string &name);
    // Another user for a drive (as typed, "PC\\user" too; empty: a guest).
    bool sign_in(const std::string &id, const std::string &user, const std::string &password);
    // Its games leave the list and the copies made of them are deleted.
    void remove(const std::string &id);
    // The drives were changed elsewhere (the phone's page): read again.
    void reload();

    // Looks through every drive for games.
    void look();
    bool looking() const
    {
        return looking_;
    }
    // True once after a look: the library is to be scanned again.
    bool take_games_changed()
    {
        return std::exchange(games_changed_, false);
    }

    // The machines sharing folders around the console's own address, then
    // the folders one of them shares with that user (empty: a guest).
    void find(const std::string &own);
    void open_server(const std::string &address, const std::string &user = "",
                     const std::string &password = "");
    bool finding() const
    {
        return finding_;
    }
    const std::vector<sys::SmbServer> &servers() const
    {
        return servers_;
    }
    const std::string &server() const
    {
        return server_;
    }
    const std::vector<std::string> &folders() const
    {
        return folders_;
    }
    const std::string &find_error() const
    {
        return find_error_;
    }

    // One game made ready to start: read where it is when its emulator can
    // (`may_stream`) and the drive lets it in, else copied here.
    enum class CopyState
    {
        none,
        copying,
        direct, // nothing was copied: start it from the drive
        done,
        failed,
    };
    void ready(const std::string &url, const std::string &path, bool may_stream);
    void cancel_copy();
    CopyState copy_state() const
    {
        return copy_state_;
    }
    const std::string &copy_error() const
    {
        return copy_error_;
    }
    bool copying() const
    {
        return copy_running_.load();
    }
    // "43% of 120 MB"; "Waiting for an answer…" before it starts.
    std::string copy_text() const;

  private:
    void start_copy();

    std::string state_dir_;
    Ways ways_;
    std::vector<orion::Share> drives_;
    orion::ShareScan scan_;
    orion::DriveFinder finder_;
    std::vector<std::pair<std::string, std::string>> problems_;
    std::vector<sys::SmbServer> servers_;
    std::string server_;
    orion::Share asking_as_; // who folders_ were asked for as
    std::string asking_password_;
    std::vector<std::string> folders_;
    std::string find_error_;
    bool finding_ = false; // until the finder's answer was taken
    bool looking_ = false; // until the last look asked for was heard
    bool look_again_ = false;
    bool games_changed_ = false;
    int revision_ = 0;

    std::thread copier_;
    std::atomic<bool> copy_running_{false};
    std::atomic<bool> copy_cancel_{false};
    std::atomic<std::uint64_t> copy_done_{0};
    std::atomic<std::uint64_t> copy_size_{0};
    std::string copier_error_; // the thread's, read once it ended
    bool copier_ok_ = false;
    bool copier_direct_ = false;
    std::string copy_url_;
    std::string copy_path_;
    bool may_stream_ = false;
    bool copy_started_ = false; // the thread is on copy_url_, not one stopped
    CopyState copy_state_ = CopyState::none;
    std::string copy_error_;
};

// Deletes the copies made of the drives' games, by the list of what is on
// them: anything else in those folders stays. A copy is for one sitting; the
// app calls this as it opens, when no game is running.
void clear_copies(const std::string &state_dir);

// Where a file of a network drive comes from, and whether it is still to be
// copied: nothing at its place yet.
bool to_copy(const std::string &remote, const std::string &path);
// The name of the drive a file comes from ("ROMs"); empty when unknown.
std::string drive_of(const Network &network, const std::string &remote);
// The games that show of a drive.
int games_of(const library::Library &library, const std::string &id);
// Why a drive did not open, in plain words.
std::string plain_problem(const std::string &problem);
// "512 KB", "120 MB", "1.4 GB".
std::string size_text(std::uint64_t bytes);

} // namespace hui::looks
