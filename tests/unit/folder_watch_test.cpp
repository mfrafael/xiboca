// Dashboard looks - Whether the games' folders changed, and the games that came and went.
// Copyright (C) 2026 mfrafael
// SPDX-License-Identifier: GPL-3.0-or-later

#include "library/folder_watch.hpp"

#include "library/emulators.hpp"

#include <gtest/gtest.h>

#include <chrono>
#include <filesystem>
#include <fstream>
#include <thread>

namespace hui
{
namespace
{

namespace fs = std::filesystem;

class FolderWatchTest : public testing::Test
{
  protected:
    void SetUp() override
    {
        root_ = testing::TempDir() + "folder-watch";
        fs::remove_all(root_);
        fs::create_directories(root_ + "/gba");
        write("gba/old.gba", 10);
        // Dates of a while ago: a change right after these would share theirs.
        const auto before = fs::file_time_type::clock::now() - std::chrono::hours(1);
        for (const char *folder : {"/gba", ""})
            fs::last_write_time(root_ + folder, before);
    }
    void TearDown() override
    {
        fs::remove_all(root_);
    }
    void write(const std::string &name, int size)
    {
        std::ofstream(root_ + "/" + name, std::ios::app) << std::string(size, 'x');
    }
    std::string root_;
};

TEST_F(FolderWatchTest, NothingNewIsNoChange)
{
    library::FolderWatch watch({root_, root_ + "/missing"});
    EXPECT_EQ(watch.folders(), 3);
    EXPECT_FALSE(watch.look());
    EXPECT_FALSE(watch.look());
}

TEST_F(FolderWatchTest, ANewGameIsToldOnceItHasStoppedGrowing)
{
    library::FolderWatch watch({root_});
    write("gba/new.gba", 10);
    EXPECT_FALSE(watch.look());
    write("gba/new.gba", 10); // the copy goes on
    EXPECT_FALSE(watch.look());
    EXPECT_TRUE(watch.look());
    EXPECT_FALSE(watch.look());
}

TEST_F(FolderWatchTest, AGameDeletedIsAChange)
{
    library::FolderWatch watch({root_});
    fs::remove(root_ + "/gba/old.gba");
    EXPECT_FALSE(watch.look());
    EXPECT_TRUE(watch.look());
}

TEST_F(FolderWatchTest, ANewSystemsFolderIsWatchedToo)
{
    library::FolderWatch watch({root_});
    fs::create_directories(root_ + "/snes");
    write("snes/new.sfc", 10);
    EXPECT_FALSE(watch.look());
    write("snes/new.sfc", 10);
    EXPECT_FALSE(watch.look());
    EXPECT_TRUE(watch.look());
    write("snes/other.sfc", 10);
    EXPECT_FALSE(watch.look());
    EXPECT_TRUE(watch.look());
}

TEST_F(FolderWatchTest, TheWatcherTellsOnItsOwnThreadAndStops)
{
    library::FolderWatcher watcher;
    watcher.start({root_}, 5);
    std::this_thread::sleep_for(std::chrono::milliseconds(50));
    EXPECT_FALSE(watcher.take_changed());
    write("gba/new.gba", 10);
    bool told = false;
    for (int i = 0; i < 400 && !told; ++i)
    {
        std::this_thread::sleep_for(std::chrono::milliseconds(5));
        told = watcher.take_changed();
    }
    EXPECT_TRUE(told);
    watcher.stop();
}

library::Title rom(const char *id, std::uint32_t texture = 0)
{
    library::Title title;
    title.id = id;
    title.system = "Nintendo - Game Boy Advance";
    title.texture = texture;
    return title;
}

TEST(AdoptGames, TheNewJoinTheGoneLeaveAndTheRestKeepTheirPictures)
{
    library::Library shown;
    library::Title own;
    own.id = "PPSA90101";
    own.texture = 1;
    shown.titles = {own, rom("a", 2), rom("b", 3)};
    shown.titles[2].blur_texture = 4;
    library::Library fresh;
    fresh.titles = {rom("a"), rom("c")};
    fresh.titles[0].launcher = "PPSA99169";
    fresh.emulator.systems.push_back({"Nintendo - Game Boy Advance", "GBA", {}, 2});
    std::vector<std::uint32_t> released;
    EXPECT_TRUE(library::adopt_games(shown, std::move(fresh), &released));
    ASSERT_EQ(shown.titles.size(), 3u);
    EXPECT_EQ(shown.titles[0].texture, 1u);
    EXPECT_EQ(shown.titles[1].id, "a");
    EXPECT_EQ(shown.titles[1].texture, 2u);
    EXPECT_EQ(shown.titles[1].launcher, "PPSA99169");
    EXPECT_EQ(shown.titles[2].id, "c");
    EXPECT_EQ(released, (std::vector<std::uint32_t>{3, 4}));
    EXPECT_EQ(shown.emulator.systems.size(), 1u);
}

library::Title disc(const std::string &file)
{
    library::Title title = rom(file.c_str());
    title.system = "Sony - PlayStation";
    title.launcher = "RA";
    title.name = library::rom_display_name(file);
    title.path = "/content/psx/" + file;
    title.rom = "/app0/" + file;
    return title;
}

TEST(JoinDiscs, TheDiscsOfAGameAreOneTitle)
{
    std::vector<library::Title> roms = {
        disc("Solid (USA) (Disc 2) (Rev 1).chd"),  disc("Solid (USA) (Disc 1) (Rev 1).chd"),
        disc("Alert (USA) (Disc 1) (Allies).chd"), disc("Alert (USA) (Disc 2) (Soviet).chd"),
        disc("Alone (USA) (Disc 1).chd"),          disc("Crash (USA).chd"),
        disc("Solid (Europe) (Disc 1).chd")};
    EXPECT_EQ(library::join_discs(roms), 2);
    ASSERT_EQ(roms.size(), 5u);
    EXPECT_EQ(roms[0].id, "Solid (USA) (Disc 1) (Rev 1).chd");
    ASSERT_EQ(roms[0].discs.size(), 2u);
    EXPECT_EQ(roms[0].discs[0].label, "Disc 1");
    EXPECT_EQ(roms[0].discs[1].label, "Disc 2");
    EXPECT_EQ(roms[0].discs[1].rom, "/app0/Solid (USA) (Disc 2) (Rev 1).chd");
    ASSERT_EQ(roms[1].discs.size(), 2u);
    EXPECT_EQ(roms[1].discs[1].label, "Disc 2 (Soviet)");
    for (const std::size_t at : {2u, 3u, 4u})
        EXPECT_TRUE(roms[at].discs.empty()) << at;
}

TEST(AdoptGames, AnotherDiscThatCameJoinsItsGame)
{
    library::Library shown;
    shown.titles = {disc("Solid (Disc 1).chd")};
    library::Library fresh;
    fresh.titles = {disc("Solid (Disc 1).chd"), disc("Solid (Disc 2).chd")};
    library::join_discs(fresh.titles);
    std::vector<std::uint32_t> released;
    EXPECT_TRUE(library::adopt_games(shown, std::move(fresh), &released));
    ASSERT_EQ(shown.titles.size(), 1u);
    EXPECT_EQ(shown.titles[0].discs.size(), 2u);
}

// The drive's list came with the sizes and dates after the game was shown.
TEST(AdoptGames, AGameOnADriveTakesItsSizeAndDate)
{
    library::Library shown;
    shown.titles = {rom("a")};
    shown.titles[0].remote = "smb://s1/gba/a.gba";
    library::Library fresh = shown;
    fresh.titles[0].remote_bytes = 42;
    fresh.titles[0].added = 1790000000;
    std::vector<std::uint32_t> released;
    EXPECT_TRUE(library::adopt_games(shown, std::move(fresh), &released));
    EXPECT_EQ(shown.titles[0].remote_bytes, 42u);
    EXPECT_EQ(shown.titles[0].added, 1790000000);
}

TEST(AdoptGames, TheSameGamesChangeNothing)
{
    library::Library shown;
    shown.titles = {rom("a", 2)};
    library::Library fresh;
    fresh.titles = {rom("a")};
    std::vector<std::uint32_t> released;
    EXPECT_FALSE(library::adopt_games(shown, std::move(fresh), &released));
    EXPECT_EQ(shown.titles[0].texture, 2u);
    EXPECT_TRUE(released.empty());
}

} // namespace
} // namespace hui
