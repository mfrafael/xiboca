// Dashboard looks - A title's More menu (Options), its favourite (Square) and its channel.
// Copyright (C) 2026 mfrafael
// SPDX-License-Identifier: GPL-3.0-or-later
//
// As in ORION's library, in every look: Options on a title opens More over
// the look, and Square adds it to the player's favourites or takes it out
// (More has that too). Favourites are kept in <state_dir>/favourites.json,
// as ORION keeps them (library/favourites.hpp), and the looks show them in a
// Favorites channel, first, while there are any; a favourite stays in its
// own channel as well.
//
// More offers, as ORION's does: Launch; Details (orion/title_details.hpp);
// Open case, the launch scene's case opened and nothing started; the
// favourite; Play with, for a game more than one emulator or core plays;
// Hide this title, which takes it out of every channel into Hidden, last,
// where Show this title puts it back; Rename, on the on-screen keyboard
// (empty gives it its own name back). Hidden titles, names and players are
// ORION's own prefs.json (orion/prefs.hpp), so ORION's library agrees.
//
// Then where it is shown: Move to Game Library, Emulators or Apps, the
// channels it is not in. That choice is kept in <state_dir>/channels.txt
// ("<ID>\t<games|retro|apps>" a line); a title moved back to the channel it
// would be in anyway leaves the file.

#pragma once

#include "app/concept.hpp"
#include "core/input.hpp"
#include "gfx/draw_list.hpp"
#include "looks/cover_grid.hpp"
#include "looks/content.hpp"
#include "orion/title_details.hpp"
#include "looks/typing.hpp"

#include <functional>
#include <string>
#include <utility>
#include <vector>

namespace hui::library
{
struct Library;
struct Title;
struct Player;
} // namespace hui::library

namespace hui::looks
{

// The channel a title is in by what it is: games for an emulator in Retro
// Games, the console's games in Game Library, anything else in Apps.
Kind own_channel(const library::Title &title);
// The channel it is shown in: the player's choice, else its own.
Kind channel_of(const library::Library &library, const library::Title &title);
// Reads <state_dir>/channels.txt, favourites.json and prefs.json's hidden
// titles into Library::channels, ::favourites and ::hidden (none when absent).
void load_choices(library::Library &library);
bool is_favourite(const library::Library &library, const std::string &id);
bool is_hidden(const library::Library &library, const std::string &id);
// Writes prefs.json with a title hidden or shown again.
std::string set_hidden(const library::Library &library, const std::string &id, bool on);
// The emulator (and core) a game for one starts in: the player's choice
// (Play with, prefs.json), else the one that found it, with RetroArch the
// system's first core. No app when none is installed.
library::Player player_of(const library::Library &library, const library::Title &title);
library::Player player_of(const library::Library &library, const orion::LibraryPrefs &prefs,
                          const library::Title &title);
// A game of a system the player turned off (Settings, Emulators).
bool system_off(const library::Library &library, const library::Title &title);
// Writes favourites.json with a title added or taken out (as move_to does).
std::string set_favourite(const library::Library &library, const std::string &id, bool on);
// Writes the file with a title shown in a channel (games, retro or apps);
// the app reads it again (app::Context::choices_changed, load_choices)
// and the channels are made again. Empty when written, else why not.
std::string move_to(const library::Library &library, const std::string &id, Kind kind);

// The entry focused in a look that keeps a place in each of its channels;
// none when the open channel is empty.
const Entry *focused_entry(const std::vector<Section> &all, const std::vector<int> &index,
                           int active);

// The input a look acts on this frame: nothing while More took it; else
// L2 and R2 as a step to the next and previous channel, along next (the
// direction that goes on to the next channel in that look). With
// Direction::none the look reads L2 and R2 itself.
InputFrame look_input(bool taken, const InputFrame &raw, Direction next);

class Launcher;

// Use its own picture is for a title installed on the console (its
// package's icon), never a ROM: one it came with, or a chosen one to undo.
bool own_picture_offered(const library::Library &library, const library::Title &title);

// More as a look that draws its own gets it (MoreMenu::set_panel): the
// title it is for and its rows.
struct MorePanel
{
    struct Row
    {
        std::string label;
        std::string hint;
        int tab = 0; // MorePanel::tabs
    };
    std::string heading; // "More", "Play with", "Choose a disc"
    std::string name;
    const Entry *entry = nullptr;
    std::vector<Row> rows;
    int choice = 0;
    // MoreMenu::set_tabs: the tabs' names, the one open (its rows are those
    // with the same Row::tab), and 0..1 since it opened. None for a list.
    std::vector<std::string> tabs;
    int tab = 0;
    float tab_for = 1.0f;
    // As the tabs slide: the one left, and where they are (1.5 half way from
    // tab 1 to tab 2).
    int tab_from = 0;
    float tab_at = 0.0f;
    bool favourite = false; // Square works on it (More itself)
    float shown = 0.0f;     // 0..1, coming in or going
    // MoreMenu::set_page: the details, how far what is on the panel came in
    // once it was there, and the turn to their page (0 More, 1 the details).
    const orion::TitleDetails *details = nullptr;
    float behind = 0.0f;
    float front = 0.0f;
};

class MoreMenu
{
  public:
    MoreMenu();

    // Blades: Choose main cover (the large picture) and Choose secondary
    // cover (its card and list) in place of Choose picture.
    void set_square_choice(bool on)
    {
        square_choice_ = on;
    }

    // A look's own More in place of the panel the looks share: drawn by
    // draw, and this many seconds coming in.
    void set_panel(std::function<void(gfx::DrawList &, const MorePanel &)> draw, float seconds)
    {
        panel_ = std::move(draw);
        fade_for_ = seconds;
    }

    // And its own details page, in the same time.
    using DetailsPanel =
        std::function<void(gfx::DrawList &, const orion::TitleDetails &, float shown)>;
    void set_details_panel(DetailsPanel draw)
    {
        details_panel_ = std::move(draw);
    }

    // With set_panel: the same drawing shows the details as a page of their
    // own (MorePanel.front says how far the page turned). Only their row
    // opens them, and Circle comes back to More.
    void set_page()
    {
        page_ = true;
    }
    // With set_panel: the rows are sorted on tabs (Play, Edit, Organize);
    // Left and Right change the tab.
    void set_tabs()
    {
        tabbed_ = true;
    }
    // With set_panel: the rows are tiles, this many to a column, filled
    // column by column; Left and Right walk the columns. 0: a list.
    void set_columns(int high)
    {
        high_ = high;
    }
    // 0..1, the menu coming in or going.
    float shown() const
    {
        return shown_;
    }

    // Options on a title opens More; Square adds it to the favourites or
    // takes it out, menu or not. While More, or what it opened (the
    // details, the keyboard, the open case), is up it takes the input and
    // this returns true: up and down choose, Cross does it, Circle goes
    // back, Options closes. Launch and Open case go through launcher, which
    // has it ask for the disc of a game on several.
    bool update(app::Context &context, const InputFrame &input, const Entry *focused, float dt,
                app::Feedback &feedback, Launcher &launcher);
    // Over everything the look drew, under the launch scene.
    void draw(gfx::DrawList &list, const app::Context &context) const;

    bool is_open() const
    {
        return mode_ != Mode::closed;
    }

  private:
    enum class Mode
    {
        closed,
        list,     // More
        players,  // Play with
        discs,    // which disc of a game on several to start
        copying,  // a game on a network drive made ready, then started
        typing,   // Rename, on the keyboard
        details,  // the title's page
        pictures, // Choose picture: every source's covers
        looking,  // Open case: the launch scene's case, open
    };
    enum class Do
    {
        launch,
        details,
        open_case,
        favourite,
        play_with,
        hide,
        rename,
        picture,
        square_picture,
        own_picture,
        move,
        player,
        disc,
        stop, // copying: give up
    };
    struct Item
    {
        Do what = Do::launch;
        Kind kind = Kind::games; // move: where to
        int player = -1;         // player: which of players_for; disc: of Title::discs
    };
    void open_list(const app::Context &context);
    void open_players(const app::Context &context);
    void open_copy(app::Context &context, const Entry &entry, int disc);
    void follow_copy(app::Context &context, app::Feedback &feedback, Launcher &launcher);
    orion::TitleFacts facts_of(const app::Context &context) const;
    void open_details(const app::Context &context, app::Feedback &feedback);
    void move_page(float dt);
    int row_after(Direction way) const;
    static int tab_of(Do what);
    float tab_at() const; // MorePanel::tab_at
    void act(app::Context &context, const Item &item, app::Feedback &feedback, Launcher &launcher);
    void favourite(app::Context &context, int title_at, app::Feedback &feedback);
    void rename(app::Context &context, app::Feedback &feedback);
    void take_picture(app::Context &context, app::Feedback &feedback);
    void own_picture(app::Context &context, app::Feedback &feedback);
    void automatic_picture(app::Context &context, app::Feedback &feedback);
    std::string label_of(const app::Context &context, const Item &item) const;
    std::string hint_of(const app::Context &context, const Item &item) const;
    void draw_list(gfx::DrawList &list, const app::Context &context, float a) const;
    void say(std::string note);

    std::function<void(gfx::DrawList &, const MorePanel &)> panel_;
    DetailsPanel details_panel_;
    float details_shown_ = 0.0f; // 0..1, with details_panel_
    float fade_for_ = 0.15f;
    bool page_ = false;      // set_page
    bool tabbed_ = false;    // set_tabs
    float tab_for_ = 1.0f;   // MorePanel::tab_for
    int tab_from_ = 0;       // MorePanel::tab_from
    float tab_start_ = 0.0f; // where the tabs were as they began to slide
    int high_ = 0;           // set_columns
    float behind_ = 0.0f;    // 0..1, the details out from under More
    float front_ = 0.0f;     // 0 More in front, 1 the details
    Mode mode_ = Mode::closed;
    Mode listed_ = Mode::closed; // the list shown, also while it goes
    int title_at_ = -1;
    std::string title_id_; // the title there as it opened
    Entry entry_;
    int disc_ = -1;         // copying: the disc it is of, or -1
    float copy_for_ = 0.0f; // and how long it has taken
    std::vector<Item> items_;
    int choice_ = 0;
    float shown_ = 0.0f; // 0..1, the menu fading in and out
    std::string note_;   // what was done, for a moment after
    float note_for_ = 0.0f;
    Typing typing_; // Rename
    CoverGrid covers_;
    std::string picture_sources_; // Choose picture's hint: its sources
    bool square_choice_ = false;
    bool picking_square_ = false; // the picker shows Square pictures
    bool showing_ = false;        // context.backdrop_path is the cover viewed
    orion::TitleDetails details_;
};

} // namespace hui::looks
