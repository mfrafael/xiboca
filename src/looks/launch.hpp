// Dashboard looks - Starting the title a tile stands for.
// Copyright (C) 2026 mfrafael
// SPDX-License-Identifier: GPL-3.0-or-later
//
// A title cannot start while this app is in front (the system refuses with
// 0x8094000f), so the start is handed over as ORION does it: the title goes
// into <state_dir>/launch-request.txt, the launch helper (payload/launcher)
// goes to the console's ELF loader, and the app closes itself a moment
// later. The helper waits for that, starts the title, and when the title
// closes starts this app again. A program (an ELF in a payloads folder) goes
// to the ELF loader itself and the app stays.
//
// The console's own titles start (games, apps, programs), and games for an
// emulator in the app that plays them (RetroArch with the system's first
// core, or the emulator and core the player chose: More, Play with). Every step is appended to
// <state_dir>/launch.txt, and the helper adds its own to launch-helper.txt beside it.
//
// A game is not left at once: ORION's launch scene plays first
// (orion/launch_scene.hpp), the case standing up and opening, its disc or
// cartridge going into its machine, and the app closes as the screen goes
// dark. Its pictures are the tile's: the cover on the case, a square of it
// printed on the disc, a strip of it on a cartridge's label. Apps and
// programs, and reduced motion, leave as before.

#pragma once

#include "app/concept.hpp"
#include "core/stack_thread.hpp"
#include "looks/content.hpp"
#include "orion/launch_scene.hpp"

#include <atomic>
#include <functional>
#include <string>

namespace hui::looks
{

// LaunchBox's picture of a title's disc, or of its cartridge's front, when
// the player asked for them (Settings, Metadata) and one was saved
// (<state>/launchbox-art/disc or cart); "" otherwise.
std::string disc_picture(const app::Context &context, const library::Title &title);
std::string cart_picture(const app::Context &context, const library::Title &title);
// The middle of a picture of that size, of a cartridge label's shape.
gfx::Rect label_uv(int width, int height);

class Launcher
{
  public:
    // Confirm on a tile. Plays the cue; says on the system's pop-up why a
    // title did not start. Nothing for a tile that is not a title, or while
    // a start is under way.
    // A game on several discs is not started yet: More asks which
    // (take_question) and presses again with it, a place in Title::discs.
    void press(app::Context &context, const Entry &entry, app::Feedback &feedback, int disc = -1,
               bool from_drive = false);

    // True once after such a press: the tile whose disc is to be chosen.
    bool take_question(Entry *entry);

    // True once after a press on a game that is still on a network drive: it
    // is made ready first (More does it), then pressed again with the same
    // disc, and from_drive when its emulator reads it where it is.
    bool take_copy(Entry *entry, int *disc);
    // Whether what plays the game could read it on its drive: RetroArch, for
    // what it opens through its own files (a 7z it unpacks from a real one).
    static bool can_stream(const library::Library &library, const library::Title &title,
                           const std::string &remote);

    // More, Open case: the launch scene's case opens and stays open, its
    // disc or cartridge in it, until close_look(); nothing starts. False
    // (and nothing shown) for a title that has no case, or with reduced
    // motion.
    bool look(app::Context &context, const Entry &entry, app::Feedback &feedback);
    void close_look()
    {
        scene_.close();
    }

    // Runs `hand_over` beside the frames (its files and the loader can take
    // seconds) and closes the app `after` seconds from now, or when it is
    // done if that is later. What it returns is why the title did not start;
    // "" when it does.
    void leave(const library::Title &title, float after, std::function<std::string()> hand_over);

    // Counts down to closing the app.
    void update(app::Context &context, float dt);

    // The launch scene, over everything the look drew; nothing when none.
    void draw(gfx::DrawList &list) const;

    // A start is under way: the app is about to close.
    bool leaving() const
    {
        return exit_in_ > 0.0f;
    }

    // The launch scene is playing (off the console too, where nothing
    // starts: it shows for the pictures).
    bool playing() const
    {
        return scene_.running();
    }

  private:
    // The scene's title has a disc or cartridge picture of its own: the app
    // loads it (Context::disc_wanted) and the scene takes it when it is up.
    void want_picture(const app::Context &context, const library::Title &title);

    float exit_in_ = 0.0f;
    std::string leaving_for_;
    std::string why_;
    std::atomic<bool> handed_{false};
    bool asking_ = false;
    bool copying_ = false; // take_copy, with asked_ and this disc
    int copy_disc_ = -1;
    Entry asked_;
    orion::LaunchScene scene_;
    std::string picture_; // the file wanted; "" for none
    bool cartridge_ = false;
    StackThread handing_; // last: it writes why_ and handed_
};

} // namespace hui::looks
