// Dashboard looks - Tests for the search Triangle opens (looks/search.hpp).
// Copyright (C) 2026 mfrafael
// SPDX-License-Identifier: GPL-3.0-or-later

#include "concept_fixture.hpp"

#include "concepts/concepts.hpp"
#include "looks/launch.hpp"
#include "looks/more.hpp"
#include "looks/search.hpp"

#include <gtest/gtest.h>

#include <string>
#include <vector>

namespace hui
{
namespace
{

using Names = std::vector<std::string>;

class LooksSearchTest : public testing::ConceptFixture
{
  protected:
    void add(const char *id, const char *name, const char *system = "")
    {
        library::Title title;
        title.id = id;
        title.name = name;
        title.system = system;
        title.platform = library::Platform::ps5;
        library_.titles.push_back(title);
    }
    void SetUp() override
    {
        add("rom-1", "Pok\xC3\xA9mon Red", "Nintendo - Game Boy");
        add("rom-2", "Metal Gear Solid", "Sony - PlayStation");
        add("rom-3", "Super Metroid", "Nintendo - Super Nintendo Entertainment System");
        add("PPSA00004", "Solid State Metal");
        add("rom-5", "Metal Slug", "MAME");
        add("rom-6", "Heavymetal", "MAME");
    }
    Names found(const char *typed)
    {
        Names names;
        for (const looks::Entry &entry : looks::find_titles(context_, typed).entries)
            names.push_back(entry.title);
        return names;
    }
    bool step(Action action, Direction nav = Direction::none)
    {
        InputFrame input;
        input.pressed = action == Action::count ? 0u : action_bit(action);
        input.nav = nav;
        return search.update(context_, input, nullptr, 0.016f, feedback, launcher, menu);
    }

    app::Feedback feedback;
    looks::Launcher launcher;
    looks::MoreMenu menu;
    looks::Search search;
};

TEST(LooksSearchText, HasNoAccentsCaseOrMarks)
{
    EXPECT_EQ(looks::search_text("Pok\xC3\xA9mon: RED"), "pokemon red");
    EXPECT_EQ(looks::search_text("\xC5\x8Ckami"), "okami");
    EXPECT_EQ(looks::search_text("Marvel\xE2\x80\x99s  Spider-Man\xE2\x84\xA2"),
              "marvels spider man");
    EXPECT_EQ(looks::search_text("Kirby's S.T.A.R. "), "kirbys star");
    EXPECT_EQ(looks::search_text("\xC3"), "\xC3"); // cut in the middle of a letter
}

TEST_F(LooksSearchTest, NamesThatBeginWithTheTextComeFirst)
{
    EXPECT_EQ(found("metal"),
              (Names{"Metal Gear Solid", "Metal Slug", "Solid State Metal", "Heavymetal"}));
    EXPECT_EQ(found("POKEMON"), (Names{"Pok\xC3\xA9mon Red"}));
    EXPECT_EQ(found("solid metal"), (Names{"Metal Gear Solid", "Solid State Metal"}));
    EXPECT_TRUE(found("").empty());
    EXPECT_TRUE(found(" - ").empty());
    EXPECT_TRUE(found("zelda").empty());
}

TEST_F(LooksSearchTest, EverySystemIsSearchedAndSaidButNotTheHidden)
{
    const looks::Section metal = looks::find_titles(context_, "metal");
    EXPECT_EQ(metal.entries[0].detail, "PlayStation");
    EXPECT_EQ(metal.entries[2].detail, "PlayStation 5");
    library_.hidden = {"rom-5"};
    EXPECT_EQ(found("metal slug"), Names{});
}

TEST_F(LooksSearchTest, TriangleOpensItAndCircleClosesIt)
{
    EXPECT_FALSE(step(Action::count));
    EXPECT_TRUE(step(Action::north));
    EXPECT_TRUE(search.is_open());
    EXPECT_TRUE(step(Action::count));
    EXPECT_TRUE(step(Action::back));
    EXPECT_FALSE(search.is_open());
    EXPECT_FALSE(step(Action::count));
}

// The kit's tones for keys are placeholders, a beep that rises to the right.
TEST_F(LooksSearchTest, TypingSoundsAsMovingDoes)
{
    step(Action::north);
    for (const Action action : {Action::confirm, Action::north, Action::west})
    {
        feedback.cues.clear();
        step(action); // a letter, the space, a backspace
        ASSERT_EQ(feedback.cues.size(), 1u);
        EXPECT_EQ(feedback.cues[0].cue, audio::Cue::focus);
        EXPECT_FLOAT_EQ(feedback.cues[0].pitch, 1.0f);
    }
}

TEST_F(LooksSearchTest, ATitleFoundStartsAndHasItsMore)
{
    step(Action::north);
    step(Action::confirm); // the key in front: "g", in Metal Gear Solid and Metal Slug
    step(Action::menu);    // to what was found
    step(Action::menu);    // its More
    EXPECT_TRUE(menu.is_open());
    step(Action::back);
    EXPECT_FALSE(menu.is_open());
    EXPECT_TRUE(search.is_open());
    step(Action::confirm);
    EXPECT_TRUE(launcher.playing());
}

TEST_F(LooksSearchTest, ItAsksForTheDiscOfAGameOnSeveral)
{
    library_.titles[1].discs = {{"Disc 1", "/one", "/one"}, {"Disc 2", "/two", "/two"}};
    step(Action::north);
    step(Action::confirm);
    step(Action::menu);
    step(Action::confirm);
    step(Action::count);
    EXPECT_TRUE(menu.is_open());
    EXPECT_FALSE(launcher.playing());
}

TEST_F(LooksSearchTest, TheFocusSurvivesAGameThatGoes)
{
    step(Action::north);
    step(Action::confirm);
    step(Action::menu);
    step(Action::count, Direction::right); // Metal Slug, the last
    library_.titles.erase(library_.titles.begin() + 1);
    ++library_.generation;
    step(Action::count);
    step(Action::menu);
    EXPECT_TRUE(menu.is_open());
}

// The same in every look: Triangle opens it, over the tile in front, and the
// look behind stays where it is.
TEST_F(LooksSearchTest, EveryLookHasIt)
{
    for (const auto make :
         {concepts::make_blades, concepts::make_nxe, concepts::make_kinect, concepts::make_metro})
    {
        auto design = make(context_);
        design->enter();
        send(*design, idle(), 1.0f);
        const std::string at = context_.place_title;
        send(*design, press(Action::north), 0.5f);
        EXPECT_TRUE(played(audio::Cue::modal_open)) << design->info().id;
        send(*design, nav(Direction::right), 0.5f);
        send(*design, nav(Direction::down), 0.5f);
        EXPECT_EQ(context_.place_title, at) << design->info().id;
        expect_drawable(*design);
        send(*design, press(Action::back), 0.5f);
        EXPECT_TRUE(played(audio::Cue::modal_close)) << design->info().id;
    }
}

} // namespace
} // namespace hui
