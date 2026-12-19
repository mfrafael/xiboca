// Dashboard looks - Games on network drives: listed, and copied here to play.
// Copyright (C) 2026 mfrafael
// SPDX-License-Identifier: GPL-3.0-or-later

#include "looks/network.hpp"

#include "core/i18n.hpp"
#include "core/save_file.hpp"
#include "orion/steamgriddb.hpp"
#include "library/emulators.hpp"

#include <algorithm>
#include <cstdio>
#include <unordered_set>

#include <sys/stat.h>
#include <unistd.h>

namespace hui::looks
{

using i18n::tr;
using i18n::trf;

namespace
{

std::string folder_of(const std::string &state_dir, const std::string &id)
{
    return state_dir + "/shares/" + id;
}

std::string name_of(const std::string &path)
{
    const std::size_t slash = path.rfind('/');
    return slash == std::string::npos ? path : path.substr(slash + 1);
}

// The files under a folder, two levels down as games are copied:
// <id>/<system>/<game>.
void gather(const std::string &folder, int depth, std::vector<std::string> *files)
{
    for (const save::DirectoryEntry &entry : save::list_directory(folder))
    {
        const std::string path = folder + "/" + entry.name;
        if (!entry.directory)
            files->push_back(path);
        else if (depth > 0 && entry.name != "." && entry.name != "..")
            gather(path, depth - 1, files);
    }
}

} // namespace

void clear_copies(const std::string &state_dir)
{
    const std::vector<orion::Share> drives = orion::load_shares(state_dir);
    std::vector<std::string> files;
    for (const orion::Share &drive : drives)
        gather(folder_of(state_dir, drive.id), 1, &files);
    // What the last start staged for RetroArch, a password among it.
    ::unlink((state_dir + "/retroarch-smb.cfg").c_str());
    if (files.empty())
        return;
    std::string list;
    save::read_file(state_dir + "/share-games.tsv", &list, 16u << 20);
    std::unordered_set<std::string> games;
    for (const library::RemoteGame &game :
         orion::share_remote_games(orion::read_share_files(list), drives, state_dir))
        games.insert(game.path);
    for (const std::string &file : files)
    {
        const bool part = file.ends_with(".part"); // one stopped half way
        if (games.count(part ? file.substr(0, file.size() - 5) : file) != 0)
            ::unlink(file.c_str());
    }
}

bool to_copy(const std::string &remote, const std::string &path)
{
    struct stat info{};
    return remote.rfind(orion::kShareScheme, 0) == 0 && ::stat(path.c_str(), &info) != 0;
}

std::string drive_of(const Network &network, const std::string &remote)
{
    if (remote.rfind(orion::kShareScheme, 0) != 0)
        return "";
    const std::string rest = remote.substr(orion::kShareScheme.size());
    const std::string id = rest.substr(0, rest.find('/'));
    for (const orion::Share &drive : network.drives())
    {
        if (drive.id == id)
            return drive.share;
    }
    return "";
}

std::string size_text(std::uint64_t bytes)
{
    char text[32];
    if (bytes >= 1000000000u)
        std::snprintf(text, sizeof(text), "%.1f GB", static_cast<double>(bytes) / 1e9);
    else if (bytes >= 1000000u)
        std::snprintf(text, sizeof(text), "%.0f MB", static_cast<double>(bytes) / 1e6);
    else
        std::snprintf(text, sizeof(text), "%.0f KB", static_cast<double>(bytes) / 1e3);
    return text;
}

Network::Network(std::string state_dir, Ways ways)
    : state_dir_(std::move(state_dir)), ways_(std::move(ways)),
      drives_(orion::load_shares(state_dir_)), scan_(ways_.list), finder_(ways_.find, ways_.shares)
{
}

Network::~Network()
{
    copy_cancel_ = true;
    if (copier_.joinable())
        copier_.join();
}

void Network::update()
{
    orion::ShareScan::Result looked;
    if (scan_.take_finished(&looked))
    {
        problems_ = std::move(looked.failed);
        for (const auto &[id, error] : problems_)
            orion::log_share(state_dir_, "look: " + id + ": " + error);
        orion::log_share(state_dir_, "look: " + std::to_string(looked.files) + " files on " +
                                         std::to_string(looked.shares) + " drives");
        looking_ = false;
        games_changed_ = true;
        ++revision_;
    }
    if (look_again_ && !scan_.running())
    {
        look_again_ = false;
        looking_ = true;
        scan_.start(drives_, state_dir_);
        ++revision_;
    }
    orion::DriveFinder::Result found;
    if (finder_.take_finished(&found))
    {
        finding_ = false;
        if (found.servers_asked)
            servers_ = std::move(found.servers);
        else
            folders_ = std::move(found.shares);
        find_error_ = std::move(found.error);
        if (!found.trace.empty())
            orion::log_share(state_dir_, "search: " + found.trace);
        ++revision_;
    }
    if (copy_state_ == CopyState::copying && !copy_running_.load())
    {
        if (!copy_started_)
            start_copy(); // the one stopped before it has ended
        else
        {
            copier_.join();
            copy_state_ = copier_direct_ ? CopyState::direct
                          : copier_ok_   ? CopyState::done
                                         : CopyState::failed;
            const char *hint = orion::share_hint(copier_error_);
            copy_error_ = *hint != '\0'            ? tr(hint)
                          : copy_size_.load() == 0 ? tr("it did not answer. Is the computer on?")
                                                   : copier_error_;
            orion::log_share(state_dir_, "game " + name_of(copy_path_) + ": " +
                                             (copier_direct_ ? std::string("from the drive")
                                              : copier_ok_   ? size_text(copy_done_.load())
                                                             : copier_error_));
            ++revision_;
        }
    }
}

std::string Network::problem(const std::string &id) const
{
    for (const auto &[failed, error] : problems_)
    {
        if (failed == id)
            return error.empty() ? tr("no answer") : error;
    }
    return "";
}

std::string Network::add(orion::Share drive, const std::string &password)
{
    for (const orion::Share &one : drives_)
    {
        if (one.server == drive.server && one.share == drive.share && one.folder == drive.folder)
        {
            const std::string id = one.id;
            // There already; a user given now is the one it signs in as.
            if (!drive.user.empty())
                sign_in(id, drive.domain.empty() ? drive.user : drive.domain + "\\" + drive.user,
                        password);
            return id;
        }
    }
    std::vector<orion::Share> drives = drives_;
    const std::string id = orion::add_share(drives, std::move(drive)).id;
    if (!orion::save_shares(state_dir_, drives))
        return "";
    orion::write_service_key(state_dir_, orion::share_password_key(id), password);
    drives_ = std::move(drives);
    look();
    return id;
}

std::string Network::add_folder(const std::string &name)
{
    orion::Share drive = asking_as_;
    drive.server = server_;
    drive.share = name;
    return add(std::move(drive), asking_password_);
}

bool Network::sign_in(const std::string &id, const std::string &user, const std::string &password)
{
    std::vector<orion::Share> drives = drives_;
    const auto at = std::find_if(drives.begin(), drives.end(),
                                 [&](const orion::Share &drive) { return drive.id == id; });
    if (at == drives.end())
        return false;
    orion::set_share_user(&*at, user);
    if (!orion::save_shares(state_dir_, drives))
        return false;
    orion::write_service_key(state_dir_, orion::share_password_key(id), password);
    drives_ = std::move(drives);
    look();
    return true;
}

void Network::remove(const std::string &id)
{
    // A drive added later may get the same id: no copy of this one stays.
    clear_copies(state_dir_);
    std::vector<orion::Share> drives = drives_;
    std::erase_if(drives, [&](const orion::Share &drive) { return drive.id == id; });
    if (drives.size() == drives_.size() || !orion::save_shares(state_dir_, drives))
        return;
    orion::write_service_key(state_dir_, orion::share_password_key(id), "");
    drives_ = std::move(drives);
    std::erase_if(problems_, [&](const auto &problem) { return problem.first == id; });
    look();
}

void Network::reload()
{
    drives_ = orion::load_shares(state_dir_);
    look();
}

void Network::look()
{
    ++revision_;
    looking_ = true;
    if (!scan_.start(drives_, state_dir_))
        look_again_ = true; // the one under way had the drives before this
}

void Network::find(const std::string &own)
{
    servers_.clear();
    folders_.clear();
    server_.clear();
    find_error_.clear();
    finding_ = finder_.find(own, state_dir_) || finding_;
    ++revision_;
}

void Network::open_server(const std::string &address, const std::string &user,
                          const std::string &password)
{
    folders_.clear();
    find_error_.clear();
    server_ = address;
    asking_as_ = {};
    asking_as_.server = address;
    orion::set_share_user(&asking_as_, user);
    asking_password_ = password;
    finding_ = finder_.list(orion::share_login_with(asking_as_, password)) || finding_;
    ++revision_;
}

void Network::ready(const std::string &url, const std::string &path, bool may_stream)
{
    may_stream_ = may_stream;
    copy_url_ = url;
    copy_path_ = path;
    copy_started_ = false;
    copy_error_.clear();
    copy_done_ = copy_size_ = 0;
    copy_state_ = CopyState::copying;
    if (!copy_running_.load())
        start_copy();
}

void Network::start_copy()
{
    if (copier_.joinable())
        copier_.join();
    copy_started_ = true;
    copy_cancel_ = false;
    copy_done_ = copy_size_ = 0;
    copy_running_ = true;
    copier_ = std::thread(
        [this, url = copy_url_, path = copy_path_, may_stream = may_stream_]()
        {
            copier_error_.clear();
            copier_direct_ = may_stream && ways_.direct && ways_.direct(url, &copier_error_);
            // One that does not answer at all (the computer is off) is not
            // asked a second time.
            if (may_stream && !copier_direct_ && !copier_error_.empty() &&
                copier_error_.find("STATUS_") == std::string::npos)
                copier_ok_ = false;
            else
                copier_ok_ = copier_direct_ || ways_.copy(url, path, &copy_done_, &copy_size_,
                                                          &copy_cancel_, &copier_error_);
            copy_running_ = false;
        });
}

void Network::cancel_copy()
{
    copy_cancel_ = true;
    copy_state_ = CopyState::none;
}

std::string Network::copy_text() const
{
    const std::uint64_t size = copy_size_.load();
    const std::uint64_t done = copy_done_.load();
    if (size == 0)
        return tr("Waiting for an answer…");
    const int percent = static_cast<int>(std::min<std::uint64_t>(100, done * 100 / size));
    return trf("{0}% of {1}", {std::to_string(percent), size_text(size)});
}

} // namespace hui::looks
