// Dashboard looks - The song of the game in focus, as the console's home screen plays it.
// Copyright (C) 2026 mfrafael
// SPDX-License-Identifier: GPL-3.0-or-later
//
// A console game has one, sce_sys/snd0.at9: in its own folder, or in the
// system's copy of its pictures, which only the console's FTP server reads
// (orion/local_ftp.hpp). That one is kept in <state>/sounds, asked for once.

#pragma once

#include "app/concept.hpp"

#include <atomic>
#include <functional>
#include <map>
#include <string>
#include <thread>
#include <utility>

namespace hui::looks
{

// Reads a file of the system's into bytes; false when it cannot.
using SystemFile = std::function<bool(const std::string &path, std::string *bytes)>;

class TitleSong
{
  public:
    TitleSong() = default;
    ~TitleSong();
    TitleSong(const TitleSong &) = delete;
    TitleSong &operator=(const TitleSong &) = delete;

    // Every frame: sets Context::title_music to the title's song once the
    // focus has rested on it; empty with no title, or none of its own.
    void update(app::Context &context, const library::Title *title, float dt);
    // In place of the console's FTP server (tests).
    void set_source(SystemFile source)
    {
        source_ = std::move(source);
    }
    // For the copy being fetched (tests).
    void wait();

  private:
    std::string song_of(const app::Context &context, const library::Title &title);

    std::string focus_;
    float rested_ = 0.0f;
    std::map<std::string, std::string> known_; // by title id; "" has none
    SystemFile source_;
    std::string asked_; // the title being fetched
    std::thread worker_;
    std::atomic<bool> running_{false};
};

} // namespace hui::looks
