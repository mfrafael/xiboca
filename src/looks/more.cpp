// Dashboard looks - A title's More menu (Options), its favourite (Square) and its channel.
// Copyright (C) 2026 mfrafael
// SPDX-License-Identifier: GPL-3.0-or-later

#include "looks/more.hpp"

#include "looks/network.hpp"

#include "looks/buttons.hpp"
#include "looks/launch.hpp"
#include "looks/content.hpp"
#include "looks/launchbox.hpp"

#include "core/i18n.hpp"
#include "core/tween.hpp"
#include "core/save_file.hpp"
#include "library/emulators.hpp"
#include "library/favourites.hpp"
#include "library/library.hpp"
#include "orion/drives.hpp"
#include "orion/shares.hpp"
#include "orion/playtime.hpp"
#include "orion/prefs.hpp"
#include "orion/steamgriddb.hpp"
#include "platform/ps5/system.hpp"
#include "ui/fonts.hpp"

#include <sys/stat.h>
#include <unistd.h>

#include <cmath>
#include <cstdint>
#include <ctime>

#include <algorithm>
#include <cstddef>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace hui::looks
{
namespace
{

using i18n::tr;
using i18n::trf;

constexpr Kind kChannels[] = {Kind::games, Kind::retro, Kind::apps};
constexpr float kNoteFor = 1.6f;

const char *word_of(Kind kind)
{
    switch (kind)
    {
    case Kind::games:
        return "games";
    case Kind::retro:
        return "retro";
    case Kind::apps:
        return "apps";
    default:
        return "";
    }
}

// The channel's name as the looks' channels are called (looks/content.cpp).
const char *name_of(Kind kind)
{
    switch (kind)
    {
    case Kind::games:
        return i18n::marked("Game Library");
    case Kind::retro:
        return i18n::marked("Emulators");
    case Kind::favourites:
        return i18n::marked("Favorites");
    case Kind::hidden:
        return i18n::marked("Hidden");
    default:
        return i18n::marked("Apps");
    }
}

std::string channels_file(const library::Library &library)
{
    return library.state_dir + "/channels.txt";
}

// The lines of a file, without line ends; none when it is not there.
std::vector<std::string> lines_of(const std::string &path)
{
    std::vector<std::string> lines;
    std::string text;
    if (!save::read_file(path, &text, 1u << 20))
        return lines;
    std::size_t at = 0;
    while (at < text.size())
    {
        std::size_t end = text.find('\n', at);
        if (end == std::string::npos)
            end = text.size();
        std::string line = text.substr(at, end - at);
        at = end + 1;
        if (!line.empty() && line.back() == '\r')
            line.pop_back();
        if (!line.empty())
            lines.push_back(std::move(line));
    }
    return lines;
}

// The player's own pictures (main.cpp's apply_art reads them before
// LaunchBox's covers).
std::string custom_art(const library::Library &library)
{
    return library.state_dir + "/custom-art";
}

// The title's own file among them (by its ID), or empty.
std::string custom_picture(const library::Library &library, const std::string &id)
{
    for (const char *extension : {".png", ".jpg", ".jpeg"})
    {
        const std::string path = custom_art(library) + "/" + id + extension;
        struct stat info{};
        if (::stat(path.c_str(), &info) == 0)
            return path;
    }
    return "";
}

// Whether the player chose its secondary cover.
bool custom_square(const library::Library &library, const std::string &id)
{
    struct stat info{};
    return ::stat((custom_art(library) + "/square/" + id + ".png").c_str(), &info) == 0;
}

// The picture an installed game came with, while another shows instead
// (Title::own_icon; "-" when it came with none); empty otherwise.
std::string installed_picture(const library::Title &title)
{
    return title.own_icon == "-" ? std::string() : title.own_icon;
}

// What LaunchBox is asked about the title, when it is one the covers are for.
bool want_of(const library::Library &library, const std::string &id, launchbox::Want *out)
{
    for (launchbox::Want &want : launchbox::wants(library))
    {
        if (want.id == id)
        {
            *out = std::move(want);
            return true;
        }
    }
    return false;
}

// prefs.json changed one way and written again; empty when written, else why.
template <typename Change> std::string change_prefs(const library::Library &library, Change change)
{
    if (library.state_dir.empty())
        return tr("there is nowhere to keep it");
    orion::LibraryPrefs prefs = orion::load_prefs(library.state_dir);
    if (!change(prefs))
        return tr("too many are hidden");
    if (!orion::save_prefs(library.state_dir, prefs))
        return tr("could not write it down");
    return "";
}

// The play records, as ORION's library reads them: what the launch helper
// wrote beside the app and in the state folder, then the system's own time.
orion::PlayLog load_plays(const library::Library &library)
{
    std::string text;
    std::string more;
    if (!library.self_path.empty())
        save::read_file(library.self_path + "/play-log.txt", &text, 4u << 20);
    if (!library.state_dir.empty() &&
        save::read_file(library.state_dir + "/play-log.txt", &more, 4u << 20))
        text += "\n" + more;
    orion::PlayLog log = orion::read_play_log(text);
    std::string system;
    if (!library.state_dir.empty() &&
        save::read_file(library.state_dir + "/system-playtime.txt", &system, 1u << 20))
        orion::merge_system_play_time(system, &log);
    return log;
}

} // namespace

bool own_picture_offered(const library::Library &library, const library::Title &title)
{
    const bool square = custom_square(library, title.id);
    return !title.is_rom() && (square || !custom_picture(library, title.id).empty() ||
                               !installed_picture(title).empty());
}

Kind own_channel(const library::Title &title)
{
    if (title.is_rom())
        return Kind::retro;
    if (title.category == library::Category::game && !title.homebrew &&
        title.source != library::Source::payload)
        return Kind::games;
    return Kind::apps;
}

Kind channel_of(const library::Library &library, const library::Title &title)
{
    for (const auto &[id, word] : library.channels)
    {
        if (id != title.id)
            continue;
        for (const Kind kind : kChannels)
        {
            if (word == word_of(kind))
                return kind;
        }
    }
    return own_channel(title);
}

void load_choices(library::Library &library)
{
    library.channels.clear();
    library.favourites.clear();
    library.hidden.clear();
    library.hidden_systems.clear();
    if (library.state_dir.empty())
        return;
    for (const std::string &line : lines_of(channels_file(library)))
    {
        const std::size_t tab = line.find('\t');
        if (tab == std::string::npos || tab == 0)
            continue;
        const std::string word = line.substr(tab + 1);
        if (word == "games" || word == "retro" || word == "apps")
            library.channels.emplace_back(line.substr(0, tab), word);
    }
    library.favourites = library::load_favourites(library.state_dir);
    orion::LibraryPrefs prefs = orion::load_prefs(library.state_dir);
    library.hidden = std::move(prefs.hidden_titles);
    for (const orion::SystemPref &pref : prefs.systems)
    {
        if (!pref.enabled)
            library.hidden_systems.push_back(pref.system);
    }
}

bool is_favourite(const library::Library &library, const std::string &id)
{
    return std::find(library.favourites.begin(), library.favourites.end(), id) !=
           library.favourites.end();
}

bool is_hidden(const library::Library &library, const std::string &id)
{
    return std::find(library.hidden.begin(), library.hidden.end(), id) != library.hidden.end();
}

std::string set_hidden(const library::Library &library, const std::string &id, bool on)
{
    return change_prefs(library,
                        [&](orion::LibraryPrefs &prefs) { return prefs.set_title_hidden(id, on); });
}

bool system_off(const library::Library &library, const library::Title &title)
{
    const std::vector<std::string> &off = library.hidden_systems;
    return !off.empty() && title.is_rom() &&
           std::find(off.begin(), off.end(), library::shelf_system(title.system)) != off.end();
}

library::Player player_of(const library::Library &library, const library::Title &title)
{
    return player_of(library,
                     library.state_dir.empty() ? orion::LibraryPrefs{}
                                               : orion::load_prefs(library.state_dir),
                     title);
}

library::Player player_of(const library::Library &library, const orion::LibraryPrefs &prefs,
                          const library::Title &title)
{
    // The game's own choice, then its system's.
    const std::string own = prefs.game_player(title.id);
    const std::string system = prefs.system_player(library::shelf_system(title.system));
    if (!own.empty() || !system.empty())
    {
        const std::vector<library::Player> players = library::players_for(library.emulator, title);
        for (const std::string &key : {own, system})
        {
            for (const library::Player &player : players)
            {
                if (!key.empty() && player.key == key)
                    return player;
            }
        }
    }
    library::Player player;
    player.app = library.emulator.app_of(title);
    player.rom = title.rom;
    if (player.app == nullptr)
        return player;
    player.key = player.app->key;
    if (player.app->key == "retroarch")
    {
        // The system's first core, as its own ES-DE does.
        const std::string shelf = library::shelf_system(title.system);
        for (const library::System &system : library.emulator.systems)
        {
            if (system.name == shelf && !system.cores.empty())
                player.core = system.cores.front();
        }
        player.key = "retroarch:" + player.core;
    }
    return player;
}

std::string set_favourite(const library::Library &library, const std::string &id, bool on)
{
    if (library.state_dir.empty())
        return tr("there is nowhere to keep it");
    std::vector<std::string> ids;
    for (const std::string &kept : library.favourites)
    {
        if (kept != id)
            ids.push_back(kept);
    }
    if (on)
        ids.push_back(id);
    if (!library::save_favourites(library.state_dir, ids))
        return tr("could not write it down");
    return "";
}

std::string move_to(const library::Library &library, const std::string &id, Kind kind)
{
    if (library.state_dir.empty())
        return tr("there is nowhere to keep it");
    std::string text;
    for (const auto &[moved, word] : library.channels)
    {
        if (moved != id)
            text += moved + "\t" + word + "\n";
    }
    const auto title = std::find_if(library.titles.begin(), library.titles.end(),
                                    [&](const library::Title &t) { return t.id == id; });
    if (title != library.titles.end() && own_channel(*title) != kind)
        text += id + "\t" + word_of(kind) + "\n";
    if (!save::write_atomic(channels_file(library), text).empty())
        return tr("could not write it down");
    return "";
}

const Entry *focused_entry(const std::vector<Section> &all, const std::vector<int> &index,
                           int active)
{
    if (active < 0 || static_cast<std::size_t>(active) >= all.size() ||
        static_cast<std::size_t>(active) >= index.size())
        return nullptr;
    const std::vector<Entry> &entries = all[static_cast<std::size_t>(active)].entries;
    const int at = index[static_cast<std::size_t>(active)];
    if (at < 0 || static_cast<std::size_t>(at) >= entries.size())
        return nullptr;
    return &entries[static_cast<std::size_t>(at)];
}

InputFrame look_input(bool taken, const InputFrame &raw, Direction next)
{
    if (taken)
        return InputFrame{};
    InputFrame input = raw;
    if (next == Direction::none || input.nav != Direction::none)
        return input;
    const Direction back = next == Direction::down    ? Direction::up
                           : next == Direction::up    ? Direction::down
                           : next == Direction::right ? Direction::left
                                                      : Direction::right;
    if (input.is_pressed(Action::jump_next))
        input.nav = next;
    else if (input.is_pressed(Action::jump_prev))
        input.nav = back;
    return input;
}

MoreMenu::MoreMenu()
    : covers_([](const std::string &url, const std::vector<std::string> &headers, std::size_t limit,
                 std::string *body, std::string *error)
              { return sys::http_get(url, headers, limit, body, error); })
{
}

void MoreMenu::say(std::string note)
{
    note_ = std::move(note);
    note_for_ = kNoteFor;
}

void MoreMenu::favourite(app::Context &context, int title_at, app::Feedback &feedback)
{
    const library::Title &title = context.library.titles[static_cast<std::size_t>(title_at)];
    const bool on = !is_favourite(context.library, title.id);
    const std::string why = set_favourite(context.library, title.id, on);
    if (!why.empty())
    {
        say(trf("Could not change {0}: {1}", {title.name, why}));
        feedback.play(audio::Cue::error);
        return;
    }
    context.choices_changed = true;
    say(on ? trf("{0} is in Favorites", {title.name}) : trf("{0} left Favorites", {title.name}));
    feedback.play(on ? audio::Cue::favorite_on : audio::Cue::favorite_off);
}

void MoreMenu::open_list(const app::Context &context)
{
    const library::Title &title = context.library.titles[static_cast<std::size_t>(title_at_)];
    items_.clear();
    items_.push_back({Do::launch});
    items_.push_back({Do::details});
    // What the launch scene shows, without the launch: games only, as in ORION.
    if (title.is_rom() || title.category == library::Category::game)
        items_.push_back({Do::open_case});
    items_.push_back({Do::favourite});
    if (library::players_for(context.library.emulator, title).size() >= 2)
        items_.push_back({Do::play_with});
    items_.push_back({Do::hide});
    items_.push_back({Do::rename});
    if (launchbox::Want want;
        !context.library.state_dir.empty() && want_of(context.library, title.id, &want))
    {
        items_.push_back({Do::picture});
        if (square_choice_)
            items_.push_back({Do::square_picture});
        // Read as the menu opens, not while drawing.
        const orion::LibraryPrefs prefs = orion::load_prefs(context.library.state_dir);
        picture_sources_ = picture_sources(
            prefs,
            prefs.grid_on &&
                !orion::read_service_key(context.library.state_dir, orion::kSteamGridDb).empty());
    }
    if (own_picture_offered(context.library, title))
        items_.push_back({Do::own_picture});
    const Kind now = channel_of(context.library, title);
    for (const Kind kind : kChannels)
    {
        if (kind != now)
            items_.push_back({Do::move, kind});
    }
    if (tabbed_)
        std::stable_sort(items_.begin(), items_.end(), [](const Item &l, const Item &r)
                         { return tab_of(l.what) < tab_of(r.what); });
    choice_ = 0;
    tab_for_ = 1.0f;
    if (page_)
    {
        details_.preview(facts_of(context));
        if (mode_ == Mode::closed)
            behind_ = front_ = 0.0f;
    }
    mode_ = Mode::list;
}

void MoreMenu::open_players(const app::Context &context)
{
    const library::Title &title = context.library.titles[static_cast<std::size_t>(title_at_)];
    const std::vector<library::Player> players =
        library::players_for(context.library.emulator, title);
    const std::string current = player_of(context.library, title).key;
    items_.clear();
    choice_ = 0;
    for (std::size_t i = 0; i < players.size(); ++i)
    {
        if (players[i].key == current)
            choice_ = static_cast<int>(i);
        items_.push_back({Do::player, Kind::games, static_cast<int>(i)});
    }
    mode_ = Mode::players;
}

orion::TitleFacts MoreMenu::facts_of(const app::Context &context) const
{
    const library::Title &title = context.library.titles[static_cast<std::size_t>(title_at_)];
    orion::TitleFacts facts;
    facts.name = title.name;
    if (title.is_rom())
    {
        const std::size_t slash = title.path.rfind('/');
        facts.file = slash == std::string::npos ? title.path : title.path.substr(slash + 1);
        facts.kind = system_label(title.system);
        const library::Player player = player_of(context.library, title);
        facts.plays_with = player.app == nullptr  ? tr("not installed")
                           : player.label.empty() ? player.app->name
                                                  : player.label;
    }
    else
    {
        facts.id = title.id;
        facts.version = title.version;
        facts.kind = title.homebrew                              ? tr("Homebrew")
                     : title.category == library::Category::game ? tr("Game")
                                                                 : tr("App");
        facts.plays_with = library::platform_name(title.platform);
        facts.kept_as = title.source == library::Source::image       ? tr("Image")
                        : title.source == library::Source::installed ? tr("Installed")
                        : title.source == library::Source::payload   ? tr("ELF program")
                                                                     : tr("Folder");
        facts.folder = title.source == library::Source::folder;
    }
    facts.released = launchbox::release_text(title.released);
    facts.path = title.path;
    facts.drive = orion::drive_name(orion::drive_of(title.path));
    if (struct stat info = {}; !title.remote.empty() && ::stat(title.path.c_str(), &info) != 0)
    {
        // Not copied here: where it is kept is its network drive.
        facts.bytes = title.bytes;
        facts.drive = tr("Network");
        if (orion::Share share; orion::share_of_url(orion::load_shares(context.library.state_dir),
                                                    title.remote, &share, &share.folder))
            facts.path = orion::share_address(share);
    }
    const orion::PlayLog plays = load_plays(context.library);
    const std::int64_t now = static_cast<std::int64_t>(std::time(nullptr));
    if (const auto found = plays.find(title.id); found != plays.end() && found->second.sessions > 0)
    {
        facts.play_time = orion::play_time_text(found->second.seconds);
        facts.last_played = orion::ago_text(found->second.last, now);
    }
    if (title.added > 0)
        facts.added = orion::ago_text(title.added, now);
    facts.favourite = is_favourite(context.library, title.id);
    facts.texture = title.sharp_texture != 0 ? title.sharp_texture : title.texture;
    const int w = title.sharp_texture != 0 ? title.sharp_width : title.icon_width;
    const int h = title.sharp_texture != 0 ? title.sharp_height : title.icon_height;
    facts.aspect = w > 0 && h > 0 ? static_cast<float>(w) / static_cast<float>(h) : 1.0f;
    return facts;
}

void MoreMenu::open_details(const app::Context &context, app::Feedback &feedback)
{
    details_.open(facts_of(context), feedback);
    mode_ = Mode::details;
}

// The details come out once More is in, and are gone before it goes.
void MoreMenu::move_page(float dt)
{
    constexpr float kOut = 0.3f;
    constexpr float kIn = 0.12f;
    constexpr float kTurn = 0.28f;
    const bool paired = mode_ == Mode::list || mode_ == Mode::details || mode_ == Mode::players ||
                        mode_ == Mode::discs || mode_ == Mode::copying;
    if (!paired)
        behind_ = std::max(0.0f, behind_ - dt / kIn);
    else if (shown_ >= 1.0f)
        behind_ = std::min(1.0f, behind_ + dt / kOut);
    if (paired)
    {
        const float step = mode_ == Mode::details ? dt / kTurn : -dt / kTurn;
        front_ = std::clamp(front_ + step, 0.0f, 1.0f);
    }
}

// Play, Edit, Organize; everything a list of its own has is on the first.
float MoreMenu::tab_at() const
{
    if (choice_ < 0 || static_cast<std::size_t>(choice_) >= items_.size())
        return 0.0f;
    const float to = static_cast<float>(tab_of(items_[static_cast<std::size_t>(choice_)].what));
    const float t = tab_for_ * tab_for_ * (3.0f - 2.0f * tab_for_);
    return tween::lerp(tab_start_, to, t);
}

int MoreMenu::tab_of(Do what)
{
    switch (what)
    {
    case Do::rename:
    case Do::picture:
    case Do::square_picture:
    case Do::own_picture:
        return 1;
    case Do::hide:
    case Do::move:
        return 2;
    default:
        return 0;
    }
}

// The row a step from the one chosen; itself where there is none.
int MoreMenu::row_after(Direction way) const
{
    const int count = static_cast<int>(items_.size());
    int next = choice_;
    if (way == Direction::down || way == Direction::up)
    {
        next += way == Direction::down ? 1 : -1;
        if (high_ > 0 && next / high_ != choice_ / high_)
            return choice_; // the column ends
        if (tabbed_ && next >= 0 && next < count &&
            tab_of(items_[static_cast<std::size_t>(next)].what) !=
                tab_of(items_[static_cast<std::size_t>(choice_)].what))
            return choice_; // and so does a tab
    }
    else if (tabbed_ && way != Direction::none && count > 0)
    {
        // The first row of the tab beside this one.
        const int to = tab_of(items_[static_cast<std::size_t>(choice_)].what) +
                       (way == Direction::right ? 1 : -1);
        for (int i = 0; i < count; ++i)
        {
            if (tab_of(items_[static_cast<std::size_t>(i)].what) == to)
                return i;
        }
    }
    else if (high_ > 0 && way == Direction::left)
        next -= high_;
    else if (high_ > 0 && way == Direction::right && choice_ / high_ < (count - 1) / high_)
        next = std::min(choice_ + high_, count - 1); // a shorter last column
    return next >= 0 && next < count ? next : choice_;
}

// The name typed: the player's name for it from now on, or with nothing
// typed (or its own name), its own back. The app renames it between frames
// (Context::new_names), as ORION's library does.
void MoreMenu::rename(app::Context &context, app::Feedback &feedback)
{
    const library::Title &title = context.library.titles[static_cast<std::size_t>(title_at_)];
    std::string name = typing_.text();
    while (!name.empty() && name.back() == ' ')
        name.pop_back();
    while (!name.empty() && name.front() == ' ')
        name.erase(0, 1);
    const std::string own = title.own_name.empty() ? title.name : title.own_name;
    if (name == own)
        name.clear();
    const std::string why = change_prefs(context.library,
                                         [&](orion::LibraryPrefs &prefs)
                                         {
                                             prefs.set_title_name(title.id, name);
                                             return true;
                                         });
    if (!why.empty())
    {
        say(trf("Could not rename {0}: {1}", {title.name, why}));
        feedback.play(audio::Cue::error);
        return;
    }
    context.new_names.emplace_back(title.id, name);
    say(name.empty() ? trf("{0} has its own name again", {own}) : trf("Renamed to {0}", {name}));
    feedback.play(audio::Cue::saved);
}

// The picture chosen becomes the player's own for the title (custom-art,
// which wins over LaunchBox's cover); the app shows it between frames.
void MoreMenu::take_picture(app::Context &context, app::Feedback &feedback)
{
    const library::Title &title = context.library.titles[static_cast<std::size_t>(title_at_)];
    // A square cover is kept apart: it is Blades' card and list, not the
    // large picture (looks::attach_square_pictures reads it first).
    const std::string folder = custom_art(context.library) + (picking_square_ ? "/square" : "");
    std::string bytes;
    std::string why;
    if (!save::read_file(covers_.file(), &bytes, 32u << 20))
        why = tr("could not read it");
    else
    {
        save::ensure_directory(folder);
        for (const char *old : {".png", ".jpg", ".jpeg"})
            ::unlink((folder + "/" + title.id + old).c_str());
        why = save::write_atomic(folder + "/" + title.id + ".png", bytes);
    }
    if (!why.empty())
    {
        say(trf("Could not save the picture: {0}", {why}));
        feedback.play(audio::Cue::error);
        return;
    }
    covers_.close();
    mode_ = Mode::closed;
    context.custom_art_changed = true;
    // The same file name as a picture chosen before: loaded again all the same.
    if (!picking_square_)
        context.new_icons.emplace_back(title.id, folder + "/" + title.id + ".png");
    else // the same path as a square chosen before: loaded again all the same
        context.new_squares.push_back(title.id);
    say(trf("New picture for {0}", {title.name}));
    feedback.play(audio::Cue::saved);
}

// The cover the player chose goes: the sources' own shows again, main or
// secondary, whichever was being chosen. The app puts it back between frames.
void MoreMenu::automatic_picture(app::Context &context, app::Feedback &feedback)
{
    const library::Title &title = context.library.titles[static_cast<std::size_t>(title_at_)];
    const std::string folder = custom_art(context.library) + (picking_square_ ? "/square/" : "/");
    for (const char *old : {".png", ".jpg", ".jpeg"})
        ::unlink((folder + title.id + old).c_str());
    covers_.close();
    mode_ = Mode::closed;
    context.custom_art_changed = true;
    say(trf("{0} has its automatic cover again", {title.name}));
    feedback.play(audio::Cue::saved);
}

// Use its own picture: the one the installed game came with (its package's
// icon), kept as the player's own so it wins over LaunchBox's cover; Blades'
// square cover goes too. A game whose own icon shows loses the chosen ones.
void MoreMenu::own_picture(app::Context &context, app::Feedback &feedback)
{
    const library::Title &title = context.library.titles[static_cast<std::size_t>(title_at_)];
    const std::string folder = custom_art(context.library);
    std::string bytes;
    const std::string installed = installed_picture(title);
    const bool keep = !installed.empty() && save::read_file(installed, &bytes, 32u << 20);
    for (const char *old : {".png", ".jpg", ".jpeg"})
    {
        ::unlink((folder + "/" + title.id + old).c_str());
        ::unlink((folder + "/square/" + title.id + old).c_str()); // Blades' square cover
    }
    if (keep)
    {
        save::ensure_directory(folder);
        if (const std::string why = save::write_atomic(folder + "/" + title.id + ".png", bytes);
            !why.empty())
        {
            say(trf("Could not save the picture: {0}", {why}));
            feedback.play(audio::Cue::error);
            return;
        }
        context.new_icons.emplace_back(title.id, folder + "/" + title.id + ".png");
    }
    context.custom_art_changed = true;
    say(trf("{0} has its own picture again", {title.name}));
    feedback.play(audio::Cue::select);
}

// The game is on a network drive: it comes here first.
void MoreMenu::open_copy(app::Context &context, const Entry &entry, int disc)
{
    const library::Title &title = context.library.titles[static_cast<std::size_t>(entry.title_at)];
    title_at_ = entry.title_at;
    title_id_ = title.id;
    entry_ = entry;
    disc_ = disc;
    const bool one = disc >= 0 && static_cast<std::size_t>(disc) < title.discs.size();
    const library::GameDisc *of = one ? &title.discs[static_cast<std::size_t>(disc)] : nullptr;
    const std::string &remote = one ? of->remote : title.remote;
    context.network->ready(remote, one ? of->path : title.path,
                           Launcher::can_stream(context.library, title, remote));
    copy_for_ = 0.0f;
    items_ = {{Do::stop}};
    choice_ = 0;
    if (page_)
    {
        details_.preview(facts_of(context)); // its cover and name
        behind_ = front_ = 0.0f;
    }
    mode_ = Mode::copying; // shown once it takes a moment (kQuietCopy)
}

void MoreMenu::follow_copy(app::Context &context, app::Feedback &feedback, Launcher &launcher)
{
    switch (context.network->copy_state())
    {
    case Network::CopyState::copying:
        return;
    case Network::CopyState::direct:
    case Network::CopyState::done:
        mode_ = Mode::closed;
        launcher.press(context, entry_, feedback, disc_,
                       context.network->copy_state() == Network::CopyState::direct);
        return;
    case Network::CopyState::failed:
        say(trf("Could not open {0}: {1}", {entry_.title, context.network->copy_error()}));
        feedback.play(audio::Cue::error);
        break;
    case Network::CopyState::none:
        break;
    }
    mode_ = Mode::closed;
}

void MoreMenu::act(app::Context &context, const Item &item, app::Feedback &feedback,
                   Launcher &launcher)
{
    const library::Title &title = context.library.titles[static_cast<std::size_t>(title_at_)];
    switch (item.what)
    {
    case Do::launch:
        mode_ = Mode::closed;
        launcher.press(context, entry_, feedback);
        return;
    case Do::disc:
        mode_ = Mode::closed;
        launcher.press(context, entry_, feedback, item.player);
        return;
    case Do::stop:
        mode_ = Mode::closed;
        context.network->cancel_copy();
        feedback.play(audio::Cue::modal_close);
        return;
    case Do::details:
        open_details(context, feedback);
        return;
    case Do::open_case:
        mode_ = launcher.look(context, entry_, feedback) ? Mode::looking : Mode::closed;
        return;
    case Do::favourite:
        mode_ = Mode::closed;
        favourite(context, title_at_, feedback);
        return;
    case Do::play_with:
        open_players(context);
        feedback.play(audio::Cue::select);
        return;
    case Do::hide:
    {
        mode_ = Mode::closed;
        const bool hide = !is_hidden(context.library, title.id);
        const std::string why = set_hidden(context.library, title.id, hide);
        if (!why.empty())
        {
            say(trf("Could not change {0}: {1}", {title.name, why}));
            feedback.play(audio::Cue::error);
            return;
        }
        context.choices_changed = true;
        say(hide ? trf("{0} is hidden: it is in Hidden, at the end", {title.name})
                 : trf("{0} is back in its channel", {title.name}));
        feedback.play(audio::Cue::select);
        return;
    }
    case Do::rename:
        typing_.open(tr("Rename"),
                     trf("Empty gives it its own name back: {0}",
                         {title.own_name.empty() ? title.name : title.own_name}),
                     title.name, orion::kMaxTitleName);
        mode_ = Mode::typing;
        feedback.play(audio::Cue::modal_open);
        return;
    case Do::picture:
    case Do::square_picture:
    {
        launchbox::Want want;
        if (!want_of(context.library, title.id, &want))
            return;
        // SteamGridDB's covers too when it is on (Settings, Metadata), the
        // shape the title is shown in; read here, once, as the picker opens.
        const std::string &state_dir = context.library.state_dir;
        const orion::LibraryPrefs prefs = orion::load_prefs(state_dir);
        const std::string system = shape_system(title);
        const bool square = !system.empty() && prefs.square_system(system);
        std::string key;
        if (prefs.grid_on && !state_dir.empty())
            key = orion::read_service_key(state_dir, orion::kSteamGridDb);
        picking_square_ = item.what == Do::square_picture;
        covers_.open(state_dir, prefs, std::move(key), std::move(want), square, picking_square_,
                     picking_square_ ? title.square_icon : title.icon,
                     picking_square_ ? custom_square(context.library, title.id)
                                     : !custom_picture(context.library, title.id).empty(),
                     title.name,
                     picking_square_  ? tr("Choose secondary cover")
                     : square_choice_ ? tr("Choose main cover")
                                      : tr("Choose picture"));
        mode_ = Mode::pictures;
        feedback.play(audio::Cue::modal_open);
        return;
    }
    case Do::own_picture:
        mode_ = Mode::closed;
        own_picture(context, feedback);
        return;
    case Do::move:
    {
        mode_ = Mode::closed;
        const std::string why = move_to(context.library, title.id, item.kind);
        if (why.empty())
            context.choices_changed = true;
        say(why.empty() ? trf("{0} is in {1} now", {title.name, tr(name_of(item.kind))})
                        : trf("Could not move {0}: {1}", {title.name, why}));
        feedback.play(why.empty() ? audio::Cue::select : audio::Cue::error);
        return;
    }
    case Do::player:
    {
        mode_ = Mode::closed;
        const std::vector<library::Player> players =
            library::players_for(context.library.emulator, title);
        if (item.player < 0 || static_cast<std::size_t>(item.player) >= players.size())
            return;
        const library::Player &player = players[static_cast<std::size_t>(item.player)];
        const std::string why = change_prefs(context.library,
                                             [&](orion::LibraryPrefs &prefs)
                                             {
                                                 prefs.set_game_player(title.id, player.key);
                                                 return true;
                                             });
        say(why.empty() ? trf("{0} plays with {1}", {title.name, player.label})
                        : trf("Could not change {0}: {1}", {title.name, why}));
        feedback.play(why.empty() ? audio::Cue::select : audio::Cue::error);
        return;
    }
    }
}

// A game read on its drive, or a small one, starts without a panel flashing
// by: it opens only for what takes longer than this, in seconds.
constexpr float kQuietCopy = 0.4f;

bool MoreMenu::update(app::Context &context, const InputFrame &input, const Entry *focused,
                      float dt, app::Feedback &feedback, Launcher &launcher)
{
    const bool quiet = mode_ == Mode::copying && copy_for_ < kQuietCopy;
    const bool listing = mode_ == Mode::list || mode_ == Mode::players || mode_ == Mode::discs ||
                         (mode_ == Mode::copying && !quiet);
    const bool panels = listing || (page_ && mode_ == Mode::details);
    const float step = dt / fade_for_;
    if (listing)
        listed_ = mode_;
    shown_ = std::clamp(shown_ + (panels ? step : -step), 0.0f, 1.0f);
    if (page_)
        move_page(dt);
    tab_for_ = std::min(1.0f, tab_for_ + dt / 0.2f);
    note_for_ = std::max(0.0f, note_for_ - dt);
    details_.update();
    details_shown_ = std::clamp(details_shown_ + (details_.is_open() ? step : -step), 0.0f, 1.0f);
    typing_.update(dt);
    const std::vector<library::Title> &titles = context.library.titles;
    // Games that come and go meanwhile may have moved it; one being copied
    // is followed to its new place, as a look through the drives can end then.
    if (mode_ == Mode::copying)
    {
        for (std::size_t i = 0; i < titles.size(); ++i)
        {
            if (titles[i].id == title_id_)
                title_at_ = entry_.title_at = static_cast<int>(i);
        }
    }
    const bool valid = title_at_ >= 0 && static_cast<std::size_t>(title_at_) < titles.size() &&
                       titles[static_cast<std::size_t>(title_at_)].id == title_id_;
    if (mode_ != Mode::closed && !valid)
    {
        covers_.close();
        if (mode_ == Mode::copying)
            context.network->cancel_copy();
        mode_ = Mode::closed;
    }
    if (mode_ != Mode::pictures && std::exchange(showing_, false))
        context.backdrop_path.clear();

    switch (mode_)
    {
    case Mode::closed:
    {
        const bool title = focused != nullptr && focused->title_at >= 0 &&
                           static_cast<std::size_t>(focused->title_at) < titles.size();
        if (Entry asked; launcher.take_question(&asked) && asked.title_at >= 0 &&
                         static_cast<std::size_t>(asked.title_at) < titles.size())
        {
            title_at_ = asked.title_at;
            title_id_ = titles[static_cast<std::size_t>(title_at_)].id;
            entry_ = asked;
            items_.clear();
            const std::size_t discs = titles[static_cast<std::size_t>(title_at_)].discs.size();
            for (std::size_t i = 0; i < discs; ++i)
                items_.push_back({Do::disc, Kind::games, static_cast<int>(i)});
            choice_ = 0;
            if (page_)
            {
                details_.preview(facts_of(context)); // its cover and name
                behind_ = front_ = 0.0f;
            }
            mode_ = Mode::discs;
            feedback.play(audio::Cue::modal_open);
            return true;
        }
        int disc = -1;
        if (Entry asked; launcher.take_copy(&asked, &disc) && asked.title_at >= 0 &&
                         static_cast<std::size_t>(asked.title_at) < titles.size())
        {
            open_copy(context, asked, disc);
            return true;
        }
        const bool square = input.is_pressed(Action::west);
        if (!square && !input.is_pressed(Action::menu))
            return false;
        if (!title)
        {
            // A tile that is not a title (Settings) has neither.
            feedback.play(audio::Cue::error);
            return true;
        }
        if (square)
        {
            favourite(context, focused->title_at, feedback);
            return true;
        }
        title_at_ = focused->title_at;
        title_id_ = titles[static_cast<std::size_t>(title_at_)].id;
        entry_ = *focused;
        open_list(context);
        feedback.play(audio::Cue::modal_open);
        return true;
    }
    case Mode::looking:
        // The case stays open until a button shuts it; it shuts backwards.
        if (!launcher.playing())
        {
            mode_ = Mode::closed;
            return true;
        }
        if (input.is_pressed(Action::back) || input.is_pressed(Action::confirm) ||
            input.is_pressed(Action::menu))
        {
            launcher.close_look();
            feedback.play(audio::Cue::toggle);
        }
        return true;
    case Mode::details:
        if (page_ && input.is_pressed(Action::back))
        {
            details_.close(feedback);
            mode_ = Mode::list;
            return true;
        }
        switch (details_.handle(input, feedback))
        {
        case orion::TitleDetails::Choice::play:
            details_.close(feedback);
            mode_ = Mode::closed;
            launcher.press(context, entry_, feedback);
            break;
        case orion::TitleDetails::Choice::favourite:
        {
            // The favourites are read again between frames: the star is
            // the other one once the file was written.
            const bool was =
                is_favourite(context.library, titles[static_cast<std::size_t>(title_at_)].id);
            context.choices_changed = false;
            favourite(context, title_at_, feedback);
            details_.set_favourite(context.choices_changed ? !was : was);
            break;
        }
        case orion::TitleDetails::Choice::closed:
            mode_ = Mode::closed;
            break;
        case orion::TitleDetails::Choice::none:
            if (!details_.is_open())
                mode_ = Mode::closed;
            break;
        }
        return true;
    case Mode::typing:
    {
        const Typing::Ended ended = typing_.handle(input, feedback);
        if (ended == Typing::Ended::no)
            return true;
        mode_ = Mode::closed;
        feedback.play(audio::Cue::modal_close);
        if (ended == Typing::Ended::done)
            rename(context, feedback);
        return true;
    }
    case Mode::pictures:
    {
        switch (covers_.update(context, input, dt, feedback))
        {
        case CoverGrid::Done::no:
            break;
        case CoverGrid::Done::taken:
            take_picture(context, feedback);
            break;
        case CoverGrid::Done::automatic:
            automatic_picture(context, feedback);
            break;
        case CoverGrid::Done::back:
            covers_.close();
            open_list(context);
            for (int i = 0; i < static_cast<int>(items_.size()); ++i)
            {
                if (items_[static_cast<std::size_t>(i)].what ==
                    (picking_square_ ? Do::square_picture : Do::picture))
                    choice_ = i;
            }
            break;
        case CoverGrid::Done::closed:
            covers_.close();
            mode_ = Mode::closed;
            feedback.play(audio::Cue::modal_close);
            break;
        }
        // The cover viewed is the one the shell loads as the backdrop.
        if (mode_ == Mode::pictures && covers_.viewing())
        {
            context.backdrop_path = covers_.file();
            showing_ = true;
        }
        else if (std::exchange(showing_, false))
            context.backdrop_path.clear();
        return true;
    }
    case Mode::copying:
        follow_copy(context, feedback, launcher);
        if (mode_ != Mode::copying)
            return true;
        copy_for_ += dt;
        if (quiet)
        {
            if (copy_for_ >= kQuietCopy)
                feedback.play(audio::Cue::modal_open);
            if (!input.is_pressed(Action::back))
                return true;
        }
        break;
    case Mode::list:
    case Mode::players:
    case Mode::discs:
        break;
    }

    const int count = static_cast<int>(items_.size());
    if (const int next = row_after(input.nav); next != choice_)
    {
        if (tab_of(items_[static_cast<std::size_t>(next)].what) !=
            tab_of(items_[static_cast<std::size_t>(choice_)].what))
        {
            tab_start_ = tab_at();
            tab_from_ = tab_of(items_[static_cast<std::size_t>(choice_)].what);
            tab_for_ = 0.0f;
        }
        choice_ = next;
        feedback.play((high_ > 0 || tabbed_) && input.nav == Direction::left ? audio::Cue::flip
                                                                             : audio::Cue::focus);
    }
    else if (input.is_pressed(Action::back) && mode_ == Mode::players)
    {
        open_list(context);
        for (int i = 0; i < static_cast<int>(items_.size()); ++i)
        {
            if (items_[static_cast<std::size_t>(i)].what == Do::play_with)
                choice_ = i;
        }
        feedback.play(audio::Cue::back);
    }
    else if (input.is_pressed(Action::back) || input.is_pressed(Action::menu))
    {
        if (mode_ == Mode::copying)
            context.network->cancel_copy();
        mode_ = Mode::closed;
        feedback.play(audio::Cue::modal_close);
    }
    else if (input.is_pressed(Action::west) && mode_ == Mode::list)
    {
        mode_ = Mode::closed;
        favourite(context, title_at_, feedback);
    }
    else if (input.is_pressed(Action::confirm) && choice_ >= 0 && choice_ < count)
        act(context, items_[static_cast<std::size_t>(choice_)], feedback, launcher);
    return true;
}

std::string MoreMenu::label_of(const app::Context &context, const Item &item) const
{
    const library::Title &title = context.library.titles[static_cast<std::size_t>(title_at_)];
    switch (item.what)
    {
    case Do::launch:
        return tr("Launch");
    case Do::details:
        return tr("Details…");
    case Do::open_case:
        return tr("Open case");
    case Do::favourite:
        return is_favourite(context.library, title.id) ? tr("Remove from Favorites")
                                                       : tr("Add to Favorites");
    case Do::play_with:
        return tr("Play with…");
    case Do::hide:
        return is_hidden(context.library, title.id) ? tr("Show this title") : tr("Hide this title");
    case Do::rename:
        return tr("Rename…");
    case Do::picture:
        return square_choice_ ? tr("Choose main cover…") : tr("Choose picture…");
    case Do::square_picture:
        return tr("Choose secondary cover…");
    case Do::own_picture:
        return tr("Use its own picture");
    case Do::move:
        return trf("Move to {0}", {tr(name_of(item.kind))});
    case Do::player:
    {
        const std::vector<library::Player> players =
            library::players_for(context.library.emulator, title);
        if (item.player >= 0 && static_cast<std::size_t>(item.player) < players.size())
            return players[static_cast<std::size_t>(item.player)].label;
        return "";
    }
    case Do::disc:
        return item.player >= 0 && static_cast<std::size_t>(item.player) < title.discs.size()
                   ? title.discs[static_cast<std::size_t>(item.player)].label
                   : "";
    case Do::stop:
        return tr("Stop");
    }
    return "";
}

std::string MoreMenu::hint_of(const app::Context &context, const Item &item) const
{
    const library::Title &title = context.library.titles[static_cast<std::size_t>(title_at_)];
    switch (item.what)
    {
    case Do::favourite:
        return tr(button_name(context.settings, Pad::square));
    case Do::launch:
        return context.network != nullptr && to_copy(title.remote, title.path)
                   ? trf("From {0}", {drive_of(*context.network, title.remote)})
                   : "";
    case Do::stop:
        return context.network != nullptr ? context.network->copy_text() : "";
    case Do::picture:
    case Do::square_picture:
        return picture_sources_;
    case Do::play_with:
    {
        const library::Player player = player_of(context.library, title);
        for (const library::Player &one : library::players_for(context.library.emulator, title))
        {
            if (one.key == player.key)
                return one.label;
        }
        return "";
    }
    case Do::player:
    {
        const std::vector<library::Player> players =
            library::players_for(context.library.emulator, title);
        if (item.player >= 0 && static_cast<std::size_t>(item.player) < players.size() &&
            players[static_cast<std::size_t>(item.player)].key ==
                player_of(context.library, title).key)
            return tr("In use");
        return "";
    }
    default:
        return "";
    }
}

void MoreMenu::draw_list(gfx::DrawList &list, const app::Context &context, float a) const
{
    if (!panel_)
        return;
    const library::Title &title = context.library.titles[static_cast<std::size_t>(title_at_)];
    const std::string heading =
        listed_ == Mode::players ? tr("Play with")
        : listed_ == Mode::discs ? tr("Choose a disc")
        : listed_ == Mode::copying
            ? trf("Copying from {0}", {drive_of(*context.network, title.remote)})
            : tr("More");
    MorePanel panel;
    panel.heading = heading;
    panel.name = title.name;
    panel.entry = &entry_;
    for (const Item &item : items_)
        panel.rows.push_back(
            {label_of(context, item), hint_of(context, item), tabbed_ ? tab_of(item.what) : 0});
    panel.choice = choice_;
    if (tabbed_ && listed_ == Mode::list && choice_ >= 0 &&
        choice_ < static_cast<int>(items_.size()))
    {
        panel.tabs = {tr("Play"), tr("Edit"), tr("Organize")};
        panel.tab = tab_of(items_[static_cast<std::size_t>(choice_)].what);
        panel.tab_for = tab_for_;
        panel.tab_from = tab_from_;
        panel.tab_at = tab_at();
    }
    panel.favourite = listed_ == Mode::list;
    panel.shown = a;
    if (page_)
    {
        panel.details = &details_;
        panel.behind = behind_;
        panel.front = front_;
    }
    panel_(list, panel);
}

void MoreMenu::draw(gfx::DrawList &list, const app::Context &context) const
{
    const ui::FontRef &bold = context.fonts.semibold;
    if (bold.font == nullptr)
        return;
    const std::vector<library::Title> &titles = context.library.titles;
    const bool valid = title_at_ >= 0 && static_cast<std::size_t>(title_at_) < titles.size();
    if (valid && shown_ > 0.0f)
        draw_list(list, context, shown_);
    if (valid && mode_ == Mode::typing)
        typing_.draw(list, context);
    if (valid && mode_ == Mode::pictures)
        covers_.draw(list, context);
    if (page_)
    {
        // Drawn with More's.
    }
    else if (details_panel_ && details_shown_ > 0.0f)
    {
        details_panel_(list, details_, details_shown_);
    }
    if (note_for_ > 0.0f)
    {
        const float alpha = std::min(1.0f, note_for_ / 0.3f);
        constexpr float kSize = 30.0f;
        constexpr float kPad = 34.0f;
        constexpr float kHeight = 64.0f;
        const float width = bold.measure(note_, kSize) + kPad * 2.0f;
        const gfx::Rect pill = {(1920.0f - width) / 2.0f, 72.0f, width, kHeight};
        list.rounded_rect(pill, kHeight / 2.0f, gfx::Color::rgb(0x000000, 0.72f * alpha));
        ui::text(list, bold, note_, 960.0f, pill.y + 43.0f, kSize, gfx::Color::rgb(0xffffff, alpha),
                 gfx::Align::center);
    }
}

} // namespace hui::looks
