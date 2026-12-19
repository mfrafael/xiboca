// Dashboard looks - The Settings screen: one page per tile of the Settings channel.
// Copyright (C) 2026 mfrafael
// SPDX-License-Identifier: GPL-3.0-or-later
//
// Every look opens the same screen, the way More is the same in all of them:
// the rows of the tile's page (ui::Form), which the look draws itself. Sound
// and System edit app::Context::settings, which the app applies and saves
// (Context::settings_changed). Metadata lists where pictures come from
// (looks/metadata_sources.hpp), each source with a page of its own, and the
// shape of each system's tiles; it edits the library's prefs, saved once
// the player rests or leaves (Context::metadata_changed). Emulators lists the
// emulated systems, each with a page: whether it shows and what its games
// start in (looks/emulator_settings.hpp); it edits the same prefs.
//
//   looks::SettingsScreen settings_;
//   ...update: Cross on a Settings tile opens its page; while open it takes
//   the input (true). Circle goes back a page, then closes.
//   const bool taken = settings_.update(context_, raw, focused, dt, feedback);
//   ...draw, after everything the look drew:
//   settings_.draw(list, context_);

#pragma once

#include "app/concept.hpp"
#include "core/settings.hpp"
#include "looks/art_cleanup.hpp"
#include "looks/content.hpp"
#include "looks/drive_folders.hpp"
#include "looks/emulator_settings.hpp"
#include "looks/network.hpp"
#include "looks/typing.hpp"
#include "orion/prefs.hpp"
#include "ui/form.hpp"

#include <functional>
#include <string>
#include <utility>
#include <vector>

namespace hui::looks
{

// Where the chosen opening's frames and sound are (Settings, System, Boot
// video): assets/boot for the classic one, assets/boot-kinect for the
// Kinect update's; tools/pack-boot-video.py makes both.
std::string boot_folder(const std::string &assets, const Settings &settings);

// The screen as a look that draws its own gets it (SettingsScreen::set_panel).
struct SettingsPanel
{
    struct Row
    {
        std::string label;
        std::string value;     // what it is set to; empty for one that only acts
        bool sideways = false; // Left and Right change it
        bool dim = false;
    };
    Role page = Role::sound;
    std::string name;  // the page's, or the one opened in it
    std::string above; // the page the latter is in; else empty
    std::vector<Row> rows;
    int focus = -1;
    std::string description; // the focused row's
    float shown = 0.0f;      // 0..1, coming in or going
    // Triangle shows the boot video chosen: offered on its row.
    bool previews = false;
    bool previewing = false;
    float preview = 0.0f; // 0..1, its picture coming in or going
};

// The boot video's picture (Context::boot_preview_texture; black until it
// has one) at a place on the screen, over a soft shadow.
void draw_preview(gfx::DrawList &list, std::uint32_t texture, const gfx::Rect &at);

// A kind of computer the sharing guide tells of ("Windows").
std::string guide_name(int guide);

class SettingsScreen
{
  public:
    // A look's own panel in place of the one the looks share, and the
    // seconds it takes coming in.
    void set_panel(std::function<void(gfx::DrawList &, const SettingsPanel &)> draw, float seconds)
    {
        panel_ = std::move(draw);
        fade_for_ = seconds;
    }

    void open(app::Context &context, Role page, app::Feedback &feedback);
    // A look that is left (a swipe to another) closes it without a sound,
    // what Metadata changed saved first.
    void close_quietly(app::Context &context);
    // Cross on a Settings tile (focused) opens its page. While the screen is
    // open it takes the input and this returns true.
    bool update(app::Context &context, const InputFrame &input, const Entry *focused, float dt,
                app::Feedback &feedback);
    void draw(gfx::DrawList &list, const app::Context &context) const;
    bool previewing() const
    {
        return previewing_;
    }

    bool is_open() const
    {
        return open_;
    }
    // 0..1, coming in or going.
    float shown() const
    {
        return shown_;
    }
    // The rows shown now (for tests and the tour).
    int row_count() const
    {
        return form_.row_count();
    }
    const std::string &row_label(int index) const
    {
        return form_.row_at(index).label;
    }
    const std::string &row_text(int index) const
    {
        return form_.row_at(index).text;
    }
    const std::string &row_description(int index) const
    {
        return form_.row_at(index).description;
    }
    int focus() const
    {
        return form_.focus();
    }
    const std::string &row_choice(int index) const
    {
        return form_.choice_text(form_.row_at(index).id);
    }
    // Other places than the console's for drives (tests, the PC preview).
    void set_mounts(std::vector<std::string> mounts)
    {
        mounts_ = std::move(mounts);
    }
    // The keyboard, when it is up.
    const Typing &typing() const
    {
        return typing_;
    }
    const std::string &row_value(int index) const
    {
        return form_.value_text(form_.row_at(index).id);
    }

  private:
    // Metadata's pages: its list, a source's page, the shapes; Emulators':
    // its list, a system's page, the emulators found.
    enum class Sub
    {
        top,
        source,
        shapes,
        cleanup,
        system,
        found,
        drive,  // Game Locations': one drive, the search for one, what a machine
        search, // found shares
        folders,
        place,   // a folder of a USB drive's in the list
        start,   // "Where are your games?", and the pages it leads to
        plugged, // a USB drive's folders of games
        local,
        guides,
        steps,
        ready, // a drive just added: what was found on it
    };
    // What the keyboard is up for.
    enum class Field
    {
        address,
        user,
        password,
    };
    void build(const app::Context &context);
    void build_emulators(const app::Context &context);
    void apply_emulators(app::Context &context, int id, ui::Event event);
    void build_network(const app::Context &context);
    void apply_network(app::Context &context, int id, ui::Event event, app::Feedback &feedback);
    void follow_network(const app::Context &context);
    void build_start(const app::Context &context);
    bool apply_start(app::Context &context, int id, app::Feedback &feedback);
    void turn(const app::Context &context, Sub to);
    void type(Field field);
    void typed(app::Context &context, app::Feedback &feedback);
    static bool has_places(const app::Context &context);
    bool wants_start(const app::Context &context);
    void finish_start(const app::Context &context);
    void follow_drives(const app::Context &context);
    void keep_folder(app::Context &context, const std::string &path, app::Feedback &feedback);
    void follow_scan(const app::Context &context);
    std::string sub_name() const;
    std::string cleaning_text() const;
    void follow_cleaning(const app::Context &context, app::Feedback &feedback);
    SettingsPanel panel() const;
    void apply(app::Context &context, int id, ui::Event event, app::Feedback &feedback);
    void save(app::Context &context);
    bool can_preview() const;

    std::function<void(gfx::DrawList &, const SettingsPanel &)> panel_;
    float fade_for_ = 0.15f;
    bool open_ = false;
    Role page_ = Role::sound;
    Sub sub_ = Sub::top;
    int source_ = 0; // Sub::source: which, in ordered_sources' order
    orion::LibraryPrefs prefs_;
    bool dirty_ = false;                   // prefs_ changed since they were saved
    float rest_ = 0.0f;                    // seconds since the last change
    std::vector<std::string> systems_;     // Sub::shapes: one row each
    std::vector<EmulatedSystem> emulated_; // Emulators: one row each
    std::string system_;                   // Sub::system: which
    bool scanning_ = false;                // the games are being looked for again
    int generation_ = 0;                   // the library's, as the rows were made
    std::string drive_;                    // Sub::drive: which, by its id
    std::string drive_name_;               // and its name
    bool sure_ = false;                    // Remove was pressed once
    std::string place_;                    // Sub::place: its folder
    int place_at_ = 0;
    Typing typing_;
    std::vector<std::string> mounts_ = console_mounts();
    DriveLook drive_look_;
    DriveLook::Result on_drives_;
    Field field_ = Field::address;
    std::string user_;         // typed, its password being typed
    int guide_ = 0;            // Sub::steps: which computer's
    bool guided_ = false;      // Game Locations' pages were opened from Sub::start
    bool first_ = false;       // which opened by itself: the first run
    bool first_asked_ = false; // whether this is one was looked at
    bool network_scanning_ = false;
    int network_revision_ = -1;  // Network's, as the rows were made
    int network_generation_ = 0; // and the library's
    Leftovers leftovers_;        // Sub::cleanup: what would go
    Cleaner cleaner_;
    bool cleaning_ = false; // cleaner_ started, its end not shown yet
    float shown_ = 0.0f;    // 0..1, fading in and out
    bool previewing_ = false;
    float preview_ = 0.0f; // 0..1, the boot video sliding in and out
    ui::Form form_;
};

} // namespace hui::looks
