// Dashboard looks - The song of the game in focus, as the console's home screen plays it.
// Copyright (C) 2026 mfrafael
// SPDX-License-Identifier: GPL-3.0-or-later

#include "looks/title_song.hpp"

#include "core/save_file.hpp"
#include "orion/local_ftp.hpp"
#include "orion/registered_titles.hpp"
#include "platform/ps5/system.hpp"

#include <sys/stat.h>

namespace hui::looks
{

namespace
{

// Games passed over on the way to another stay silent.
constexpr float kRest = 0.8f;
constexpr std::size_t kMostBytes = 16u << 20;

bool exists(const std::string &file)
{
    struct stat info = {};
    return ::stat(file.c_str(), &info) == 0;
}

} // namespace

TitleSong::~TitleSong()
{
    wait();
}

void TitleSong::wait()
{
    if (worker_.joinable())
        worker_.join();
}

std::string TitleSong::song_of(const app::Context &context, const library::Title &title)
{
    if (const auto known = known_.find(title.id); known != known_.end())
        return known->second;
    const std::string folder = context.library.state_dir + "/sounds";
    const std::string copy = folder + "/" + title.id + ".at9";
    std::string song;
    if (exists(copy))
        song = copy;
    else if (const std::string own = title.path + "/sce_sys/snd0.at9";
             !title.path.empty() && exists(own))
        song = own;
    else if (asked_ != title.id)
    {
        if (running_.load() || (source_ == nullptr && !sys::on_console()))
            return {}; // another's copy is on its way; asked for after it
        wait();
        asked_ = title.id;
        running_ = true;
        const int port = orion::ftp_port_of(context.library.state_dir, 2121);
        worker_ = std::thread(
            [this, folder, copy, port, source = source_, id = title.id]
            {
                const std::string path = "/user/appmeta/" + id + "/snd0.at9";
                std::string bytes;
                bool read = false;
                if (source != nullptr)
                    read = source(path, &bytes);
                else if (orion::LocalFtp ftp; ftp.open(port))
                    read = ftp.get(path, kMostBytes, &bytes);
                if (read && !bytes.empty())
                {
                    ::mkdir(folder.c_str(), 0755);
                    save::write_atomic(copy, bytes);
                }
                running_ = false;
            });
        return {};
    }
    else if (running_.load())
        return {};
    // Settled for this run of the app: a game without one is asked about
    // again at the next start.
    known_[title.id] = song;
    return song;
}

void TitleSong::update(app::Context &context, const library::Title *title, float dt)
{
    const bool wanted = title != nullptr && !title->is_rom() && context.settings.title_volume > 0;
    if (!wanted || title->id != focus_)
    {
        focus_ = wanted ? title->id : std::string();
        rested_ = 0.0f;
        context.title_music.clear();
        return;
    }
    rested_ += dt;
    if (rested_ >= kRest)
        context.title_music = song_of(context, *title);
}

} // namespace hui::looks
