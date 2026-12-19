// Dashboard looks - Tests for games on network drives (looks/network.hpp, Settings, Network).
// Copyright (C) 2026 mfrafael
// SPDX-License-Identifier: GPL-3.0-or-later

#include "concept_fixture.hpp"

#include "core/save_file.hpp"
#include "library/emulators.hpp"
#include "looks/launch.hpp"
#include "looks/more.hpp"
#include "looks/network.hpp"
#include "looks/settings_screen.hpp"
#include "looks/typing.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstdio>
#include <memory>
#include <string>
#include <thread>
#include <vector>

namespace hui
{
namespace
{

constexpr const char *kGba = "Nintendo - Game Boy Advance";

library::Emulator gba_player()
{
    library::EmulatorApp retroarch;
    retroarch.key = "retroarch";
    retroarch.name = "RetroArch";
    retroarch.title_id = "PPSA00021";
    library::Emulator emulator;
    emulator.apps = {retroarch};
    emulator.cores = {{"one_libretro.so", "One", {kGba}, {"gba"}},
                      {"arcade_libretro.so", "Arcade", {"MAME"}, {"zip"}}};
    emulator.systems = {{kGba, "GBA", {"one_libretro.so"}, 0}};
    return emulator;
}

TEST(NetworkFolders, AreNamedAsPeopleNameThem)
{
    const library::Emulator none;
    const std::pair<const char *, const char *> names[] = {
        {"Nintendo GBA", kGba},
        {"Game Boy Advance", kGba},
        {"gba", kGba},
        {"Nintendo Game Boy Color", "Nintendo - Game Boy Color"},
        {"Nintendo NES", "Nintendo - Nintendo Entertainment System"},
        {"Nintendo SNES", "Nintendo - Super Nintendo Entertainment System"},
        {"Nintendo 64", "Nintendo - Nintendo 64"},
        {"Nintendo DS", "Nintendo - Nintendo DS"},
        {"Nintendo 3DS", "Nintendo - Nintendo 3DS"},
        {"Nintendo GameCube", "Nintendo - GameCube"},
        {"Nintendo Wii", "Nintendo - Wii"},
        {"Nintendo Wii U", "Nintendo - Wii U"},
        {"Sega Genesis", "Sega - Mega Drive - Genesis"},
        {"Mega Drive", "Sega - Mega Drive - Genesis"},
        {"Sega Master System", "Sega - Master System - Mark III"},
        {"Sega CD", "Sega - Mega-CD - Sega CD"},
        {"Sega 32x", "Sega - 32X"},
        {"Sega Game Gear", "Sega - Game Gear"},
        {"Sega Saturn", "Sega - Saturn"},
        {"Sega Dreamcast", "Sega - Dreamcast"},
        {"Sony Playstation", "Sony - PlayStation"},
        {"Sony Playstation 2", "Sony - PlayStation 2"},
        {"Sony PSP", "Sony - PlayStation Portable"},
        {"Microsoft Xbox", "Microsoft - Xbox"},
        {"Microsoft Xbox 360", "Microsoft - Xbox 360"},
        {"Atari 2600", "Atari - 2600"},
        {"Holiday photos", ""},
        {"Nintendo", ""},
        {"", ""},
    };
    for (const auto &[folder, system] : names)
        EXPECT_EQ(library::system_of_folder(folder, none), system) << folder;
}

library::RemoteGame on_drive(const std::string &folder, const std::string &file)
{
    library::RemoteGame game;
    game.system_folder = folder;
    game.name = library::rom_display_name(file);
    game.path = "/state/shares/s1/" + folder + "/" + file;
    game.remote = "smb://s1/" + folder + "/" + file;
    game.filtered = true;
    return game;
}

TEST(NetworkGames, OnlyWhatSomethingHerePlaysIsListed)
{
    library::Emulator emulator = gba_player();
    std::vector<library::Title> roms;
    library::add_remote_games(
        emulator,
        {on_drive("Nintendo GBA", "Tin Orchard.gba"), on_drive("Nintendo GBA", "Moon Garden.7z"),
         on_drive("Nintendo GBA", "desktop.ini"), on_drive("Nintendo GBA", "Comet Run.m3u"),
         on_drive("Microsoft Xbox", "Paper Fleet.iso"), on_drive("Arcade", "tinorch.zip")},
        &roms);
    std::vector<std::string> names;
    for (const library::Title &rom : roms)
        names.push_back(rom.name);
    // The arcade folder does not say which set: the MAME core here takes it.
    EXPECT_EQ(names, (std::vector<std::string>{"Moon Garden", "Tin Orchard", "tinorch"}));
}

TEST(NetworkGames, DiscsOnADriveAreOneGameEachWithItsOwnSource)
{
    std::vector<library::Title> roms;
    for (const char *file : {"Tin Orchard (USA) (Disc 1).chd", "Tin Orchard (USA) (Disc 2).chd"})
    {
        library::Title rom;
        rom.name = "Tin Orchard";
        rom.system = "Sony - PlayStation";
        rom.path = rom.rom = std::string("/state/shares/s1/psx/") + file;
        rom.remote = std::string("smb://s1/psx/") + file;
        rom.remote_bytes = 300;
        roms.push_back(rom);
    }
    EXPECT_EQ(library::join_discs(roms), 1);
    ASSERT_EQ(roms.size(), 1u);
    ASSERT_EQ(roms[0].discs.size(), 2u);
    EXPECT_EQ(roms[0].discs[1].remote, "smb://s1/psx/Tin Orchard (USA) (Disc 2).chd");
    EXPECT_EQ(roms[0].discs[1].remote_bytes, 300u);
}

TEST(NetworkGames, AGameOnADriveBringsItsSizeAndDate)
{
    library::Emulator emulator = gba_player();
    library::RemoteGame game = on_drive("Nintendo GBA", "Moon Garden.gba");
    game.bytes = 4194304;
    game.added = 1790000000;
    std::vector<library::Title> roms;
    ASSERT_EQ(library::add_remote_games(emulator, {game}, &roms), 1);
    EXPECT_EQ(roms[0].remote_bytes, 4194304u);
    EXPECT_EQ(roms[0].added, 1790000000);
}

// A network of the test's own: one drive, "ROMs", whose copies take what the
// test says.
class NetworkTest : public testing::ConceptFixture
{
  protected:
    void SetUp() override
    {
        const ::testing::TestInfo *info = ::testing::UnitTest::GetInstance()->current_test_info();
        library_.state_dir = ::testing::TempDir() + "network-" + info->name();
        ASSERT_TRUE(save::ensure_directory(library_.state_dir));
        for (const char *file : {"/shares.json", "/share-games.tsv"})
            std::remove((library_.state_dir + file).c_str());
        orion::Share drive;
        drive.id = "s1";
        drive.server = "192.0.2.20";
        drive.share = "ROMs";
        ASSERT_TRUE(orion::save_shares(library_.state_dir, {drive}));
        library_.titles.clear();
        library_.emulator = gba_player();
        library::Title rom;
        rom.id = "rom-000000000001";
        rom.name = "Tin Orchard";
        rom.system = kGba;
        rom.path = rom.rom = path();
        rom.remote = "smb://s1/gba/Tin Orchard.gba";
        rom.launcher = "PPSA00021";
        library_.titles.push_back(rom);
        std::remove(path().c_str());
        network_ = std::make_unique<looks::Network>(
            library_.state_dir,
            looks::Network::Ways{
                [this](const sys::SmbLogin &, const std::string &, int, std::size_t,
                       std::vector<sys::SmbEntry> *entries, std::string *error)
                {
                    *error = "Connection timed out";
                    entries->push_back({"gba/Tin Orchard.gba", false, 4});
                    return answers_.load();
                },
                [](const std::string &, std::string *,
                   const std::function<void(const std::string &)> &)
                { return std::vector<sys::SmbServer>{{"192.0.2.30", "MEDIA-PC"}}; },
                [this](const sys::SmbLogin &login, std::vector<std::string> *shares,
                       std::string *error)
                {
                    EXPECT_EQ(login.server, "192.0.2.30");
                    if (asks_user_ && (login.user != "g" || login.password != "g"))
                    {
                        *error = "STATUS_LOGON_FAILURE";
                        return false;
                    }
                    *shares = {"Games"};
                    return true;
                },
                [this](const std::string &url, const std::string &to,
                       std::atomic<std::uint64_t> *done, std::atomic<std::uint64_t> *size,
                       const std::atomic<bool> *cancel, std::string *error)
                {
                    ++copies_;
                    asked_ = url;
                    if (!answers_)
                    {
                        *error = "Connection timed out";
                        return false;
                    }
                    *size = 120000000;
                    *done = 51600000;
                    while (hold_ && !cancel->load())
                        std::this_thread::sleep_for(std::chrono::milliseconds(1));
                    if (cancel->load())
                        return false;
                    const std::string folder = to.substr(0, to.rfind('/'));
                    save::ensure_directory(library_.state_dir + "/shares");
                    save::ensure_directory(library_.state_dir + "/shares/s1");
                    save::ensure_directory(folder);
                    return save::write_atomic(to, "game").empty();
                },
                [this](const std::string &, std::string *error)
                {
                    *error = direct_error_;
                    return lets_in_.load();
                }});
        context_.network = network_.get();
        entry_.title = "Tin Orchard";
        entry_.title_at = 0;
    }
    void TearDown() override
    {
        context_.network = nullptr;
        network_.reset();
    }
    std::string path() const
    {
        return library_.state_dir + "/shares/s1/gba/Tin Orchard.gba";
    }
    // Until the network's threads did what `done` waits for.
    template <typename Done> bool wait(Done done)
    {
        for (int i = 0; i < 2000; ++i)
        {
            network_->update();
            if (done())
                return true;
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
        return false;
    }
    void frame(const InputFrame &input = InputFrame{})
    {
        feedback_.clear();
        network_->update();
        if (!screen_.update(context_, input, nullptr, 1.0f / 60.0f, feedback_))
            menu_.update(context_, input, &entry_, 1.0f / 60.0f, feedback_, launcher_);
    }
    bool played_error() const
    {
        return std::any_of(feedback_.cues.begin(), feedback_.cues.end(),
                           [](const audio::CueEvent &event)
                           { return event.cue == audio::Cue::error; });
    }
    int row(const std::string &label) const
    {
        for (int i = 0; i < screen_.row_count(); ++i)
        {
            if (screen_.row_label(i) == label)
                return i;
        }
        return -1;
    }
    // One key, the one the keyboard opens on, then Done.
    void type_g()
    {
        frame(press(Action::confirm));
        frame(press(Action::menu));
    }
    void press_row(const std::string &label)
    {
        for (int i = 0; i < 20 && screen_.row_label(screen_.focus()) != label; ++i)
            frame(nav(Direction::down));
        ASSERT_EQ(screen_.row_label(screen_.focus()), label);
        frame(press(Action::confirm));
    }

    std::atomic<bool> answers_{true};
    std::atomic<bool> hold_{false};
    std::atomic<bool> asks_user_{false}; // the computer lets no guest in
    std::atomic<bool> lets_in_{false};   // its emulator too
    std::string direct_error_ = "Tree Connect failed STATUS_ACCESS_DENIED";
    std::atomic<int> copies_{0};
    std::string asked_;
    std::unique_ptr<looks::Network> network_;
    looks::SettingsScreen screen_;
    looks::MoreMenu menu_;
    looks::Launcher launcher_;
    looks::Entry entry_;
};

TEST_F(NetworkTest, AGameOnADriveIsCopiedThenStarted)
{
    hold_ = true;
    launcher_.press(context_, entry_, feedback_);
    EXPECT_FALSE(launcher_.playing());
    frame();
    EXPECT_TRUE(menu_.is_open());
    ASSERT_TRUE(wait([&] { return network_->copy_text() == "43% of 120 MB"; }))
        << network_->copy_text();
    hold_ = false;
    ASSERT_TRUE(wait([&] { return network_->copy_state() == looks::Network::CopyState::done; }));
    EXPECT_EQ(asked_, "smb://s1/gba/Tin Orchard.gba");
    frame();
    EXPECT_FALSE(menu_.is_open());
    EXPECT_TRUE(launcher_.playing()); // the launch scene
    EXPECT_EQ(copies_, 1);
}

TEST_F(NetworkTest, OnceHereItStartsAtOnce)
{
    ASSERT_TRUE(save::ensure_directory(library_.state_dir + "/shares"));
    ASSERT_TRUE(save::ensure_directory(library_.state_dir + "/shares/s1"));
    ASSERT_TRUE(save::ensure_directory(library_.state_dir + "/shares/s1/gba"));
    ASSERT_TRUE(save::write_atomic(path(), "game").empty());
    launcher_.press(context_, entry_, feedback_);
    EXPECT_TRUE(launcher_.playing());
    EXPECT_EQ(copies_, 0);
}

TEST_F(NetworkTest, CircleStopsTheCopyAndNothingStarts)
{
    hold_ = true;
    launcher_.press(context_, entry_, feedback_);
    frame();
    frame(press(Action::back));
    EXPECT_FALSE(menu_.is_open());
    for (int i = 0; i < 30; ++i)
        frame();
    EXPECT_FALSE(launcher_.playing());
    // Asked for again before the first one let go, it is copied anew.
    hold_ = false;
    launcher_.press(context_, entry_, feedback_);
    frame();
    EXPECT_TRUE(wait([&] { return network_->copy_state() == looks::Network::CopyState::done; }));
}

TEST_F(NetworkTest, ADriveThatDoesNotAnswerSaysSo)
{
    answers_ = false;
    launcher_.press(context_, entry_, feedback_);
    frame();
    ASSERT_TRUE(wait([&] { return network_->copy_state() == looks::Network::CopyState::failed; }));
    EXPECT_EQ(network_->copy_error(), "it did not answer. Is the computer on?");
    frame();
    EXPECT_TRUE(played_error());
    EXPECT_FALSE(menu_.is_open());
    EXPECT_FALSE(launcher_.playing());
}

TEST_F(NetworkTest, ThePageTellsEachDrivesGamesAndWhichDoesNotAnswer)
{
    screen_.open(context_, looks::Role::locations, feedback_);
    EXPECT_EQ(screen_.row_label(0), "ROMs");
    EXPECT_EQ(screen_.row_text(0), "1 game");
    answers_ = false;
    press_row("Look for games again");
    EXPECT_EQ(screen_.row_text(0), "Looking...");
    ASSERT_TRUE(wait([&] { return network_->take_games_changed(); }));
    frame();
    EXPECT_EQ(screen_.row_text(0), "No answer");
}

TEST_F(NetworkTest, AFolderFoundOnTheNetworkIsAdded)
{
    screen_.open(context_, looks::Role::locations, feedback_);
    press_row("Add games");
    press_row("On a computer or a NAS");
    ASSERT_TRUE(wait([&] { return !network_->finding() && !network_->servers().empty(); }));
    frame();
    press_row("MEDIA-PC");
    ASSERT_TRUE(wait([&] { return !network_->finding() && !network_->folders().empty(); }));
    frame();
    press_row("Games");
    ASSERT_TRUE(wait([&] { return !network_->looking(); }));
    frame();
    EXPECT_GE(row("Found"), 0); // what was found on it
    press_row("Done");
    EXPECT_GE(row("ROMs"), 0); // back on the list
    EXPECT_GE(row("Games"), 0);
    const std::vector<orion::Share> kept = orion::load_shares(library_.state_dir);
    ASSERT_EQ(kept.size(), 2u);
    EXPECT_EQ(kept[1].server, "192.0.2.30");
    EXPECT_EQ(kept[1].share, "Games");
}

// The thread may end in the middle of a frame: until its answer is taken the
// page still says it is looking, not that no computer answered.
TEST_F(NetworkTest, ASearchIsUnderWayUntilItsAnswerIsTaken)
{
    network_->find("192.0.2.1");
    std::this_thread::sleep_for(std::chrono::milliseconds(100));
    EXPECT_TRUE(network_->finding());
    network_->update();
    EXPECT_FALSE(network_->finding());
    EXPECT_FALSE(network_->servers().empty());
}

TEST_F(NetworkTest, AComputerThatAsksForAUserIsSignedInToOnTheTv)
{
    asks_user_ = true;
    screen_.open(context_, looks::Role::locations, feedback_);
    press_row("Add games");
    press_row("On a computer or a NAS");
    ASSERT_TRUE(wait([&] { return !network_->finding() && !network_->servers().empty(); }));
    frame();
    press_row("MEDIA-PC");
    ASSERT_TRUE(wait([&] { return !network_->finding(); }));
    frame();
    EXPECT_GE(row("It did not let us in"), 0);
    press_row("Sign in");
    ASSERT_TRUE(screen_.typing().is_open());
    EXPECT_EQ(screen_.typing().heading(), "User");
    type_g();
    ASSERT_TRUE(screen_.typing().is_open());
    EXPECT_EQ(screen_.typing().heading(), "Password");
    type_g();
    EXPECT_FALSE(screen_.typing().is_open());
    ASSERT_TRUE(wait([&] { return !network_->finding() && !network_->folders().empty(); }));
    frame();
    press_row("Games");
    const std::vector<orion::Share> kept = orion::load_shares(library_.state_dir);
    ASSERT_EQ(kept.size(), 2u);
    EXPECT_EQ(kept[1].user, "g");
    EXPECT_EQ(orion::share_login(kept[1], library_.state_dir).password, "g");
    // Removed, its password goes too: the next drive may get its id.
    network_->remove(kept[1].id);
    EXPECT_EQ(orion::share_login(kept[1], library_.state_dir).password, "");
}

TEST_F(NetworkTest, TheGuideOpensByItselfOnTheFirstRunOnly)
{
    network_->remove("s1");
    ASSERT_TRUE(wait([&] { return !network_->looking(); }));
    library_.titles.clear();
    library_.scanned = true;
    library_.offer_setup = true;
    std::remove((library_.state_dir + "/library.json").c_str());
    frame();
    ASSERT_TRUE(screen_.is_open());
    EXPECT_GE(row("On a computer or a NAS"), 0);
    press_row("How to share a folder");
    press_row("Windows");
    EXPECT_EQ(screen_.row_label(0), "1. Right-click your games' folder");
    frame(press(Action::back));
    frame(press(Action::back));
    EXPECT_GE(row("Not now"), 0);
    press_row("Not now");
    EXPECT_FALSE(screen_.is_open());
    looks::SettingsScreen next; // the app opened again
    next.update(context_, InputFrame{}, nullptr, 1.0f / 60.0f, feedback_);
    EXPECT_FALSE(next.is_open());
}

TEST_F(NetworkTest, WithGamesAlreadyTheGuideWaitsInAddGames)
{
    library_.scanned = true;
    library_.offer_setup = true;
    frame();
    EXPECT_FALSE(screen_.is_open());
    screen_.open(context_, looks::Role::locations, feedback_);
    press_row("Add games");
    press_row("On this console");
    frame(press(Action::back));
    EXPECT_GE(row("On this console"), 0);
    frame(press(Action::back));
    EXPECT_GE(row("ROMs"), 0);
}

TEST_F(NetworkTest, GamesOnAUsbDriveAreFoundAndAdded)
{
    const std::string usb = library_.state_dir + "/usb0";
    for (const char *folder : {"", "/Holiday photos", "/Roms", "/Roms/gba", "/Roms/SNES"})
        ASSERT_TRUE(save::ensure_directory(usb + folder));
    std::remove((library_.state_dir + "/library.json").c_str());
    screen_.set_mounts({usb, library_.state_dir + "/usb1"});
    screen_.open(context_, looks::Role::locations, feedback_);
    press_row("Add games");
    press_row("On a USB drive");
    ASSERT_TRUE(wait(
        [&]
        {
            frame();
            return row("usb0, Roms") >= 0;
        }));
    EXPECT_EQ(row("usb0"), -1); // no system's folder at its top
    press_row("usb0, Roms");
    EXPECT_TRUE(context_.rescan_requested);
    // Read off the file: one kept is under /data or /mnt only.
    std::string kept;
    ASSERT_TRUE(save::read_file(library_.state_dir + "/library.json", &kept, 1u << 20));
    EXPECT_NE(kept.find(usb + "/Roms"), std::string::npos);
}

TEST_F(NetworkTest, WithNoPlaceYetTheListIsTheGuide)
{
    network_->remove("s1");
    ASSERT_TRUE(wait([&] { return !network_->looking(); }));
    std::remove((library_.state_dir + "/library.json").c_str());
    screen_.open(context_, looks::Role::locations, feedback_);
    EXPECT_EQ(screen_.row_label(0), "On a computer or a NAS");
    frame(press(Action::back));
    EXPECT_FALSE(screen_.is_open());
}

TEST_F(NetworkTest, AUsbFolderIsListedWithItsGamesAndRemoved)
{
    orion::LibraryPrefs prefs;
    prefs.rom_folders = {{"/mnt/usb0/Roms", "", ""}};
    ASSERT_TRUE(orion::save_prefs(library_.state_dir, prefs));
    library_.titles[0].path = "/mnt/usb0/Roms/gba/Tin Orchard.gba";
    library_.titles[0].remote.clear();
    screen_.open(context_, looks::Role::locations, feedback_);
    ASSERT_GE(row("USB drive 1, Roms"), 0);
    EXPECT_EQ(screen_.row_text(row("USB drive 1, Roms")), looks::games_text(1));
    press_row("USB drive 1, Roms");
    press_row("Remove this folder");
    press_row("Press again to remove");
    EXPECT_EQ(row("USB drive 1, Roms"), -1);
    EXPECT_TRUE(context_.rescan_requested);
    EXPECT_TRUE(orion::load_prefs(library_.state_dir).rom_folders.empty());
}

TEST(Typing, APasswordShowsItsLastCharacterOnly)
{
    looks::Typing typing;
    typing.open("Password", "", "abc", 64, true);
    EXPECT_EQ(typing.shown(), "**c");
    EXPECT_EQ(typing.text(), "abc");
    typing.open("User", "", "abc", 64);
    EXPECT_EQ(typing.shown(), "abc");
}

TEST_F(NetworkTest, RemovingADriveAsksOnceMoreAndTakesItsCopies)
{
    ASSERT_TRUE(save::ensure_directory(library_.state_dir + "/shares"));
    ASSERT_TRUE(save::ensure_directory(library_.state_dir + "/shares/s1"));
    ASSERT_TRUE(save::ensure_directory(library_.state_dir + "/shares/s1/gba"));
    ASSERT_TRUE(save::write_atomic(path(), "game").empty());
    ASSERT_TRUE(save::write_atomic(library_.state_dir + "/share-games.tsv",
                                   orion::share_files_text({{"s1", "gba/Tin Orchard.gba", 4}}))
                    .empty());
    screen_.open(context_, looks::Role::locations, feedback_);
    press_row("ROMs");
    press_row("Remove this drive");
    EXPECT_EQ(network_->drives().size(), 1u);
    press_row("Press again to remove");
    EXPECT_TRUE(network_->drives().empty());
    EXPECT_TRUE(orion::load_shares(library_.state_dir).empty());
    EXPECT_NE(std::remove(path().c_str()), 0); // gone already
}

TEST_F(NetworkTest, CopiesGoWhenTheAppOpensAndNothingElse)
{
    ASSERT_TRUE(save::ensure_directory(library_.state_dir + "/shares"));
    ASSERT_TRUE(save::ensure_directory(library_.state_dir + "/shares/s1"));
    ASSERT_TRUE(save::ensure_directory(library_.state_dir + "/shares/s1/gba"));
    const std::string save_file = library_.state_dir + "/shares/s1/gba/Tin Orchard.srm";
    ASSERT_TRUE(save::write_atomic(path(), "game").empty());
    ASSERT_TRUE(save::write_atomic(save_file, "save").empty());
    ASSERT_TRUE(save::write_atomic(library_.state_dir + "/share-games.tsv",
                                   orion::share_files_text({{"s1", "gba/Tin Orchard.gba", 4}}))
                    .empty());
    looks::clear_copies(library_.state_dir);
    EXPECT_TRUE(looks::to_copy(library_.titles[0].remote, path()));
    std::string kept;
    EXPECT_TRUE(save::read_file(save_file, &kept, 64));
    std::remove(save_file.c_str());
}

TEST_F(NetworkTest, RetroArchReadsTheGameOnTheDriveWhenItMay)
{
    lets_in_ = true;
    launcher_.press(context_, entry_, feedback_);
    frame();
    ASSERT_TRUE(wait([&] { return network_->copy_state() == looks::Network::CopyState::direct; }));
    frame();
    EXPECT_FALSE(menu_.is_open());
    EXPECT_TRUE(launcher_.playing());
    EXPECT_EQ(copies_, 0);
    EXPECT_TRUE(looks::to_copy(library_.titles[0].remote, path()));
}

TEST_F(NetworkTest, OnlyWhatCanReadADriveIsAskedTo)
{
    const library::Title &game = library_.titles[0];
    EXPECT_TRUE(looks::Launcher::can_stream(library_, game, game.remote));
    EXPECT_FALSE(looks::Launcher::can_stream(library_, game, "smb://s1/gba/Tin Orchard.7z"));
    EXPECT_FALSE(looks::Launcher::can_stream(library_, game, "smb://s9/gba/Tin Orchard.gba"));
    EXPECT_FALSE(
        looks::Launcher::can_stream(library_, game, "smb://s1/" + std::string(260, 'x') + ".gba"));
}

TEST_F(NetworkTest, AComputerThatIsOffIsAskedOnce)
{
    answers_ = false;
    direct_error_ = "Connection timed out";
    launcher_.press(context_, entry_, feedback_);
    frame();
    ASSERT_TRUE(wait([&] { return network_->copy_state() == looks::Network::CopyState::failed; }));
    EXPECT_EQ(copies_, 0);
    EXPECT_EQ(network_->copy_error(), "it did not answer. Is the computer on?");
}

TEST(RetroArchShare, IsNamedAndSignedInToAsItReadsThem)
{
    orion::Share share;
    share.id = "s1";
    share.server = "192.0.2.20";
    share.share = "Games";
    share.folder = "retro";
    share.user = "player";
    orion::Share found;
    std::string file;
    ASSERT_TRUE(orion::share_of_url({share}, "smb://s1/retro/gba/Tin Orchard.gba", &found, &file));
    EXPECT_EQ(orion::retroarch_smb_url(found, file),
              "smb://192.0.2.20/Games/retro/gba/Tin Orchard.gba");
    EXPECT_FALSE(orion::share_of_url({share}, "smb://s2/a", &found, &file));
    EXPECT_FALSE(orion::share_of_url({share}, "/data/a", &found, &file));
    EXPECT_EQ(orion::retroarch_smb_config(share, "pass word", "7"),
              "# Xiboca 7: this start only\nsmb_server = \"192.0.2.20\"\nsmb_share = \"Games\"\n"
              "smb_folder = \"retro\"\nsmb_user = \"player\"\nsmb_password = \"pass word\"\n");
}

} // namespace
} // namespace hui
