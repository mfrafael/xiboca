// Dashboard looks - Tests for the song of the game in focus (looks/title_song.hpp).
// Copyright (C) 2026 mfrafael
// SPDX-License-Identifier: GPL-3.0-or-later

#include "concept_fixture.hpp"

#include "looks/title_song.hpp"

#include <gtest/gtest.h>

#include <sys/stat.h>

#include <cstdio>
#include <cmath>
#include <string>
#include <vector>

namespace hui
{
namespace
{

class LooksTitleSongTest : public testing::ConceptFixture
{
  protected:
    void SetUp() override
    {
        library_.state_dir = ::testing::TempDir() + "xiboca-songs";
        ::mkdir(library_.state_dir.c_str(), 0755);
        game_.id = "PPSA00001";
        other_.id = "PPSA00002";
        rom_.id = "rom-1";
        rom_.system = "Nintendo - Game Boy";
        copy_ = library_.state_dir + "/sounds/PPSA00001.at9";
        std::remove(copy_.c_str());
        song_.set_source(
            [this](const std::string &path, std::string *bytes)
            {
                asked_.push_back(path);
                *bytes = "song";
                return path == "/user/appmeta/PPSA00001/snd0.at9";
            });
    }
    std::string rest(const library::Title &title, float seconds = 1.0f)
    {
        const int steps = static_cast<int>(std::lround(seconds * 10.0f));
        for (int step = 0; step < steps; ++step)
            song_.update(context_, &title, 0.1f);
        song_.wait();
        song_.update(context_, &title, 0.1f);
        return context_.title_music;
    }

    library::Title game_, other_, rom_;
    std::string copy_;
    std::vector<std::string> asked_;
    looks::TitleSong song_;
};

TEST_F(LooksTitleSongTest, PlaysOnceTheFocusRestsAndIsFetchedOnce)
{
    song_.update(context_, &game_, 0.1f);
    EXPECT_EQ(rest(game_, 0.3f), "");
    EXPECT_TRUE(asked_.empty());
    EXPECT_EQ(rest(game_), copy_);
    song_.update(context_, &other_, 0.1f);
    EXPECT_EQ(context_.title_music, "");
    EXPECT_EQ(rest(game_), copy_);
    EXPECT_EQ(asked_.size(), 1u);
}

TEST_F(LooksTitleSongTest, AGameWithoutOneIsSilentAndNotAskedAgain)
{
    EXPECT_EQ(rest(other_), "");
    EXPECT_EQ(rest(other_), "");
    EXPECT_EQ(asked_.size(), 1u);
}

TEST_F(LooksTitleSongTest, EmulatorsGamesAndTheVolumeOffAreSilent)
{
    EXPECT_EQ(rest(rom_), "");
    context_.settings.title_volume = 0;
    EXPECT_EQ(rest(game_), "");
    EXPECT_TRUE(asked_.empty());
}

TEST_F(LooksTitleSongTest, TurnedOffWhileItPlaysItStops)
{
    EXPECT_EQ(rest(game_), copy_);
    context_.settings.title_volume = 0;
    song_.update(context_, &game_, 0.1f);
    EXPECT_EQ(context_.title_music, "");
}

} // namespace
} // namespace hui
