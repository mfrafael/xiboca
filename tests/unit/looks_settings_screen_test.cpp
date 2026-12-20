// Dashboard looks - Tests for the Settings screen (looks/settings_screen.hpp).
// Copyright (C) 2026 mfrafael
// SPDX-License-Identifier: GPL-3.0-or-later

#include "concept_fixture.hpp"

#include "core/save_file.hpp"
#include "looks/content.hpp"
#include "looks/metadata_sources.hpp"
#include "looks/more.hpp"
#include "looks/settings_screen.hpp"
#include "orion/prefs.hpp"
#include "orion/steamgriddb.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <set>
#include <string>
#include <thread>

namespace hui
{
namespace
{

class SettingsScreenTest : public testing::ConceptFixture
{
  protected:
    bool step(const InputFrame &input)
    {
        feedback_.clear();
        return screen_.update(context_, input, nullptr, 1.0f / 60.0f, feedback_);
    }
    bool played(audio::Cue cue) const
    {
        return std::any_of(feedback_.cues.begin(), feedback_.cues.end(),
                           [cue](const audio::CueEvent &event) { return event.cue == cue; });
    }

    // A library folder of its own, with no prefs yet.
    void fresh_state(const char *name)
    {
        library_.state_dir = ::testing::TempDir() + name;
        ASSERT_TRUE(save::ensure_directory(library_.state_dir));
        std::remove((library_.state_dir + "/library.json").c_str());
    }
    void add_game(const char *id, const char *system)
    {
        library::Title title;
        title.id = id;
        title.name = "Tin Orchard";
        title.system = system;
        library_.titles.push_back(title);
    }
    std::string row_label(int index) const
    {
        return screen_.row_label(index);
    }

    looks::SettingsScreen screen_;
};

TEST_F(SettingsScreenTest, OpensOnTheTilesPage)
{
    screen_.open(context_, looks::Role::sound, feedback_);
    EXPECT_TRUE(screen_.is_open());
    settings_.music_volume = 4;
    EXPECT_TRUE(step(nav(Direction::right)));
    EXPECT_EQ(settings_.music_volume, 5);
    EXPECT_TRUE(context_.settings_changed);
}

// Chosen, the page itself is in it at once.
TEST_F(SettingsScreenTest, LanguageIsChosenInSystem)
{
    const int last = 4; // after the boot video, the buttons, the scrolling and the controls
    const std::string file = ::testing::TempDir() + "xx.json";
    save::write_atomic(file, R"({"language": "Xx", "words": {"Language": "Yy"}})");
    context_.languages = {{"en", "English", ""}, {"xx", "Xx", file}};
    screen_.open(context_, looks::Role::system, feedback_);
    ASSERT_EQ(row_label(last), "Language");
    for (int i = 0; i < last; ++i)
        step(nav(Direction::down));
    context_.settings_changed = false;
    step(nav(Direction::right));
    EXPECT_EQ(settings_.language, "xx");
    EXPECT_TRUE(context_.settings_changed);
    EXPECT_TRUE(context_.language_changed);
    EXPECT_EQ(row_label(last), "Yy");
    step(nav(Direction::left));
    EXPECT_EQ(settings_.language, "en");
    EXPECT_EQ(row_label(last), "Language");
}

TEST_F(SettingsScreenTest, EndlessScrollingIsOffUntilChosen)
{
    screen_.open(context_, looks::Role::system, feedback_);
    while (row_label(screen_.focus()) != "Endless scrolling")
    {
        const int at = screen_.focus();
        step(nav(Direction::down));
        ASSERT_NE(screen_.focus(), at);
    }
    EXPECT_FALSE(settings_.endless);
    context_.settings_changed = false;
    step(nav(Direction::right));
    EXPECT_TRUE(settings_.endless);
    EXPECT_TRUE(context_.settings_changed);
    step(nav(Direction::left));
    EXPECT_FALSE(settings_.endless);
}

TEST_F(SettingsScreenTest, ControlsOpensTheHelp)
{
    screen_.open(context_, looks::Role::system, feedback_);
    while (row_label(screen_.focus()) != "Controls")
    {
        const int at = screen_.focus();
        step(nav(Direction::down));
        ASSERT_NE(screen_.focus(), at);
    }
    EXPECT_FALSE(context_.help_wanted);
    step(press(Action::confirm));
    EXPECT_TRUE(context_.help_wanted);
    EXPECT_TRUE(screen_.is_open()); // there again when the help closes
}

TEST_F(SettingsScreenTest, ButtonsFollowsTheHelp)
{
    settings_.xbox_glyphs = true;
    screen_.open(context_, looks::Role::system, feedback_);
    settings_.xbox_glyphs = false; // Left or Right on the help above it
    step(InputFrame{});
    // Left on the row goes from PlayStation to Xbox, as it shows.
    while (row_label(screen_.focus()) != "Buttons")
    {
        const int at = screen_.focus();
        step(nav(Direction::down));
        ASSERT_NE(screen_.focus(), at);
    }
    step(nav(Direction::left));
    EXPECT_TRUE(settings_.xbox_glyphs);
}

TEST_F(SettingsScreenTest, DashboardChoosesTheLook)
{
    context_.looks = {{"Blades", "2005"}, {"NXE", "2008"}, {"Kinect", "2010"}};
    context_.look = 1;
    screen_.open(context_, looks::Role::dashboard, feedback_);
    ASSERT_EQ(screen_.row_count(), 3);
    EXPECT_EQ(screen_.focus(), 1); // on the one in use
    EXPECT_EQ(screen_.row_text(1), "In use");
    EXPECT_EQ(screen_.row_text(0), "");
    EXPECT_NE(screen_.row_description(2).find("2010"), std::string::npos);
    EXPECT_NE(screen_.row_description(2).find("touchpad"), std::string::npos);
    step(nav(Direction::down));
    EXPECT_EQ(context_.look_wanted, -1); // moving changes nothing
    step(press(Action::confirm));
    EXPECT_EQ(context_.look_wanted, 2);

    // The one in use is kept, and the page closes.
    context_.look_wanted = -1;
    screen_.open(context_, looks::Role::dashboard, feedback_);
    step(press(Action::confirm));
    EXPECT_EQ(context_.look_wanted, -1);
    EXPECT_FALSE(screen_.is_open());
}

TEST_F(SettingsScreenTest, CrossOnASettingsTileOpensIt)
{
    looks::Entry tile;
    tile.title = "System";
    tile.role = looks::Role::system;
    feedback_.clear();
    EXPECT_TRUE(screen_.update(context_, press(Action::confirm), &tile, 1.0f / 60.0f, feedback_));
    EXPECT_TRUE(screen_.is_open());

    looks::SettingsScreen other;
    looks::Entry game;
    game.title = "Cobalt Brawlers";
    EXPECT_FALSE(other.update(context_, press(Action::confirm), &game, 1.0f / 60.0f, feedback_));
    EXPECT_FALSE(other.is_open());
}

// Boot video: Off, Classic (the default) or Kinect.
TEST_F(SettingsScreenTest, SystemChoosesTheBootVideo)
{
    screen_.open(context_, looks::Role::system, feedback_);
    ASSERT_TRUE(settings_.boot_video);
    ASSERT_EQ(settings_.boot_intro, 0);
    step(nav(Direction::right));
    EXPECT_TRUE(settings_.boot_video);
    EXPECT_EQ(settings_.boot_intro, 1);
    EXPECT_TRUE(context_.settings_changed);
    step(nav(Direction::left));
    step(nav(Direction::left));
    EXPECT_FALSE(settings_.boot_video);
}

// Each opening is its own folder of the app's assets.
TEST(BootVideo, EachIntroHasItsFolder)
{
    Settings classic;
    Settings kinect;
    kinect.boot_intro = 1;
    EXPECT_EQ(looks::boot_folder("/app0/assets", classic), "/app0/assets/boot");
    EXPECT_EQ(looks::boot_folder("/app0/assets", kinect), "/app0/assets/boot-kinect");
}

TEST_F(SettingsScreenTest, SystemChoosesPlayStationButtons)
{
    screen_.open(context_, looks::Role::system, feedback_);
    step(nav(Direction::down));
    step(nav(Direction::right));
    EXPECT_FALSE(settings_.xbox_glyphs);
}

TEST_F(SettingsScreenTest, ALookDrawsItsOwn)
{
    fresh_state("xiboca-settings-panel");
    looks::SettingsPanel seen;
    screen_.set_panel([&](gfx::DrawList &, const looks::SettingsPanel &panel) { seen = panel; },
                      0.3f);
    const auto draw = [&]()
    {
        for (int i = 0; i < 30; ++i)
            step({});
        gfx::DrawList list;
        screen_.draw(list, context_);
        EXPECT_TRUE(list.empty()); // nothing of the panel the looks share
    };
    settings_.music_volume = 4;
    screen_.open(context_, looks::Role::sound, feedback_);
    draw();
    EXPECT_EQ(seen.name, "Sound");
    EXPECT_EQ(seen.above, "");
    EXPECT_FLOAT_EQ(seen.shown, 1.0f);
    ASSERT_EQ(seen.rows.size(), 4u);
    EXPECT_EQ(seen.focus, 0);
    EXPECT_EQ(seen.rows[0].value, "4");
    EXPECT_TRUE(seen.rows[0].sideways);
    EXPECT_FALSE(seen.description.empty());
    step(nav(Direction::right));
    draw();
    EXPECT_EQ(seen.rows[0].value, "5");
    // A source's page is named for itself, under Metadata.
    screen_.open(context_, looks::Role::metadata, feedback_);
    step(press(Action::confirm));
    draw();
    EXPECT_EQ(seen.above, "Metadata");
    EXPECT_NE(seen.name, "Metadata");
    EXPECT_TRUE(seen.rows[0].value == "On" || seen.rows[0].value == "Off");
}

TEST_F(SettingsScreenTest, TrianglePreviewsTheBootVideo)
{
    settings_.boot_video = true;
    settings_.boot_intro = 0;
    const auto tick = [&](const InputFrame &input)
    {
        context_.boot_preview = 0; // as the shell does each frame
        step(input);
        return context_.boot_preview;
    };
    screen_.open(context_, looks::Role::system, feedback_);
    EXPECT_EQ(tick({}), 0);
    EXPECT_EQ(tick(press(Action::north)), 1);
    EXPECT_EQ(tick({}), 1);
    // The other video takes its place; Off ends it, and cannot be seen.
    EXPECT_EQ(tick(nav(Direction::right)), 2);
    EXPECT_EQ(settings_.boot_intro, 1);
    tick(nav(Direction::left));
    EXPECT_EQ(tick(nav(Direction::left)), 0);
    EXPECT_FALSE(settings_.boot_video);
    EXPECT_EQ(tick(press(Action::north)), 0);
    tick(nav(Direction::right));
    // Circle closes it before the page; so does its end, and another row.
    EXPECT_EQ(tick(press(Action::north)), 1);
    EXPECT_EQ(tick(press(Action::back)), 0);
    EXPECT_TRUE(screen_.is_open());
    EXPECT_EQ(tick(press(Action::north)), 1);
    context_.boot_preview_ended = true;
    EXPECT_EQ(tick({}), 0);
    context_.boot_preview_ended = false;
    EXPECT_EQ(tick(press(Action::north)), 1);
    EXPECT_EQ(tick(nav(Direction::down)), 0);
    EXPECT_EQ(tick(press(Action::north)), 0);
}

TEST_F(SettingsScreenTest, CircleCloses)
{
    screen_.open(context_, looks::Role::sound, feedback_);
    EXPECT_TRUE(step(press(Action::back)));
    EXPECT_FALSE(screen_.is_open());
    EXPECT_FALSE(step(idle()));
}

TEST_F(SettingsScreenTest, EndsRefuseSoftly)
{
    settings_.music_volume = 10;
    screen_.open(context_, looks::Role::sound, feedback_);
    step(nav(Direction::right));
    EXPECT_EQ(settings_.music_volume, 10);
    EXPECT_TRUE(played(audio::Cue::error));
}

// Swiping to another look closes it without a sound of its own.
TEST_F(SettingsScreenTest, CloseQuietlyLeavesNothingOpen)
{
    screen_.open(context_, looks::Role::sound, feedback_);
    screen_.close_quietly(context_);
    EXPECT_FALSE(screen_.is_open());
}

TEST_F(SettingsScreenTest, MetadataListsItsSources)
{
    fresh_state("settings-metadata-list");
    screen_.open(context_, looks::Role::metadata, feedback_);
    EXPECT_EQ(row_label(0), "LaunchBox");
    EXPECT_EQ(row_label(1), "SteamGridDB");
    EXPECT_EQ(row_label(screen_.row_count() - 2), "Cover shape by system");
    EXPECT_EQ(row_label(screen_.row_count() - 1), "Clean up pictures");
}

// SteamGridDB's page, the second source in a fresh library.
class SteamGridDbPageTest : public SettingsScreenTest
{
  protected:
    void open_page(const char *name)
    {
        fresh_state(name);
        std::remove((library_.state_dir + "/keys.txt").c_str());
        screen_.open(context_, looks::Role::metadata, feedback_);
        step(nav(Direction::down));
        step(press(Action::confirm));
        ASSERT_EQ(row_label(0), "Use SteamGridDB");
    }
    int row_named(const char *label) const
    {
        for (int i = 0; i < screen_.row_count(); ++i)
        {
            if (row_label(i) == label)
                return i;
        }
        return -1;
    }
    void go_to(const char *label)
    {
        const int at = row_named(label);
        ASSERT_GE(at, 0) << label;
        while (screen_.focus() < at)
            step(nav(Direction::down));
    }
};

TEST_F(SteamGridDbPageTest, KeyShowsSet)
{
    open_page("settings-grid-key");
    const int key = row_named("Key");
    ASSERT_GE(key, 0);
    EXPECT_EQ(screen_.row_text(key), "Not set");
    ASSERT_EQ(orion::write_service_key(library_.state_dir, orion::kSteamGridDb, "abc123secret"),
              "");
    step(press(Action::back));
    step(press(Action::confirm)); // SteamGridDB again
    EXPECT_EQ(screen_.row_text(row_named("Key")), "Set");
    for (int i = 0; i < screen_.row_count(); ++i)
    {
        EXPECT_EQ(row_label(i).find("abc123secret"), std::string::npos);
        EXPECT_EQ(screen_.row_text(i).find("abc123secret"), std::string::npos);
        EXPECT_EQ(screen_.row_description(i).find("abc123secret"), std::string::npos);
    }
}

TEST_F(SteamGridDbPageTest, KeyRowWithoutPageNamesTheFile)
{
    context_.key_page_url.clear();
    open_page("settings-grid-nopage");
    EXPECT_NE(screen_.row_description(row_named("Key")).find("keys.txt"), std::string::npos);
    context_.key_page_url = "http://10.0.0.9:9062";
    step(press(Action::back));
    step(press(Action::confirm));
    EXPECT_NE(screen_.row_description(row_named("Key")).find("http://10.0.0.9:9062"),
              std::string::npos);
}

// Moving the source whose page is open: the page stays on it.
TEST_F(SteamGridDbPageTest, MoveUpKeepsThePageOnItsSource)
{
    open_page("settings-grid-move");
    go_to("Move up");
    const int move_up = screen_.focus();
    step(press(Action::confirm));
    EXPECT_EQ(row_label(0), "Use SteamGridDB");
    EXPECT_EQ(screen_.focus(), move_up);
    step(press(Action::back));
    EXPECT_EQ(row_label(0), "SteamGridDB");
    EXPECT_EQ(screen_.focus(), 0);
    step(press(Action::back));
    EXPECT_EQ(orion::load_prefs(library_.state_dir).source_order.front(), "steamgriddb");
}

TEST_F(SteamGridDbPageTest, MoveUpAtTheTopRefusesSoftly)
{
    open_page("settings-grid-top");
    go_to("Move up");
    step(press(Action::confirm)); // now first
    step(press(Action::confirm)); // nothing above
    EXPECT_TRUE(played(audio::Cue::error));
    step(press(Action::back));
    step(press(Action::back));
    EXPECT_EQ(orion::load_prefs(library_.state_dir).source_order,
              (std::vector<std::string>{"steamgriddb", "launchbox"}));
}

TEST_F(SteamGridDbPageTest, FetchNowAsksForAGridRun)
{
    open_page("settings-grid-fetch");
    go_to("Fetch now");
    step(press(Action::confirm));
    EXPECT_TRUE(context_.grid_refresh);
    EXPECT_FALSE(context_.metadata_refresh);
}

TEST_F(SteamGridDbPageTest, UseSteamGridDbSaves)
{
    open_page("settings-grid-use");
    step(press(Action::confirm)); // Use SteamGridDB: on
    go_to("Square pictures");
    step(press(Action::confirm));
    orion::LibraryPrefs other = orion::load_prefs(library_.state_dir);
    other.title_names.emplace_back("PPSA00001", "Tin Orchard");
    ASSERT_TRUE(orion::save_prefs(library_.state_dir, other));
    screen_.close_quietly(context_);
    const orion::LibraryPrefs saved = orion::load_prefs(library_.state_dir);
    EXPECT_TRUE(saved.grid_on);
    EXPECT_TRUE(saved.grid_covers);
    EXPECT_TRUE(saved.grid_square);
    EXPECT_EQ(saved.title_names.size(), 1u);
}

TEST_F(SettingsScreenTest, LaunchBoxDiscsTurnOnAndAskForARun)
{
    fresh_state("settings-metadata-discs");
    screen_.open(context_, looks::Role::metadata, feedback_);
    step(press(Action::confirm)); // LaunchBox
    // Use LaunchBox, Covers, Discs.
    step(nav(Direction::down));
    step(nav(Direction::down));
    EXPECT_EQ(row_label(2), "Discs");
    step(press(Action::confirm));
    step(press(Action::back)); // to Metadata
    EXPECT_TRUE(screen_.is_open());
    step(press(Action::back)); // closed: saved
    EXPECT_FALSE(screen_.is_open());
    EXPECT_TRUE(orion::load_prefs(library_.state_dir).art_discs);
    EXPECT_TRUE(context_.metadata_changed);
}

// Metadata writes only its own choices: what another screen wrote to the
// same file meanwhile (a name given in More) stays.
TEST_F(SettingsScreenTest, MetadataKeepsWhatOthersWrote)
{
    fresh_state("settings-metadata-merge");
    screen_.open(context_, looks::Role::metadata, feedback_);
    step(press(Action::confirm)); // LaunchBox
    step(nav(Direction::down));
    step(nav(Direction::down));
    step(press(Action::confirm)); // Discs on, not yet written
    orion::LibraryPrefs other = orion::load_prefs(library_.state_dir);
    other.title_names.emplace_back("PPSA00001", "Tin Orchard");
    ASSERT_TRUE(orion::save_prefs(library_.state_dir, other));
    screen_.close_quietly(context_);
    const orion::LibraryPrefs saved = orion::load_prefs(library_.state_dir);
    EXPECT_TRUE(saved.art_discs);
    ASSERT_EQ(saved.title_names.size(), 1u);
    EXPECT_EQ(saved.title_names[0].second, "Tin Orchard");
}

TEST_F(SettingsScreenTest, UpdateNowAsksForANewIndex)
{
    fresh_state("settings-metadata-update");
    screen_.open(context_, looks::Role::metadata, feedback_);
    step(press(Action::confirm)); // LaunchBox
    for (int i = 0; i < 6; ++i)
        step(nav(Direction::down));
    EXPECT_EQ(row_label(6), "Update now");
    step(press(Action::confirm));
    EXPECT_TRUE(context_.metadata_refresh);
}

TEST_F(SettingsScreenTest, ShapePageListsTheLibrarysSystems)
{
    fresh_state("settings-metadata-shapes");
    add_game("rom-00000000aaaa", "Nintendo - Game Boy Advance");
    add_game("rom-00000000bbbb", "Nintendo - Super Nintendo Entertainment System");
    add_game("rom-00000000cccc", "Nintendo - Game Boy Advance");
    screen_.open(context_, looks::Role::metadata, feedback_);
    while (row_label(screen_.focus()) != "Cover shape by system")
        step(nav(Direction::down));
    step(press(Action::confirm));
    ASSERT_EQ(screen_.row_count(), 3);
    EXPECT_EQ(row_label(0), "Nintendo Game Boy Advance");
    // Original: each cover's own shape, tall or wide (a SNES box is wide).
    EXPECT_EQ(screen_.row_choice(0), "Original");
    step(nav(Direction::right)); // Square
    EXPECT_EQ(screen_.row_choice(0), "Square");
    step(press(Action::back));
    step(press(Action::back));
    EXPECT_TRUE(orion::load_prefs(library_.state_dir).square_system("Nintendo - Game Boy Advance"));
    EXPECT_FALSE(orion::load_prefs(library_.state_dir)
                     .square_system("Nintendo - Super Nintendo Entertainment System"));
}

// PS5 and PS4 games are in the list too, named for the console.
TEST_F(SettingsScreenTest, ShapePageListsPs5AndPs4)
{
    fresh_state("settings-metadata-consoles");
    add_game("rom-00000000aaaa", "Nintendo - Game Boy Advance");
    for (const auto &[id, platform] : {std::pair{"PPSA00001", library::Platform::ps5},
                                       std::pair{"CUSA00001", library::Platform::ps4}})
    {
        add_game(id, "");
        library_.titles.back().category = library::Category::game;
        library_.titles.back().platform = platform;
    }
    screen_.open(context_, looks::Role::metadata, feedback_);
    while (row_label(screen_.focus()) != "Cover shape by system")
        step(nav(Direction::down));
    step(press(Action::confirm));
    ASSERT_EQ(screen_.row_count(), 4);
    EXPECT_EQ(row_label(0), "PlayStation 5");
    EXPECT_EQ(row_label(1), "PlayStation 4");
    EXPECT_EQ(row_label(2), "Nintendo Game Boy Advance");
    step(nav(Direction::right)); // PlayStation 5: Square
    step(press(Action::back));
    step(press(Action::back));
    EXPECT_TRUE(orion::load_prefs(library_.state_dir).square_system("PS5"));
}

// Blades' card with no square picture anywhere: blur, crop or stretch.
TEST_F(SettingsScreenTest, NoSquarePictureChoiceSaves)
{
    fresh_state("settings-metadata-no-square");
    add_game("rom-00000000aaaa", "Nintendo - Game Boy Advance");
    screen_.open(context_, looks::Role::metadata, feedback_);
    while (row_label(screen_.focus()) != "Cover shape by system")
        step(nav(Direction::down));
    step(press(Action::confirm));
    const int last = screen_.row_count() - 1;
    EXPECT_EQ(row_label(last), "No square picture");
    EXPECT_EQ(screen_.row_choice(last), "Blur");
    step(nav(Direction::down));
    step(nav(Direction::right));
    EXPECT_EQ(screen_.row_choice(last), "Crop");
    step(press(Action::back));
    step(press(Action::back));
    EXPECT_EQ(orion::load_prefs(library_.state_dir).square_fallback, "crop");
}

// Clean up pictures: what would go, then only on Delete.
TEST_F(SettingsScreenTest, CleanUpPicturesDeletesOnlyWhenAsked)
{
    fresh_state("settings-metadata-clean-up");
    const std::string art = library_.state_dir + "/launchbox-art";
    save::ensure_directory(art);
    ASSERT_EQ(save::write_atomic(art + "/rom-00000000dddd.png", std::string(2000000, 'x')), "");
    add_game("rom-00000000aaaa", "Nintendo - Game Boy Advance");
    screen_.open(context_, looks::Role::metadata, feedback_);
    while (row_label(screen_.focus()) != "Clean up pictures")
        step(nav(Direction::down));
    step(press(Action::confirm));
    ASSERT_EQ(screen_.row_count(), 2);
    EXPECT_EQ(row_label(0), "Games no longer in the library");
    EXPECT_EQ(screen_.row_value(0), "1 game · 2.0 MB");
    EXPECT_EQ(row_label(1), "Delete their pictures");
    std::string kept;
    EXPECT_TRUE(save::read_file(art + "/rom-00000000dddd.png", &kept, 4u << 20));
    while (row_label(screen_.focus()) != "Delete their pictures")
        step(nav(Direction::down));
    step(press(Action::confirm));
    // The page says so while they go, and what is left when they are gone.
    EXPECT_EQ(row_label(0), "Deleting pictures");
    EXPECT_EQ(screen_.row_count(), 1);
    bool saved = false;
    for (int i = 0; i < 1000 && row_label(0) == "Deleting pictures"; ++i)
    {
        std::this_thread::sleep_for(std::chrono::milliseconds(5));
        step({});
        saved = saved || played(audio::Cue::saved);
    }
    EXPECT_TRUE(saved);
    EXPECT_FALSE(save::read_file(art + "/rom-00000000dddd.png", &kept, 4u << 20));
    EXPECT_EQ(row_label(0), "Nothing to clean up");
}

TEST(MetadataSources, MoveSourceReorders)
{
    orion::LibraryPrefs prefs;
    ASSERT_EQ(prefs.source_order, (std::vector<std::string>{"launchbox"}));
    EXPECT_TRUE(looks::move_source(prefs, "steamgriddb", -1));
    EXPECT_EQ(prefs.source_order, (std::vector<std::string>{"steamgriddb", "launchbox"}));
    EXPECT_FALSE(looks::move_source(prefs, "steamgriddb", -1));
    EXPECT_EQ(prefs.source_order, (std::vector<std::string>{"steamgriddb", "launchbox"}));
    EXPECT_FALSE(looks::move_source(prefs, "launchbox", 1));
    EXPECT_TRUE(looks::move_source(prefs, "launchbox", -1));
    EXPECT_EQ(prefs.source_order, (std::vector<std::string>{"launchbox", "steamgriddb"}));
}

// The folders a title's picture is looked for in, first first.
TEST(MetadataSources, ArtFoldersFollowTheSourceOrder)
{
    const std::string d = "/s";
    orion::LibraryPrefs prefs;
    EXPECT_EQ(looks::art_folders(d, prefs, true, true),
              (std::vector<std::string>{"/s/custom-art", "/s/launchbox-art/square",
                                        "/s/steamgriddb-art/square", "/s/launchbox-art",
                                        "/s/steamgriddb-art"}));
    // A console game's own icon is square: no covers after the Square ones.
    EXPECT_EQ(looks::art_folders(d, prefs, true, false),
              (std::vector<std::string>{"/s/custom-art", "/s/launchbox-art/square",
                                        "/s/steamgriddb-art/square"}));
    prefs.source_order = {"steamgriddb", "launchbox"};
    EXPECT_EQ(
        looks::art_folders(d, prefs, false, true),
        (std::vector<std::string>{"/s/custom-art", "/s/steamgriddb-art", "/s/launchbox-art"}));
}

// Blades' card and list: each title's square picture, by source order.
class SquarePictureTest : public ::testing::Test
{
  protected:
    void SetUp() override
    {
        const auto *info = ::testing::UnitTest::GetInstance()->current_test_info();
        library_.state_dir = ::testing::TempDir() + "square-" + info->name();
        for (const char *sub :
             {"", "/custom-art", "/custom-art/square", "/launchbox-art", "/launchbox-art/square",
              "/steamgriddb-art", "/steamgriddb-art/square"})
            save::ensure_directory(library_.state_dir + sub);
        for (const char *file :
             {"/custom-art/PPSA00012.jpg", "/custom-art/Quiet Bay.PNG",
              "/launchbox-art/PPSA00012.png", "/launchbox-art/square/PPSA00012.png",
              "/steamgriddb-art/square/PPSA00012.png"})
            std::remove((library_.state_dir + file).c_str());
        library::Title title;
        title.id = "PPSA00012";
        title.name = "Quiet Bay";
        library_.titles.push_back(title);
    }

    void put(const std::string &file)
    {
        ASSERT_EQ(save::write_atomic(library_.state_dir + file, "png"), "");
    }

    library::Library library_;
    orion::LibraryPrefs prefs_;
};

TEST_F(SquarePictureTest, SquarePictureFollowsTheSourceOrder)
{
    put("/launchbox-art/square/PPSA00012.png");
    put("/steamgriddb-art/square/PPSA00012.png");
    looks::attach_square_pictures(library_, prefs_);
    EXPECT_EQ(library_.titles[0].square_icon,
              library_.state_dir + "/launchbox-art/square/PPSA00012.png");
    prefs_.source_order = {"steamgriddb", "launchbox"};
    looks::attach_square_pictures(library_, prefs_);
    EXPECT_EQ(library_.titles[0].square_icon,
              library_.state_dir + "/steamgriddb-art/square/PPSA00012.png");
}

TEST_F(SquarePictureTest, ChosenPictureKeepsTheSourcesSquare)
{
    // A portrait picture the player chose shows large; the card stays square.
    put("/steamgriddb-art/square/PPSA00012.png");
    put("/custom-art/Quiet Bay.PNG");
    library_.titles[0].icon = library_.state_dir + "/custom-art/Quiet Bay.PNG";
    looks::attach_square_pictures(library_, prefs_);
    EXPECT_EQ(library_.titles[0].square_icon,
              library_.state_dir + "/steamgriddb-art/square/PPSA00012.png");
}

TEST_F(SquarePictureTest, ChosenSquareWinsOverTheSources)
{
    put("/steamgriddb-art/square/PPSA00012.png");
    put("/custom-art/square/PPSA00012.png");
    looks::attach_square_pictures(library_, prefs_);
    EXPECT_EQ(library_.titles[0].square_icon,
              library_.state_dir + "/custom-art/square/PPSA00012.png");
}

TEST_F(SquarePictureTest, InstalledIconWhenNoSourceHasASquare)
{
    // The package's icon0.png, square, kept aside while another shows.
    library_.titles[0].own_icon = "/user/appmeta/PPSA00012/icon0.png";
    looks::attach_square_pictures(library_, prefs_);
    EXPECT_EQ(library_.titles[0].square_icon, "/user/appmeta/PPSA00012/icon0.png");
    library_.titles[0].own_icon = "-"; // came with none
    looks::attach_square_pictures(library_, prefs_);
    EXPECT_EQ(library_.titles[0].square_icon, "");
}

TEST_F(SquarePictureTest, NoSquareLeavesItEmpty)
{
    put("/launchbox-art/PPSA00012.png");
    library_.titles[0].square_icon = "stale";
    looks::attach_square_pictures(library_, prefs_);
    EXPECT_EQ(library_.titles[0].square_icon, "");
}

// Emulators: two Game Boy Advance cores and a game for each of two systems.
class EmulatorSettingsTest : public SettingsScreenTest
{
  protected:
    void SetUp() override
    {
        SettingsScreenTest::SetUp();
        fresh_state("emulator-settings");
        library_.titles.clear();
        library::EmulatorApp retroarch;
        retroarch.key = "retroarch";
        retroarch.name = "RetroArch";
        retroarch.title_id = "PPSA00021";
        retroarch.games = 2;
        library_.emulator = library::Emulator{};
        library_.emulator.apps = {retroarch};
        library_.emulator.cores = {{"one_libretro.so", "One", {kGba}, {"gba"}},
                                   {"two_libretro.so", "Two", {kGba}, {"gba"}},
                                   {"sega_libretro.so", "Sega", {kDrive}, {"md"}}};
        library_.emulator.systems = {{kGba, "GBA", {"one_libretro.so", "two_libretro.so"}, 1},
                                     {kDrive, "MD", {"sega_libretro.so"}, 1}};
        add_rom("rom-000000000001", kGba, "/data/roms/gba/orchard.gba");
        add_rom("rom-000000000002", kDrive, "/data/roms/md/orchard.md");
    }
    void add_rom(const char *id, const char *system, const char *path)
    {
        add_game(id, system);
        library::Title &title = library_.titles.back();
        title.path = title.rom = path;
        title.launcher = "PPSA00021";
        title.category = library::Category::game;
    }
    void open()
    {
        screen_.open(context_, looks::Role::emulators, feedback_);
    }
    void go_to(const std::string &label)
    {
        while (row_label(screen_.focus()) != label)
        {
            const int at = screen_.focus();
            step(nav(Direction::down));
            ASSERT_NE(screen_.focus(), at) << label;
        }
    }
    // Leaving saves.
    orion::LibraryPrefs saved()
    {
        for (int i = 0; i < 3 && screen_.is_open(); ++i)
            step(press(Action::back));
        return orion::load_prefs(library_.state_dir);
    }

    static constexpr const char *kGba = "Nintendo - Game Boy Advance";
    static constexpr const char *kDrive = "Sega - Mega Drive - Genesis";
};

TEST_F(EmulatorSettingsTest, ListsTheSystemsWithGames)
{
    open();
    EXPECT_EQ(row_label(0), "Game Boy Advance");
    EXPECT_EQ(row_label(1), "Mega Drive / Genesis");
    EXPECT_EQ(row_label(2), "Every version of a game");
}

TEST_F(EmulatorSettingsTest, ASystemTurnedOffHidesItsGames)
{
    open();
    step(press(Action::confirm));
    EXPECT_EQ(row_label(0), "Show this system");
    step(press(Action::confirm));
    EXPECT_FALSE(saved().system_enabled(kGba));
    EXPECT_TRUE(context_.choices_changed);

    looks::load_choices(library_);
    for (const looks::Section &section : looks::sections(context_))
    {
        for (const looks::Entry &entry : section.entries)
            EXPECT_NE(entry.title_at, 0) << section.label;
    }
    // Its row stays, to turn it on again.
    open();
    EXPECT_EQ(row_label(0), "Game Boy Advance");
}

TEST_F(EmulatorSettingsTest, AGameStartsInItsSystemsChoice)
{
    EXPECT_EQ(looks::player_of(library_, library_.titles[0]).key, "retroarch:one_libretro.so");
    open();
    step(press(Action::confirm));
    go_to("Starts in");
    step(nav(Direction::right)); // Automatic, One, Two
    step(nav(Direction::right));
    orion::LibraryPrefs prefs = saved();
    EXPECT_EQ(prefs.system_player(kGba), "retroarch:two_libretro.so");
    EXPECT_EQ(looks::player_of(library_, library_.titles[0]).key, "retroarch:two_libretro.so");
    // The game's own choice wins.
    prefs.set_game_player("rom-000000000001", "retroarch:one_libretro.so");
    ASSERT_TRUE(orion::save_prefs(library_.state_dir, prefs));
    EXPECT_EQ(looks::player_of(library_, library_.titles[0]).key, "retroarch:one_libretro.so");
}

TEST_F(EmulatorSettingsTest, AChoiceNoLongerInstalledFallsBack)
{
    orion::LibraryPrefs prefs;
    prefs.set_system_player(kGba, "retroarch:gone_libretro.so");
    ASSERT_TRUE(orion::save_prefs(library_.state_dir, prefs));
    EXPECT_EQ(looks::player_of(library_, library_.titles[0]).key, "retroarch:one_libretro.so");
}

TEST_F(EmulatorSettingsTest, CircleGoesBackToTheSystemsRow)
{
    open();
    step(nav(Direction::down));
    step(press(Action::confirm));
    EXPECT_EQ(row_label(0), "Show this system");
    step(press(Action::back));
    EXPECT_TRUE(screen_.is_open());
    EXPECT_EQ(screen_.focus(), 1);
}

TEST_F(EmulatorSettingsTest, EveryVersionLooksForTheGamesAgain)
{
    open();
    go_to("Every version of a game");
    step(press(Action::confirm));
    EXPECT_TRUE(saved().every_version);
    EXPECT_TRUE(context_.rescan_requested);
}

TEST_F(EmulatorSettingsTest, LookAgainFollowsTheScan)
{
    open();
    go_to("Look for games again");
    step(press(Action::confirm));
    EXPECT_TRUE(context_.rescan_requested);
    // The app takes it, and a system came with the scan.
    context_.rescan_requested = false;
    context_.scanning = true;
    step(InputFrame{});
    add_rom("rom-000000000003", "Atari - 2600", "/data/roms/a26/orchard.a26");
    ++library_.generation;
    context_.scanning = false;
    step(InputFrame{});
    EXPECT_EQ(row_label(0), "2600");
}

TEST_F(EmulatorSettingsTest, NoGamesSaysSo)
{
    library_.titles.clear();
    open();
    EXPECT_EQ(row_label(0), "No emulated games yet");
    step(press(Action::confirm)); // opens nothing
    EXPECT_EQ(row_label(0), "No emulated games yet");
}

TEST(MetadataSources, EverySourceHasAPage)
{
    std::set<std::string> ids;
    for (const looks::MetadataSource &source : looks::metadata_sources())
    {
        EXPECT_NE(source.rows, nullptr);
        EXPECT_NE(source.act, nullptr);
        EXPECT_TRUE(ids.insert(source.id).second) << source.id;
    }
    EXPECT_EQ(ids.count("launchbox"), 1u);
    EXPECT_EQ(ids.count("steamgriddb"), 1u);
}

TEST(MetadataSources, ANewPictureAloneLeavesTheListsAsTheyAre)
{
    library::Library shown;
    shown.titles.resize(1);
    shown.titles[0].name = "puckhop";
    shown.titles[0].texture = 7;
    library::Library read = shown;
    read.titles[0].texture = 0;
    read.titles[0].icon = "/art/puckhop.png";
    read.titles[0].square_icon = "/art/square/puckhop.png";
    read.titles[0].year = "1994";
    read.titles[0].maker = "Lantern Works";
    read.titles[0].released = "1994-05-09";
    EXPECT_FALSE(looks::take_pictures(shown, library::Library(read)));
    EXPECT_EQ(shown.titles[0].icon, "/art/puckhop.png");
    EXPECT_EQ(shown.titles[0].square_icon, "/art/square/puckhop.png");
    EXPECT_EQ(shown.titles[0].year, "1994");
    EXPECT_EQ(shown.titles[0].maker, "Lantern Works");
    EXPECT_EQ(shown.titles[0].released, "1994-05-09");
    EXPECT_EQ(shown.titles[0].texture, 7u); // the drawn one is the caller's
    read.titles[0].name = "Puck Hop";
    EXPECT_TRUE(looks::take_pictures(shown, std::move(read)));
    EXPECT_EQ(shown.titles[0].name, "Puck Hop");
}

} // namespace
} // namespace hui
