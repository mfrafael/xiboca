// Dashboard looks - The Settings screen: one page per tile of the Settings channel.
// Copyright (C) 2026 mfrafael
// SPDX-License-Identifier: GPL-3.0-or-later

#include "looks/settings_screen.hpp"

#include "looks/languages.hpp"
#include "looks/network.hpp"
#include "looks/settings_rows.hpp"

#include "core/i18n.hpp"
#include "library/emulators.hpp"
#include "looks/buttons.hpp"
#include "looks/metadata_sources.hpp"
#include "ui/fonts.hpp"

#include <algorithm>
#include <cmath>
#include <string>
#include <utility>
#include <vector>

namespace hui::looks
{

using namespace settings_rows;

using i18n::tr;
using i18n::trf;

namespace
{

constexpr float kSaveAfter = 0.75f; // prefs are written once the player rests

std::vector<std::string> levels()
{
    std::vector<std::string> all;
    all.push_back(tr("Off"));
    for (int i = 1; i <= 10; ++i)
        all.push_back(std::to_string(i));
    return all;
}

const char *page_name(Role page)
{
    switch (page)
    {
    case Role::metadata:
        return i18n::marked("Metadata");
    case Role::sound:
        return i18n::marked("Sound");
    case Role::system:
        return i18n::marked("System");
    case Role::dashboard:
        return i18n::marked("Dashboard");
    case Role::locations:
        return i18n::marked("Game Locations");
    case Role::emulators:
        return i18n::marked("Emulators");
    default:
        return i18n::marked("Settings");
    }
}

bool is_page(Role role)
{
    return role == Role::metadata || role == Role::sound || role == Role::system ||
           role == Role::dashboard || role == Role::emulators || role == Role::locations;
}

// The pages that edit the library's prefs.
bool edits_prefs(Role page)
{
    return page == Role::metadata || page == Role::emulators;
}

// The tiles with pages inside: Circle comes back from one to the list.
bool has_pages(Role page)
{
    return edits_prefs(page) || page == Role::locations;
}

// The library's systems, each once: PS5 and PS4 first (the Game Library),
// then the emulated ones as the Emulators channel names and orders them
// (Game Boy games on the Game Boy Color's).
std::vector<std::string> library_systems(const library::Library &library)
{
    std::vector<std::string> systems;
    for (const library::Title &title : library.titles)
    {
        const std::string system = shape_system(title);
        if (!system.empty() && std::find(systems.begin(), systems.end(), system) == systems.end())
            systems.push_back(system);
    }
    const auto rank = [](const std::string &system)
    {
        return system == "PS5" ? 0 : system == "PS4" ? 1 : 2;
    };
    std::sort(systems.begin(), systems.end(),
              [&rank](const std::string &a, const std::string &b)
              {
                  if (rank(a) != rank(b))
                      return rank(a) < rank(b);
                  const auto order = [](const std::string &s)
                  { return std::pair{system_maker(s), system_console(s)}; };
                  return order(a) < order(b);
              });
    return systems;
}

} // namespace

void SettingsScreen::build(const app::Context &context)
{
    const Settings &s = context.settings;
    form_.clear();
    switch (page_)
    {
    case Role::sound:
        form_.add_choice(kMusic, tr("Music"), levels(), s.music_volume).description =
            tr("Your own songs, put in /data/xiboca/music");
        form_.add_choice(kEffects, tr("Sound effects"), levels(), s.sfx_volume).description =
            tr("The swooshes of the looks and of opening a game");
        form_.add_choice(kMenu, tr("Menu sounds"), levels(), s.ui_volume).description =
            tr("Moving, choosing and going back");
        form_.add_choice(kTitleMusic, tr("Game music"), levels(), s.title_volume).description =
            tr("A PlayStation game's own song while it is chosen");
        break;
    case Role::system:
    {
        form_
            .add_choice(kBootVideo, tr("Boot video"), {tr("Off"), tr("Classic"), tr("Kinect")},
                        s.boot_video ? 1 + s.boot_intro : 0)
            .description = tr("The Xbox 360 opening while the dashboard starts");
        form_.add_choice(kButtons, tr("Buttons"), {"Xbox", "PlayStation"}, s.xbox_glyphs ? 0 : 1)
            .description = tr("How the dashboard names the controller's buttons");
        form_
            .add_choice(kEndless, tr("Endless scrolling"), {tr("Off"), tr("On")}, s.endless ? 1 : 0)
            .description = tr("After the last game comes the first again");
        form_.add_action(kControls, tr("Controls")).description =
            tr("What each button does. A click on the touchpad shows it too");
        std::vector<std::string> names;
        int at = 0;
        for (const Language &one : context.languages)
        {
            if (one.code == s.language)
                at = static_cast<int>(names.size());
            names.push_back(one.name);
        }
        if (names.size() > 1)
            form_.add_choice(kLanguage, tr("Language"), std::move(names), at).description =
                tr("Games keep their own names");
        break;
    }
    case Role::dashboard:
        for (std::size_t i = 0; i < context.looks.size(); ++i)
        {
            const app::LookName &look = context.looks[i];
            ui::FormRow &row = form_.add_action(kLookRow + static_cast<int>(i), look.name);
            if (static_cast<int>(i) == context.look)
                row.text = tr("In use");
            row.description = (look.year.empty() ? "" : trf("From {0}. ", {look.year})) +
                              tr("Tip: swipe across the touchpad to switch on any screen");
        }
        break;
    case Role::emulators:
        build_emulators(context);
        break;
    case Role::locations:
        build_network(context);
        break;
    case Role::metadata:
    {
        const std::vector<const MetadataSource *> sources = ordered_sources(prefs_);
        switch (sub_)
        {
        case Sub::top:
            for (std::size_t i = 0; i < sources.size(); ++i)
                form_.add_action(kSourceRow + static_cast<int>(i), sources[i]->name).description =
                    tr("What it fetches");
            form_.add_action(kShapes, tr("Cover shape by system")).description =
                tr("Each system's covers in their own shape, or square");
            form_.add_action(kCleanUp, tr("Clean up pictures")).description =
                tr("Covers of emulated games no longer in the library");
            break;
        case Sub::cleanup:
            if (cleaning_)
            {
                form_.add_value(kCleanInfo, tr("Deleting pictures"), cleaning_text()).description =
                    tr("You can go on using the dashboard");
                break;
            }
            if (leftovers_.files.empty())
            {
                form_.add_value(kCleanInfo, tr("Nothing to clean up"), "");
                break;
            }
            form_
                .add_value(kCleanInfo, tr("Games no longer in the library"),
                           leftovers_text(leftovers_))
                .description = tr("A drive not plugged in makes its games look gone");
            form_.add_action(kCleanNow, tr("Delete their pictures")).description =
                tr("Their covers, the ones you chose too");
            break;
        case Sub::source:
            if (source_ >= 0 && static_cast<std::size_t>(source_) < sources.size())
            {
                sources[static_cast<std::size_t>(source_)]->rows(form_, prefs_, context);
                form_.add_action(kMoveUp, tr("Move up")).description =
                    tr("Sources higher up win when two have a picture");
                form_.add_action(kMoveDown, tr("Move down")).description =
                    tr("Sources higher up win when two have a picture");
            }
            break;
        case Sub::shapes:
            for (std::size_t i = 0; i < systems_.size(); ++i)
                form_.add_choice(kShapeRow + static_cast<int>(i), shape_label(systems_[i]),
                                 {tr("Original"), tr("Square")},
                                 prefs_.square_system(systems_[i]) ? 1 : 0);
            if (systems_.empty())
                form_.add_value(kShapeRow, tr("No emulated games yet"), "");
            form_
                .add_choice(kNoSquare, tr("No square picture"),
                            {tr("Blur"), tr("Crop"), tr("Stretch")},
                            prefs_.square_fallback == "crop"      ? 1
                            : prefs_.square_fallback == "stretch" ? 2
                                                                  : 0)
                .description = tr("Blades' card and list, when no source has a square one");
            break;
        default:
            break;
        }
        break;
    }
    default:
        break;
    }
}

void SettingsScreen::build_emulators(const app::Context &context)
{
    generation_ = context.library.generation;
    emulated_ = emulated_systems(context.library, prefs_);
    const std::vector<library::EmulatorApp> &apps = context.library.emulator.apps;
    switch (sub_)
    {
    case Sub::system:
        for (const EmulatedSystem &one : emulated_)
        {
            if (one.system != system_)
                continue;
            form_.add_toggle(kShowSystem, tr("Show this system"), prefs_.system_enabled(system_))
                .description = tr("Off, its games show nowhere. Nothing is deleted");
            if (one.players.size() < 2)
            {
                form_.add_value(kStartsIn, tr("Starts in"), one.now.label).description =
                    tr("The only one here that plays these games");
                return;
            }
            std::vector<std::string> names = {tr("Automatic")};
            const std::string chosen = prefs_.system_player(system_);
            int at = 0;
            for (const library::Player &player : one.players)
            {
                if (player.key == chosen)
                    at = static_cast<int>(names.size());
                names.push_back(player.label);
            }
            form_.add_choice(kStartsIn, tr("Starts in"), std::move(names), at).description =
                tr("A game with its own choice (More, Play with) keeps it");
            return;
        }
        // Its last game went while the page was open.
        form_.add_value(kStartsIn, tr("No games for this system"), "");
        break;
    case Sub::found:
        for (std::size_t i = 0; i < apps.size(); ++i)
            form_.add_value(kFoundRow + static_cast<int>(i), apps[i].name,
                            games_text(apps[i].games));
        break;
    default:
        for (std::size_t i = 0; i < emulated_.size(); ++i)
        {
            const EmulatedSystem &one = emulated_[i];
            ui::FormRow &row = form_.add_action(kSystemRow + static_cast<int>(i), one.label);
            row.text = prefs_.system_enabled(one.system) ? short_player(one.now) : tr("Hidden");
            row.description = games_text(one.games) + ". " +
                              tr("Show or hide this system, and choose what its games start in");
        }
        if (emulated_.empty())
            form_.add_value(kSystemRow, tr("No emulated games yet"), "");
        form_.add_toggle(kEveryVersion, tr("Every version of a game"), prefs_.every_version)
            .description = tr("Other regions, hacks and bad copies too. Off, only the best one");
        {
            ui::FormRow &again = form_.add_action(kLookAgain, tr("Look for games again"));
            again.text = scanning_ ? tr("Looking...") : "";
            again.description = emulated_.empty()
                                    ? tr("Put games in your emulators' folders, then look again")
                                    : tr("New games show by themselves. This looks right now");
        }
        if (!apps.empty())
        {
            ui::FormRow &found = form_.add_action(kFound, tr("Emulators found"));
            found.text = std::to_string(apps.size());
            found.description = tr("The emulators installed here, and how many games each has");
        }
        break;
    }
}

void SettingsScreen::apply_emulators(app::Context &context, int id, ui::Event event)
{
    if (sub_ == Sub::top && event == ui::Event::activated)
    {
        if (id == kLookAgain)
        {
            context.rescan_requested = true;
            scanning_ = true;
            build(context);
            form_.focus_row(kLookAgain);
            return;
        }
        if (id == kFound)
            sub_ = Sub::found;
        else if (const std::size_t at = static_cast<std::size_t>(id - kSystemRow);
                 id >= kSystemRow && at < emulated_.size())
        {
            sub_ = Sub::system;
            system_ = emulated_[at].system;
        }
        if (sub_ != Sub::top)
        {
            build(context);
            form_.set_focus(0);
            return;
        }
    }
    switch (id)
    {
    case kEveryVersion:
        prefs_.every_version = form_.toggle_value(kEveryVersion);
        break;
    case kShowSystem:
        prefs_.set_system_enabled(system_, form_.toggle_value(kShowSystem));
        break;
    case kStartsIn:
        for (const EmulatedSystem &one : emulated_)
        {
            const int at = form_.choice_index(kStartsIn);
            if (one.system == system_ && at >= 0 && at <= static_cast<int>(one.players.size()))
                prefs_.set_system_player(
                    system_, at == 0 ? "" : one.players[static_cast<std::size_t>(at - 1)].key);
        }
        break;
    default:
        return;
    }
    dirty_ = true;
    rest_ = 0.0f;
}

// The rows follow the games as they are found again.
void SettingsScreen::follow_scan(const app::Context &context)
{
    const bool scanning = context.scanning || context.rescan_requested;
    if (!open_ || page_ != Role::emulators ||
        (scanning == scanning_ && context.library.generation == generation_))
        return;
    scanning_ = scanning;
    const int focus = form_.focus();
    build(context);
    form_.set_focus(std::min(focus, form_.row_count() - 1));
}

void SettingsScreen::open(app::Context &context, Role page, app::Feedback &feedback)
{
    page_ = page;
    sub_ = Sub::top;
    open_ = true;
    dirty_ = false;
    scanning_ = context.scanning;
    sure_ = false;
    guided_ = first_ = false;
    typing_.close();
    if (edits_prefs(page))
        prefs_ = orion::load_prefs(context.library.state_dir);
    // With none yet, where they could be.
    if (page == Role::locations && context.network != nullptr && !has_places(context))
    {
        sub_ = Sub::start;
        guided_ = true;
    }
    build(context);
    form_.set_focus(0);
    if (page == Role::dashboard)
        form_.focus_row(kLookRow + context.look);
    feedback.play(audio::Cue::modal_open);
}

void SettingsScreen::close_quietly(app::Context &context)
{
    save(context);
    finish_start(context);
    typing_.close();
    open_ = false;
    shown_ = 0.0f;
    previewing_ = false;
    preview_ = 0.0f;
}

void SettingsScreen::save(app::Context &context)
{
    if (!dirty_)
        return;
    dirty_ = false;
    // Only the page's own choices, over what is on disk now: other screens
    // (More's Rename, Move to) write to the same file while this one waits.
    orion::LibraryPrefs prefs = orion::load_prefs(context.library.state_dir);
    if (page_ == Role::emulators)
    {
        // Other versions are other games: they are looked for again.
        if (prefs.every_version != prefs_.every_version)
            context.rescan_requested = true;
        prefs.every_version = prefs_.every_version;
        prefs.systems = prefs_.systems;
        if (orion::save_prefs(context.library.state_dir, prefs))
            context.choices_changed = true;
        return;
    }
    prefs.auto_art = prefs_.auto_art;
    prefs.art_discs = prefs_.art_discs;
    prefs.art_carts = prefs_.art_carts;
    prefs.art_square = prefs_.art_square;
    prefs.mame_names = prefs_.mame_names;
    prefs.square_systems = prefs_.square_systems;
    prefs.source_order = prefs_.source_order;
    prefs.grid_on = prefs_.grid_on;
    prefs.grid_covers = prefs_.grid_covers;
    prefs.grid_square = prefs_.grid_square;
    prefs.square_fallback = prefs_.square_fallback;
    if (orion::save_prefs(context.library.state_dir, prefs))
        context.metadata_changed = true;
}

void SettingsScreen::apply(app::Context &context, int id, ui::Event event, app::Feedback &feedback)
{
    if (page_ == Role::emulators)
    {
        apply_emulators(context, id, event);
        return;
    }
    if (page_ == Role::locations)
    {
        apply_network(context, id, event, feedback);
        return;
    }
    if (page_ == Role::metadata)
    {
        switch (sub_)
        {
        case Sub::top:
            if (event != ui::Event::activated)
                return;
            if (id == kShapes)
            {
                sub_ = Sub::shapes;
                systems_ = library_systems(context.library);
            }
            else if (id == kCleanUp)
            {
                sub_ = Sub::cleanup;
                if (!cleaning_)
                    leftovers_ = find_leftovers(context.library.state_dir, context.library.titles);
            }
            else
            {
                sub_ = Sub::source;
                source_ = id - kSourceRow;
            }
            build(context);
            form_.set_focus(0);
            return;
        case Sub::source:
        {
            const std::vector<const MetadataSource *> sources = ordered_sources(prefs_);
            if (source_ < 0 || static_cast<std::size_t>(source_) >= sources.size())
                return;
            const MetadataSource &source = *sources[static_cast<std::size_t>(source_)];
            if (id == kMoveUp || id == kMoveDown)
            {
                const int by = id == kMoveUp ? -1 : 1;
                if (!move_source(prefs_, source.id, by))
                {
                    feedback.play(audio::Cue::error);
                    return;
                }
                // The page follows its source to its new place.
                source_ += by;
                build(context);
                form_.focus_row(id);
                break;
            }
            source.act(form_, id, prefs_, context);
            break;
        }
        case Sub::cleanup:
            if (id != kCleanNow || event != ui::Event::activated)
                return;
            cleaner_.start(std::move(leftovers_));
            leftovers_ = {};
            cleaning_ = true;
            build(context);
            form_.set_focus(0);
            return;
        case Sub::shapes:
        {
            if (id == kNoSquare)
            {
                static constexpr const char *kFallbacks[] = {"blur", "crop", "stretch"};
                const int at = form_.choice_index(kNoSquare);
                prefs_.square_fallback = kFallbacks[at >= 0 && at < 3 ? at : 0];
                break;
            }
            const std::size_t at = static_cast<std::size_t>(id - kShapeRow);
            if (id < kShapeRow || at >= systems_.size())
                return;
            prefs_.set_square_system(systems_[at], form_.choice_index(id) == 1);
            break;
        }
        default:
            return;
        }
        dirty_ = true;
        rest_ = 0.0f;
        return;
    }
    if (page_ == Role::dashboard)
    {
        if (event != ui::Event::activated)
            return;
        // Another one closes this as it is left; the one in use is kept.
        if (id - kLookRow != context.look)
            context.look_wanted = id - kLookRow;
        else
            open_ = false;
        return;
    }
    Settings &s = context.settings;
    switch (id)
    {
    case kMusic:
        s.music_volume = form_.choice_index(kMusic);
        break;
    case kEffects:
        s.sfx_volume = form_.choice_index(kEffects);
        break;
    case kMenu:
        s.ui_volume = form_.choice_index(kMenu);
        break;
    case kTitleMusic:
        s.title_volume = form_.choice_index(kTitleMusic);
        break;
    case kLanguage:
    {
        const int choice = form_.choice_index(kLanguage);
        if (choice < 0 || static_cast<std::size_t>(choice) >= context.languages.size())
            return;
        s.language = context.languages[static_cast<std::size_t>(choice)].code;
        speak(context.languages, s.language);
        context.language_changed = true;
        // A game's discs are named as it is found.
        context.rescan_requested = true;
        build(context);
        form_.focus_row(kLanguage);
        break;
    }
    case kBootVideo:
    {
        const int choice = form_.choice_index(kBootVideo);
        s.boot_video = choice > 0;
        if (choice > 0)
            s.boot_intro = choice - 1;
        break;
    }
    case kControls:
        if (event == ui::Event::activated)
            context.help_wanted = true;
        return;
    case kButtons:
        s.xbox_glyphs = form_.choice_index(kButtons) == 0;
        break;
    case kEndless:
        s.endless = form_.choice_index(kEndless) == 1;
        break;
    default:
        return;
    }
    context.settings_changed = true;
}

// On the boot video's row, with one chosen.
bool SettingsScreen::can_preview() const
{
    return open_ && page_ == Role::system && form_.focus_id() == kBootVideo &&
           form_.choice_index(kBootVideo) > 0;
}

bool SettingsScreen::update(app::Context &context, const InputFrame &input, const Entry *focused,
                            float dt, app::Feedback &feedback)
{
    shown_ = std::clamp(shown_ + (open_ ? dt : -dt) / fade_for_, 0.0f, 1.0f);
    constexpr float kPreviewFor = 0.3f;
    preview_ = std::clamp(preview_ + (previewing_ ? dt : -dt) / kPreviewFor, 0.0f, 1.0f);
    rest_ += dt;
    if (dirty_ && rest_ >= kSaveAfter)
        save(context);
    if (cleaning_)
        follow_cleaning(context, feedback);
    follow_scan(context);
    follow_network(context);
    follow_drives(context);
    // The help, opened from here, changes the buttons too.
    if (open_ && page_ == Role::system &&
        (form_.choice_index(kButtons) == 0) != context.settings.xbox_glyphs)
    {
        const int focus = form_.focus();
        build(context);
        form_.set_focus(focus);
    }
    typing_.update(dt);
    if (!open_ && wants_start(context))
    {
        open(context, Role::locations, feedback);
        first_ = true;
        turn(context, Sub::start);
        return true;
    }
    if (open_ && typing_.is_open())
    {
        const Typing::Ended ended = typing_.handle(input, feedback);
        if (ended != Typing::Ended::no)
            feedback.play(audio::Cue::modal_close);
        if (ended == Typing::Ended::done)
            typed(context, feedback);
        return true;
    }
    if (!open_)
    {
        if (focused == nullptr || !is_page(focused->role) || !input.is_pressed(Action::confirm))
            return false;
        open(context, focused->role, feedback);
        return true;
    }
    if (context.boot_preview_ended)
        previewing_ = false;
    if (can_preview() && input.is_pressed(Action::north))
    {
        previewing_ = !previewing_;
        feedback.play(previewing_ ? audio::Cue::select : audio::Cue::back);
        if (previewing_)
            context.boot_preview = form_.choice_index(kBootVideo);
        return true;
    }
    if (previewing_ && input.is_pressed(Action::back))
    {
        previewing_ = false;
        feedback.play(audio::Cue::back);
        return true;
    }
    if (input.is_pressed(Action::back) || input.is_pressed(Action::menu))
    {
        // Network's pages go back the way they were come to.
        const Sub up = sub_ == Sub::folders ? Sub::search // the machines, still listed
                       : sub_ == Sub::steps ? Sub::guides
                       : guided_ && (sub_ == Sub::search || sub_ == Sub::local ||
                                     sub_ == Sub::plugged || sub_ == Sub::guides)
                           ? Sub::start
                           : Sub::top;
        if (up != Sub::top && !input.is_pressed(Action::menu))
        {
            const int from = sub_ == Sub::steps     ? kGuideRow + guide_
                             : sub_ == Sub::search  ? kOnNetwork
                             : sub_ == Sub::local   ? kOnConsole
                             : sub_ == Sub::plugged ? kOnDrive
                             : sub_ == Sub::guides  ? kHowTo
                                                    : kServerRow;
            turn(context, up);
            form_.focus_row(from);
            feedback.play(audio::Cue::back);
            return true;
        }
        if (has_pages(page_) && sub_ != Sub::top && !first_ &&
            !(sub_ == Sub::start && !has_places(context)) && !input.is_pressed(Action::menu))
        {
            // Back to the tile's list, on the row this page came from.
            int at = 0;
            while (static_cast<std::size_t>(at) < emulated_.size() &&
                   emulated_[static_cast<std::size_t>(at)].system != system_)
                ++at;
            int drive = 0;
            if (context.network != nullptr)
            {
                for (const orion::Share &one : context.network->drives())
                {
                    if (one.id == drive_)
                        break;
                    ++drive;
                }
            }
            const int from = sub_ == Sub::system    ? kSystemRow + at
                             : sub_ == Sub::drive   ? kDriveRow + drive
                             : sub_ == Sub::ready   ? kDriveRow + drive
                             : sub_ == Sub::start   ? kStart
                             : sub_ == Sub::place   ? kPlaceRow + place_at_
                             : sub_ == Sub::search  ? kStart
                             : sub_ == Sub::found   ? kFound
                             : sub_ == Sub::shapes  ? kShapes
                             : sub_ == Sub::cleanup ? kCleanUp
                                                    : kSourceRow + source_;
            sub_ = Sub::top;
            guided_ = false;
            build(context);
            form_.focus_row(from);
            feedback.play(audio::Cue::back);
            return true;
        }
        save(context);
        finish_start(context);
        open_ = false;
        previewing_ = false;
        feedback.play(audio::Cue::modal_close);
        return true;
    }
    const ui::Event event = form_.handle(input, feedback);
    if (event == ui::Event::changed || event == ui::Event::activated)
        apply(context, form_.changed_id(), event, feedback);
    // Left and Right go on to the other video; another row, or Off, ends it.
    previewing_ = previewing_ && can_preview();
    if (previewing_)
        context.boot_preview = form_.choice_index(kBootVideo);
    return true;
}

std::string SettingsScreen::cleaning_text() const
{
    return std::to_string(cleaner_.done()) + " of " + std::to_string(cleaner_.total());
}

// The count on Clean up pictures' page, then what is left.
void SettingsScreen::follow_cleaning(const app::Context &context, app::Feedback &feedback)
{
    const bool shown = open_ && page_ == Role::metadata && sub_ == Sub::cleanup;
    if (cleaner_.busy())
    {
        if (shown)
            form_.set_value_text(kCleanInfo, cleaning_text());
        return;
    }
    cleaning_ = false;
    if (!shown)
        return;
    leftovers_ = find_leftovers(context.library.state_dir, context.library.titles);
    build(context);
    form_.set_focus(0);
    feedback.play(audio::Cue::saved);
}

// The page opened inside Metadata, Emulators or Game Locations; empty on a tile's own page.
std::string SettingsScreen::sub_name() const
{
    if (!has_pages(page_) || sub_ == Sub::top)
        return "";
    if (sub_ == Sub::drive || sub_ == Sub::place)
        return drive_name_;
    if (sub_ == Sub::search)
        return tr("Choose the computer");
    if (sub_ == Sub::folders)
        return tr("Choose a folder");
    if (sub_ == Sub::start)
        return tr("Where are your games?");
    if (sub_ == Sub::plugged)
        return tr("On a USB drive");
    if (sub_ == Sub::local)
        return tr("On this console");
    if (sub_ == Sub::guides)
        return tr("How to share a folder");
    if (sub_ == Sub::steps)
        return guide_name(guide_);
    if (sub_ == Sub::ready)
        return drive_name_;
    if (sub_ == Sub::system)
        return system_label(system_);
    if (sub_ == Sub::found)
        return tr("Emulators found");
    if (sub_ == Sub::shapes)
        return tr("Cover shape by system");
    if (sub_ == Sub::cleanup)
        return tr("Clean up pictures");
    const std::vector<const MetadataSource *> sources = ordered_sources(prefs_);
    if (source_ >= 0 && static_cast<std::size_t>(source_) < sources.size())
        return sources[static_cast<std::size_t>(source_)]->name;
    return tr(page_name(page_));
}

SettingsPanel SettingsScreen::panel() const
{
    SettingsPanel out;
    out.page = page_;
    out.name = sub_name();
    if (out.name.empty())
        out.name = tr(page_name(page_));
    else
        out.above =
            guided_ && sub_ != Sub::start ? tr("Where are your games?") : tr(page_name(page_));
    for (int i = 0; i < form_.row_count(); ++i)
    {
        const ui::FormRow &row = form_.row_at(i);
        SettingsPanel::Row shown;
        shown.label = row.label;
        shown.dim = row.disabled;
        switch (row.kind)
        {
        case ui::FormRowKind::toggle:
            shown.value = row.on ? tr("On") : tr("Off");
            shown.sideways = true;
            break;
        case ui::FormRowKind::choice:
            shown.value = form_.choice_text(row.id);
            shown.sideways = true;
            break;
        default:
            shown.value = row.text;
            break;
        }
        out.rows.push_back(std::move(shown));
    }
    out.focus = form_.focus();
    out.description = form_.help_text();
    out.shown = shown_;
    out.previews = can_preview();
    out.previewing = previewing_;
    out.preview = preview_;
    return out;
}

void SettingsScreen::draw(gfx::DrawList &list, const app::Context &context) const
{
    if (shown_ <= 0.0f)
        return;
    if (panel_)
        panel_(list, panel());
    typing_.draw(list, context);
}

void draw_preview(gfx::DrawList &list, std::uint32_t texture, const gfx::Rect &at)
{
    for (int i = 4; i >= 1; --i)
    {
        const float by = static_cast<float>(i) * 5.0f;
        list.rounded_rect({at.x - by, at.y - by + 4.0f, at.w + 2.0f * by, at.h + 2.0f * by},
                          by + 4.0f, gfx::Color::rgb(0x000000, 0.12f));
    }
    list.rounded_rect({at.x - 3.0f, at.y - 3.0f, at.w + 6.0f, at.h + 6.0f}, 5.0f,
                      gfx::Color::rgb(0xc3c5c7));
    list.rounded_rect(at, 2.0f, gfx::Color::rgb(0x000000));
    if (texture != 0)
        list.image(texture, at, gfx::kFullUv, gfx::Color::rgb(0xffffff));
}

std::string boot_folder(const std::string &assets, const Settings &settings)
{
    return assets + (settings.boot_intro == 1 ? "/boot-kinect" : "/boot");
}

} // namespace hui::looks
