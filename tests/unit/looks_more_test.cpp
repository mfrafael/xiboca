// Dashboard looks - Tests for More, favourites and channels (looks/more.hpp).
// Copyright (C) 2026 mfrafael
// SPDX-License-Identifier: GPL-3.0-or-later

#include "concept_fixture.hpp"

#include "core/save_file.hpp"
#include "orion/drives.hpp"
#include "orion/prefs.hpp"
#include "orion/shares.hpp"
#include "looks/content.hpp"
#include "looks/launch.hpp"
#include "looks/more.hpp"

#include <gtest/gtest.h>

#include <algorithm>

#include <sys/stat.h>

#include <cstdio>
#include <string>
#include <vector>

namespace hui
{
namespace
{

class LooksMoreTest : public testing::ConceptFixture
{
  protected:
    void SetUp() override
    {
        library_.state_dir = ::testing::TempDir() + "xiboca-channels";
        ::mkdir(library_.state_dir.c_str(), 0755);
        std::remove((library_.state_dir + "/channels.txt").c_str());
        std::remove((library_.state_dir + "/favourites.json").c_str());
        std::remove((library_.state_dir + "/prefs.json").c_str());
        std::remove((library_.state_dir + "/custom-art/PPSA00001.png").c_str());
        library::Title game;
        game.id = "PPSA00001";
        game.name = "Astro";
        game.category = library::Category::game;
        library_.titles.push_back(game);
        library::Title app;
        app.id = "PPSA00002";
        app.name = "Recomp";
        app.category = library::Category::app;
        library_.titles.push_back(app);
    }

    std::vector<std::string> names(looks::Kind kind)
    {
        std::vector<std::string> found;
        for (const looks::Section &section : looks::sections(context_))
        {
            if (section.kind != kind)
                continue;
            for (const looks::Entry &entry : section.entries)
                found.push_back(entry.title);
        }
        return found;
    }

    // Presses one button, or moves, for a frame.
    bool press(looks::MoreMenu &menu, const looks::Entry &entry, Action action)
    {
        InputFrame input;
        input.pressed = action_bit(action);
        return menu.update(context_, input, &entry, 0.016f, feedback, launcher);
    }
    void down(looks::MoreMenu &menu, const looks::Entry &entry, int times)
    {
        InputFrame input;
        input.nav = Direction::down;
        for (int i = 0; i < times; ++i)
            menu.update(context_, input, &entry, 0.016f, feedback, launcher);
    }

    app::Feedback feedback;
    looks::Launcher launcher;
};

TEST_F(LooksMoreTest, AMovedTitleShowsInItsNewChannelAndStaysThere)
{
    EXPECT_EQ(names(looks::Kind::apps), std::vector<std::string>{"Recomp"});
    EXPECT_EQ(looks::move_to(library_, "PPSA00002", looks::Kind::games), "");
    looks::load_choices(library_); // as the app does between frames
    EXPECT_EQ(names(looks::Kind::games), (std::vector<std::string>{"Astro", "Recomp"}));
    EXPECT_TRUE(names(looks::Kind::apps).empty());

    std::string text;
    ASSERT_TRUE(save::read_file(library_.state_dir + "/channels.txt", &text, 4096));
    EXPECT_EQ(text, "PPSA00002\tgames\n");
    library_.channels.clear();
    looks::load_choices(library_);
    EXPECT_EQ(looks::channel_of(library_, library_.titles[1]), looks::Kind::games);
}

TEST_F(LooksMoreTest, MovedBackToItsOwnChannelItLeavesTheFile)
{
    looks::move_to(library_, "PPSA00002", looks::Kind::retro);
    looks::load_choices(library_);
    looks::move_to(library_, "PPSA00002", looks::Kind::apps);
    looks::load_choices(library_);
    EXPECT_TRUE(library_.channels.empty());
    std::string text = "x";
    save::read_file(library_.state_dir + "/channels.txt", &text, 4096);
    EXPECT_EQ(text, "");
}

TEST_F(LooksMoreTest, OptionsOpensMoreAndCrossMovesTheTitle)
{
    looks::MoreMenu menu;
    looks::Entry entry;
    // Recomp, an app: Launch, Details, Favorites, Hide, Rename, then Move to
    // Game Library and Move to Emulators.
    entry.title_at = 1;
    InputFrame options;
    options.pressed = action_bit(Action::menu);
    InputFrame down;
    down.nav = Direction::down;
    InputFrame cross;
    cross.pressed = action_bit(Action::confirm);
    InputFrame idle;
    EXPECT_FALSE(menu.update(context_, idle, &entry, 0.016f, feedback, launcher));
    EXPECT_TRUE(menu.update(context_, options, &entry, 0.016f, feedback, launcher));
    EXPECT_TRUE(menu.is_open());
    for (int i = 0; i < 6; ++i)
        menu.update(context_, down, &entry, 0.016f, feedback, launcher);
    EXPECT_TRUE(menu.update(context_, cross, &entry, 0.016f, feedback, launcher));
    EXPECT_FALSE(menu.is_open());
    EXPECT_TRUE(context_.choices_changed);
    looks::load_choices(library_);
    EXPECT_EQ(looks::channel_of(library_, library_.titles[1]), looks::Kind::retro);
}

TEST_F(LooksMoreTest, SquareMakesAFavouriteShownFirstAndAgainTakesItOut)
{
    looks::MoreMenu menu;
    looks::Entry entry;
    entry.title_at = 1;
    InputFrame square;
    square.pressed = action_bit(Action::west);
    EXPECT_TRUE(menu.update(context_, square, &entry, 0.016f, feedback, launcher));
    EXPECT_FALSE(menu.is_open());
    looks::load_choices(library_);
    ASSERT_TRUE(looks::is_favourite(library_, "PPSA00002"));
    const std::vector<looks::Section> all = looks::sections(context_);
    ASSERT_FALSE(all.empty());
    EXPECT_EQ(all[0].kind, looks::Kind::favourites);
    EXPECT_EQ(names(looks::Kind::favourites), std::vector<std::string>{"Recomp"});
    EXPECT_EQ(names(looks::Kind::apps), std::vector<std::string>{"Recomp"}); // still there

    menu.update(context_, square, &entry, 0.016f, feedback, launcher);
    looks::load_choices(library_);
    EXPECT_FALSE(looks::is_favourite(library_, "PPSA00002"));
    EXPECT_TRUE(names(looks::Kind::favourites).empty()); // no channel while empty
}

TEST_F(LooksMoreTest, CircleClosesMoreAndATileHasNone)
{
    looks::MoreMenu menu;
    looks::Entry entry;
    entry.title_at = 0;
    InputFrame options;
    options.pressed = action_bit(Action::menu);
    InputFrame circle;
    circle.pressed = action_bit(Action::back);
    menu.update(context_, options, &entry, 0.016f, feedback, launcher);
    EXPECT_TRUE(menu.update(context_, circle, &entry, 0.016f, feedback, launcher));
    EXPECT_FALSE(menu.is_open());
    EXPECT_EQ(looks::channel_of(library_, library_.titles[0]), looks::Kind::games);

    looks::Entry tile; // Settings' tiles are not titles
    menu.update(context_, options, &tile, 0.016f, feedback, launcher);
    EXPECT_FALSE(menu.is_open());
}

TEST_F(LooksMoreTest, HideTakesATitleToHiddenAndShowBringsItBack)
{
    looks::MoreMenu menu;
    looks::Entry entry;
    entry.title_at = 1; // Recomp: Hide is the fourth item
    press(menu, entry, Action::menu);
    down(menu, entry, 3);
    press(menu, entry, Action::confirm);
    EXPECT_FALSE(menu.is_open());
    EXPECT_TRUE(context_.choices_changed);
    looks::load_choices(library_);
    EXPECT_TRUE(looks::is_hidden(library_, "PPSA00002"));
    EXPECT_TRUE(names(looks::Kind::apps).empty());
    EXPECT_EQ(names(looks::Kind::hidden), std::vector<std::string>{"Recomp"});
    const std::vector<looks::Section> all = looks::sections(context_);
    ASSERT_GE(all.size(), 2u);
    EXPECT_EQ(all[all.size() - 2].kind, looks::Kind::hidden); // last, before Settings
    // ORION's library reads the same file.
    EXPECT_TRUE(orion::load_prefs(library_.state_dir).title_hidden("PPSA00002"));

    press(menu, entry, Action::menu);
    down(menu, entry, 3);
    press(menu, entry, Action::confirm); // Show this title
    looks::load_choices(library_);
    EXPECT_FALSE(looks::is_hidden(library_, "PPSA00002"));
    EXPECT_EQ(names(looks::Kind::apps), std::vector<std::string>{"Recomp"});
    EXPECT_TRUE(names(looks::Kind::hidden).empty());
}

TEST_F(LooksMoreTest, RenameTypesANameOptionsKeepsItAndCircleDropsIt)
{
    looks::MoreMenu menu;
    looks::Entry entry;
    entry.title_at = 1; // Recomp: Rename is the fifth item
    press(menu, entry, Action::menu);
    down(menu, entry, 4);
    press(menu, entry, Action::confirm);
    EXPECT_TRUE(menu.is_open());      // the keyboard
    press(menu, entry, Action::west); // Square deletes: "Recom"
    press(menu, entry, Action::menu); // Options is Done
    EXPECT_FALSE(menu.is_open());
    ASSERT_EQ(context_.new_names.size(), 1u);
    EXPECT_EQ(context_.new_names[0].first, "PPSA00002");
    EXPECT_EQ(context_.new_names[0].second, "Recom");
    EXPECT_EQ(orion::load_prefs(library_.state_dir).title_name("PPSA00002"), "Recom");

    context_.new_names.clear();
    press(menu, entry, Action::menu);
    down(menu, entry, 4);
    press(menu, entry, Action::confirm);
    press(menu, entry, Action::west);
    press(menu, entry, Action::back); // Circle: nothing changes
    EXPECT_FALSE(menu.is_open());
    EXPECT_TRUE(context_.new_names.empty());
}

TEST_F(LooksMoreTest, DetailsOpenOnTheTitleAndCircleClosesThem)
{
    looks::MoreMenu menu;
    looks::Entry entry;
    entry.title_at = 0; // Astro: Launch, Details, Open case, ...
    press(menu, entry, Action::menu);
    down(menu, entry, 1);
    press(menu, entry, Action::confirm);
    EXPECT_TRUE(menu.is_open());
    press(menu, entry, Action::back);
    for (int i = 0; i < 60 && menu.is_open(); ++i)
        menu.update(context_, InputFrame{}, &entry, 0.016f, feedback, launcher);
    EXPECT_FALSE(menu.is_open());
}

TEST_F(LooksMoreTest, OpenCaseShowsTheCaseUntilAButtonShutsIt)
{
    looks::MoreMenu menu;
    looks::Entry entry;
    entry.title_at = 0; // Astro, a game: Open case is the third item
    press(menu, entry, Action::menu);
    down(menu, entry, 2);
    press(menu, entry, Action::confirm);
    EXPECT_TRUE(launcher.playing());
    EXPECT_FALSE(launcher.leaving()); // nothing starts
    EXPECT_TRUE(menu.is_open());
    press(menu, entry, Action::back);
    for (int i = 0; i < 600 && launcher.playing(); ++i)
        launcher.update(context_, 0.016f);
    EXPECT_FALSE(launcher.playing());
    menu.update(context_, InputFrame{}, &entry, 0.016f, feedback, launcher);
    EXPECT_FALSE(menu.is_open());
    EXPECT_FALSE(context_.exit_requested);
}

TEST_F(LooksMoreTest, AGameWithoutItsEmulatorHasNoPlayer)
{
    library::Title rom;
    rom.id = "rom-000000000001";
    rom.name = "Kart";
    rom.system = "Nintendo - Game Boy Advance";
    rom.path = "/data/roms/gba/kart.gba";
    rom.rom = rom.path;
    EXPECT_EQ(looks::player_of(library_, rom).app, nullptr);
}

TEST_F(LooksMoreTest, UseItsOwnPictureTakesTheChosenOneAway)
{
    // Astro, a game: Launch, Details, Open case, Favorites, Hide, Rename,
    // Choose picture, then Use its own picture while one was chosen.
    looks::MoreMenu menu;
    looks::Entry entry;
    entry.title_at = 0;
    ::mkdir((library_.state_dir + "/custom-art").c_str(), 0755);
    const std::string chosen = library_.state_dir + "/custom-art/PPSA00001.png";
    ASSERT_EQ(save::write_atomic(chosen, "png"), "");
    press(menu, entry, Action::menu);
    down(menu, entry, 7);
    press(menu, entry, Action::confirm);
    EXPECT_FALSE(menu.is_open());
    EXPECT_TRUE(context_.custom_art_changed);
    struct stat info{};
    EXPECT_NE(::stat(chosen.c_str(), &info), 0);

    // Without one, the item after Choose picture is a move.
    context_.custom_art_changed = false;
    press(menu, entry, Action::menu);
    down(menu, entry, 7);
    press(menu, entry, Action::confirm);
    EXPECT_FALSE(context_.custom_art_changed);
    EXPECT_TRUE(context_.choices_changed);
}

TEST_F(LooksMoreTest, UseItsOwnPictureShowsTheInstalledGamesIcon)
{
    // Astro shows LaunchBox's cover; its own icon (the installed package's)
    // is kept aside. Use its own picture makes that one the title's, so it
    // wins over LaunchBox's from now on.
    const std::string own = library_.state_dir + "/astro-icon0.png";
    ASSERT_EQ(save::write_atomic(own, "own icon"), "");
    library_.titles[0].icon = library_.state_dir + "/launchbox-art/PPSA00001.png";
    library_.titles[0].own_icon = own;
    looks::MoreMenu menu;
    looks::Entry entry;
    entry.title_at = 0;
    press(menu, entry, Action::menu);
    down(menu, entry, 7);
    press(menu, entry, Action::confirm);
    EXPECT_FALSE(menu.is_open());
    EXPECT_TRUE(context_.custom_art_changed);
    std::string bytes;
    ASSERT_TRUE(save::read_file(library_.state_dir + "/custom-art/PPSA00001.png", &bytes, 1024));
    EXPECT_EQ(bytes, "own icon");
}

TEST_F(LooksMoreTest, AGameOnSeveralDiscsAsksWhichToStart)
{
    library_.titles[0].discs = {{"Disc 1", "/one", "/one"}, {"Disc 2", "/two", "/two"}};
    looks::MoreMenu menu;
    looks::Entry entry;
    entry.title_at = 0;
    launcher.press(context_, entry, feedback);
    EXPECT_FALSE(launcher.playing());
    InputFrame idle;
    EXPECT_TRUE(menu.update(context_, idle, &entry, 0.016f, feedback, launcher));
    EXPECT_TRUE(menu.is_open());
    // Circle leaves it, and nothing starts.
    press(menu, entry, Action::back);
    EXPECT_FALSE(menu.is_open());
    EXPECT_FALSE(menu.update(context_, idle, &entry, 0.016f, feedback, launcher));
    EXPECT_FALSE(launcher.playing());
    launcher.press(context_, entry, feedback);
    menu.update(context_, idle, &entry, 0.016f, feedback, launcher);
    down(menu, entry, 1);
    press(menu, entry, Action::confirm);
    EXPECT_FALSE(menu.is_open());
    EXPECT_TRUE(launcher.playing()); // the launch scene: the start is under way
}

TEST_F(LooksMoreTest, ItClosesWhenItsTitleIsNoLongerThere)
{
    looks::MoreMenu menu;
    looks::Entry entry;
    entry.title_at = 0;
    press(menu, entry, Action::menu);
    ASSERT_TRUE(menu.is_open());
    library_.titles.erase(library_.titles.begin()); // the next one is at its place now
    InputFrame idle;
    menu.update(context_, idle, &entry, 0.016f, feedback, launcher);
    EXPECT_FALSE(menu.is_open());
}

TEST_F(LooksMoreTest, SquareAmongTheCoversGivesTheAutomaticOneBack)
{
    for (const char *sub : {"/custom-art", "/custom-art/square"})
        ::mkdir((library_.state_dir + sub).c_str(), 0755);
    const std::string main = library_.state_dir + "/custom-art/PPSA00001.png";
    const std::string second = library_.state_dir + "/custom-art/square/PPSA00001.png";
    looks::MoreMenu menu;
    menu.set_square_choice(true);
    looks::Entry entry;
    entry.title_at = 0;
    struct stat info{};
    for (const int item : {6, 7}) // the main cover, then the secondary one
    {
        ASSERT_EQ(save::write_atomic(main, "png"), "");
        ASSERT_EQ(save::write_atomic(second, "png"), "");
        context_.custom_art_changed = false;
        press(menu, entry, Action::menu);
        down(menu, entry, item);
        press(menu, entry, Action::confirm);
        press(menu, entry, Action::west);
        EXPECT_FALSE(menu.is_open());
        EXPECT_TRUE(context_.custom_art_changed);
        EXPECT_EQ(::stat(main.c_str(), &info) == 0, item == 7);
        EXPECT_EQ(::stat(second.c_str(), &info) == 0, item == 6);
    }
    // With none chosen there is nothing to undo.
    std::remove(main.c_str());
    context_.custom_art_changed = false;
    press(menu, entry, Action::menu);
    down(menu, entry, 6);
    press(menu, entry, Action::confirm);
    press(menu, entry, Action::west);
    EXPECT_TRUE(menu.is_open());
    EXPECT_FALSE(context_.custom_art_changed);
}

TEST_F(LooksMoreTest, ALookDrawsItsOwnMore)
{
    looks::MoreMenu menu;
    looks::MorePanel seen;
    int drawn = 0;
    menu.set_panel(
        [&](gfx::DrawList &, const looks::MorePanel &panel)
        {
            seen = panel;
            ++drawn;
        },
        0.3f);
    looks::Entry entry;
    entry.title_at = 0;
    gfx::DrawList list;
    menu.draw(list, context_);
    EXPECT_EQ(drawn, 0);
    press(menu, entry, Action::menu);
    down(menu, entry, 1);
    InputFrame idle;
    for (int i = 0; i < 30; ++i)
        menu.update(context_, idle, &entry, 0.016f, feedback, launcher);
    menu.draw(list, context_);
    EXPECT_EQ(drawn, 1);
    EXPECT_TRUE(list.empty()); // nothing of the panel the looks share
    EXPECT_EQ(seen.name, library_.titles[0].name);
    EXPECT_EQ(seen.choice, 1);
    EXPECT_FLOAT_EQ(seen.shown, 1.0f);
    ASSERT_GE(seen.rows.size(), 7u);
    EXPECT_EQ(seen.rows[0].label, "Launch");
    // Still drawn as it goes.
    press(menu, entry, Action::back);
    menu.update(context_, idle, &entry, 0.016f, feedback, launcher);
    menu.draw(list, context_);
    EXPECT_EQ(drawn, 2);
    EXPECT_LT(seen.shown, 1.0f);
}

// A game that stays on its network drive: how big it is and where, there.
TEST_F(LooksMoreTest, DetailsSayWhereANetworkGameIs)
{
    orion::Share drive;
    drive.id = "s1";
    drive.server = "192.0.2.20";
    drive.share = "ROMs";
    ASSERT_TRUE(orion::save_shares(library_.state_dir, {drive}));
    library::Title &game = library_.titles[0];
    game.system = "Nintendo - Game Boy Advance";
    game.path = library_.state_dir + "/shares/s1/gba/Moon Garden.gba";
    game.remote = "smb://s1/gba/Moon Garden.gba";
    game.bytes = 4'194'304;
    game.released = "2004-03-02";
    looks::MoreMenu menu;
    orion::TitleFacts facts;
    std::string size;
    menu.set_details_panel(
        [&](gfx::DrawList &, const orion::TitleDetails &details, float)
        {
            facts = details.facts();
            for (const orion::DetailRow &row : details.rows())
            {
                if (row.tag == orion::kDetailsSize)
                    size = row.value;
            }
        });
    looks::Entry entry;
    entry.title_at = 0;
    press(menu, entry, Action::menu);
    down(menu, entry, 1);
    press(menu, entry, Action::confirm);
    menu.update(context_, InputFrame{}, &entry, 0.016f, feedback, launcher);
    gfx::DrawList list;
    menu.draw(list, context_);
    EXPECT_EQ(facts.released, "Mar 2, 2004");
    EXPECT_EQ(facts.drive, "Network");
    EXPECT_EQ(facts.path, "\\\\192.0.2.20\\ROMs\\gba\\Moon Garden.gba");
    EXPECT_EQ(size, orion::format_bytes(4'194'304));
    std::remove((library_.state_dir + "/shares.json").c_str());
}

TEST_F(LooksMoreTest, ALookDrawsItsOwnDetails)
{
    looks::MoreMenu menu;
    int drawn = 0;
    int focus = -1;
    std::string name;
    float shown = 0.0f;
    menu.set_details_panel(
        [&](gfx::DrawList &, const orion::TitleDetails &details, float in)
        {
            ++drawn;
            focus = details.focus();
            name = details.facts().name;
            shown = in;
        });
    looks::Entry entry;
    entry.title_at = 0;
    InputFrame idle;
    gfx::DrawList list;
    press(menu, entry, Action::menu);
    menu.draw(list, context_);
    EXPECT_EQ(drawn, 0);
    down(menu, entry, 1);
    press(menu, entry, Action::confirm);
    for (int i = 0; i < 60; ++i)
        menu.update(context_, idle, &entry, 0.016f, feedback, launcher);
    list.clear();
    menu.draw(list, context_);
    EXPECT_EQ(drawn, 1);
    EXPECT_TRUE(list.empty()); // nor the kit's sheet
    EXPECT_EQ(name, library_.titles[0].name);
    EXPECT_FLOAT_EQ(shown, 1.0f);
    EXPECT_EQ(focus, 0);
    down(menu, entry, 3); // Favourites is the last that takes the focus
    menu.draw(list, context_);
    EXPECT_EQ(focus, 1);
    press(menu, entry, Action::back);
    EXPECT_FALSE(menu.is_open());
    menu.update(context_, idle, &entry, 0.016f, feedback, launcher);
    menu.draw(list, context_);
    EXPECT_LT(shown, 1.0f);
}

TEST_F(LooksMoreTest, ThePageComesInAfterThePanelAndGoesWithIt)
{
    looks::MoreMenu menu;
    looks::MorePanel seen;
    bool open = false;
    menu.set_panel(
        [&](gfx::DrawList &, const looks::MorePanel &panel)
        {
            seen = panel;
            open = panel.details != nullptr && panel.details->is_open();
        },
        0.2f);
    menu.set_page();
    looks::Entry entry;
    entry.title_at = 0;
    const auto rest = [&]()
    {
        for (int i = 0; i < 60; ++i)
            menu.update(context_, InputFrame{}, &entry, 0.016f, feedback, launcher);
        gfx::DrawList list;
        menu.draw(list, context_);
        EXPECT_TRUE(list.empty()); // nor the kit's sheet
    };
    const auto go = [&](Direction way)
    {
        InputFrame input;
        input.nav = way;
        menu.update(context_, input, &entry, 0.016f, feedback, launcher);
    };
    press(menu, entry, Action::menu);
    {
        gfx::DrawList list;
        menu.update(context_, InputFrame{}, &entry, 0.016f, feedback, launcher);
        menu.draw(list, context_);
        EXPECT_FLOAT_EQ(seen.behind, 0.0f); // More comes in first
    }
    rest();
    ASSERT_NE(seen.details, nullptr);
    EXPECT_EQ(seen.details->facts().name, library_.titles[0].name);
    EXPECT_FALSE(seen.details->rows().empty());
    EXPECT_FALSE(open);
    EXPECT_FLOAT_EQ(seen.behind, 1.0f);
    EXPECT_FLOAT_EQ(seen.front, 0.0f);
    // Only its row opens it; Circle brings More back, its row kept.
    go(Direction::right);
    EXPECT_FALSE(open);
    down(menu, entry, 1);
    press(menu, entry, Action::confirm);
    rest();
    EXPECT_TRUE(open);
    EXPECT_FLOAT_EQ(seen.front, 1.0f);
    EXPECT_FLOAT_EQ(seen.shown, 1.0f);
    press(menu, entry, Action::back);
    rest();
    EXPECT_TRUE(menu.is_open());
    EXPECT_FALSE(open);
    EXPECT_FLOAT_EQ(seen.front, 0.0f);
    EXPECT_EQ(seen.choice, 1);
    press(menu, entry, Action::back);
    EXPECT_FALSE(menu.is_open());
    rest();
    EXPECT_FLOAT_EQ(menu.shown(), 0.0f);
    // Opened again it starts on More.
    press(menu, entry, Action::menu);
    rest();
    EXPECT_FLOAT_EQ(seen.front, 0.0f);
}

TEST_F(LooksMoreTest, AsTilesItWalksTheColumnsAndStops)
{
    looks::MoreMenu menu;
    looks::MorePanel seen;
    menu.set_panel([&](gfx::DrawList &, const looks::MorePanel &panel) { seen = panel; }, 0.2f);
    menu.set_page();
    menu.set_columns(3);
    looks::Entry entry;
    entry.title_at = 0;
    press(menu, entry, Action::menu);
    const auto go = [&](Direction way)
    {
        InputFrame input;
        input.nav = way;
        menu.update(context_, input, &entry, 0.016f, feedback, launcher);
        gfx::DrawList list;
        menu.draw(list, context_);
        return seen.choice;
    };
    EXPECT_EQ(go(Direction::up), 0);
    EXPECT_EQ(go(Direction::left), 0);
    EXPECT_EQ(go(Direction::down), 1);
    EXPECT_EQ(go(Direction::down), 2);
    EXPECT_EQ(go(Direction::down), 2); // the column ends
    const int count = static_cast<int>(seen.rows.size());
    ASSERT_GT(count, 3);
    EXPECT_EQ(go(Direction::right), std::min(5, count - 1));
    EXPECT_FALSE(seen.details->is_open());
    for (int i = 0; i < count; ++i)
        go(Direction::right);
    EXPECT_EQ(seen.choice / 3, (count - 1) / 3);
    EXPECT_FALSE(seen.details->is_open()); // nothing past the last column
    const int last = seen.choice;
    EXPECT_EQ(go(Direction::left), last - 3);
}

TEST_F(LooksMoreTest, OnTabsLeftAndRightChangeTheTabAndUpAndDownStayOnIt)
{
    looks::MoreMenu menu;
    looks::MorePanel seen;
    menu.set_panel([&](gfx::DrawList &, const looks::MorePanel &panel) { seen = panel; }, 0.2f);
    menu.set_page();
    menu.set_tabs();
    looks::Entry entry;
    entry.title_at = 0;
    press(menu, entry, Action::menu);
    const auto go = [&](Direction way)
    {
        InputFrame input;
        input.nav = way;
        menu.update(context_, input, &entry, 0.016f, feedback, launcher);
        gfx::DrawList list;
        menu.draw(list, context_);
    };
    go(Direction::left);
    ASSERT_EQ(seen.tabs.size(), 3u);
    EXPECT_EQ(seen.tab, 0); // no tab before the first
    for (int i = 0; i < 20; ++i)
        go(Direction::down);
    EXPECT_EQ(seen.tab, 0);
    for (int tab = 1; tab < 4; ++tab)
    {
        go(Direction::right);
        EXPECT_EQ(seen.tab, std::min(tab, 2));
        const int choice = seen.choice;
        EXPECT_EQ(seen.rows[static_cast<std::size_t>(choice)].tab, seen.tab);
        if (tab < 3)
            EXPECT_NE(seen.rows[static_cast<std::size_t>(choice - 1)].tab, seen.tab); // its first
        go(Direction::up);
        EXPECT_EQ(seen.choice, choice);
    }
    go(Direction::left);
    EXPECT_EQ(seen.tab, 1);
    // They slide there, and turn round half way without a jump.
    const auto wait = [&](int frames)
    {
        for (int i = 0; i < frames; ++i)
            go(Direction::none);
    };
    wait(30);
    EXPECT_FLOAT_EQ(seen.tab_at, 1.0f);
    EXPECT_FLOAT_EQ(seen.tab_for, 1.0f);
    go(Direction::right);
    EXPECT_EQ(seen.tab_from, 1);
    wait(6);
    const float half = seen.tab_at;
    EXPECT_GT(half, 1.2f);
    EXPECT_LT(half, 1.8f);
    go(Direction::left);
    EXPECT_EQ(seen.tab, 1);
    EXPECT_EQ(seen.tab_from, 2);
    EXPECT_NEAR(seen.tab_at, half, 0.13f); // a frame of the slide, no more
    wait(30);
    EXPECT_FLOAT_EQ(seen.tab_at, 1.0f);
}

TEST_F(LooksMoreTest, APageOfDetailsOpensFromItsRowAndCircleComesBack)
{
    looks::MoreMenu menu;
    looks::MorePanel seen;
    menu.set_panel([&](gfx::DrawList &, const looks::MorePanel &panel) { seen = panel; }, 0.2f);
    menu.set_page();
    looks::Entry entry;
    entry.title_at = 0;
    const auto send = [&](Direction way, std::uint32_t pressed)
    {
        InputFrame input;
        input.nav = way;
        input.pressed = pressed;
        menu.update(context_, input, &entry, 0.016f, feedback, launcher);
        gfx::DrawList list;
        menu.draw(list, context_);
    };
    press(menu, entry, Action::menu);
    send(Direction::right, 0);
    ASSERT_NE(seen.details, nullptr);
    EXPECT_FALSE(seen.details->is_open());
    send(Direction::down, 0);
    send(Direction::none, action_bit(Action::confirm));
    EXPECT_TRUE(seen.details->is_open());
    send(Direction::left, 0);
    EXPECT_TRUE(seen.details->is_open());
    send(Direction::none, action_bit(Action::back));
    EXPECT_FALSE(seen.details->is_open());
    EXPECT_TRUE(menu.is_open());
    EXPECT_EQ(seen.choice, 1); // on its row still
    send(Direction::none, action_bit(Action::back));
    EXPECT_FALSE(menu.is_open());
}

TEST_F(LooksMoreTest, WithoutADeckRightDoesNothingInMore)
{
    looks::MoreMenu menu;
    looks::MorePanel seen;
    menu.set_panel([&](gfx::DrawList &, const looks::MorePanel &panel) { seen = panel; }, 0.2f);
    looks::Entry entry;
    entry.title_at = 0;
    press(menu, entry, Action::menu);
    InputFrame right;
    right.nav = Direction::right;
    menu.update(context_, right, &entry, 0.016f, feedback, launcher);
    gfx::DrawList list;
    menu.draw(list, context_);
    EXPECT_EQ(seen.details, nullptr);
    EXPECT_FLOAT_EQ(seen.front, 0.0f);
}

TEST_F(LooksMoreTest, SquareChoiceOffersBothCovers)
{
    // Blades: Choose main cover, then Choose secondary cover (the eighth
    // item), which opens a picker as the first does.
    looks::MoreMenu menu;
    menu.set_square_choice(true);
    looks::Entry entry;
    entry.title_at = 0;
    press(menu, entry, Action::menu);
    down(menu, entry, 7);
    press(menu, entry, Action::confirm);
    EXPECT_TRUE(menu.is_open());
    EXPECT_FALSE(context_.choices_changed);
}

TEST(LooksMore, OnlyInstalledGamesHaveTheirOwnPicture)
{
    library::Library library;
    library.state_dir = ::testing::TempDir() + "xiboca-own-picture";
    library::Title game;
    game.id = "PPSA00001";
    game.own_icon = "/user/appmeta/PPSA00001/icon0.png";
    EXPECT_TRUE(looks::own_picture_offered(library, game));
    library::Title rom;
    rom.id = "rom-000000000001";
    rom.system = "Nintendo - Game Boy Advance";
    rom.path = "/data/roms/gba/kart.gba";
    rom.rom = rom.path;
    rom.own_icon = "-";
    ::mkdir(library.state_dir.c_str(), 0755);
    ::mkdir((library.state_dir + "/custom-art").c_str(), 0755);
    ASSERT_EQ(save::write_atomic(library.state_dir + "/custom-art/rom-000000000001.png", "png"),
              "");
    EXPECT_FALSE(looks::own_picture_offered(library, rom));
}

TEST(LooksMore, AChosenSquareCoverAloneCanBeUndone)
{
    library::Library library;
    library.state_dir = ::testing::TempDir() + "xiboca-own-square";
    for (const char *sub : {"", "/custom-art", "/custom-art/square"})
        ::mkdir((library.state_dir + sub).c_str(), 0755);
    std::remove((library.state_dir + "/custom-art/square/PPSA00003.png").c_str());
    library::Title game;
    game.id = "PPSA00003"; // its own icon shows: own_icon stays empty
    EXPECT_FALSE(looks::own_picture_offered(library, game));
    ASSERT_EQ(save::write_atomic(library.state_dir + "/custom-art/square/PPSA00003.png", "png"),
              "");
    EXPECT_TRUE(looks::own_picture_offered(library, game));
}

TEST_F(LooksMoreTest, ChoosePictureShowsLaunchBoxsCoversAndCircleGoesBack)
{
    looks::MoreMenu menu;
    looks::Entry entry;
    entry.title_at = 0; // Astro: Choose picture is the seventh item
    press(menu, entry, Action::menu);
    down(menu, entry, 6);
    press(menu, entry, Action::confirm);
    EXPECT_TRUE(menu.is_open());
    press(menu, entry, Action::confirm); // nothing fetched yet: refused
    EXPECT_TRUE(menu.is_open());
    press(menu, entry, Action::back); // back to More
    EXPECT_TRUE(menu.is_open());
    EXPECT_TRUE(context_.backdrop_path.empty());
    press(menu, entry, Action::back);
    EXPECT_FALSE(menu.is_open());
}

TEST(LooksInput, L1AndR1StepTheChannelAlongTheLooksDirection)
{
    InputFrame r1;
    r1.pressed = action_bit(Action::jump_next);
    EXPECT_EQ(looks::look_input(false, r1, Direction::right).nav, Direction::right);
    InputFrame l1;
    l1.pressed = action_bit(Action::jump_prev);
    EXPECT_EQ(looks::look_input(false, l1, Direction::down).nav, Direction::up);
    EXPECT_EQ(looks::look_input(false, l1, Direction::none).nav, Direction::none);
    EXPECT_EQ(looks::look_input(true, r1, Direction::right).pressed, 0u);
}

} // namespace
} // namespace hui
