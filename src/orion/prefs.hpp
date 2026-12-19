// ORION Media Center - The library's preferences: folders, systems, names, pictures.
// Copyright (C) 2026 BlackBearReloaded
// Copyright (C) 2026 mfrafael
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "library/emulators.hpp"

#include <string>
#include <utility>
#include <vector>

namespace hui::orion
{

// A folder of games the player added for one emulator: under /data or /mnt.
// An empty system means "worked out from the folder's name", an empty
// emulator RetroArch (library/emulators.hpp, GameFolder).
struct RomFolder
{
    std::string path;
    std::string system;
    std::string emulator; // "porpoise", "ps5sx2"; empty: RetroArch
};

// What the player chose for one emulated system. Systems not listed are on.
struct SystemPref
{
    std::string system;  // "Nintendo - Game Boy Advance"
    bool enabled = true; // its games are listed
    // What its games start in (library::Player::key); empty: the emulator
    // that found each. A game's own choice (game_players) wins.
    std::string player;
};

// The longest name a title can be given, in bytes.
inline constexpr std::size_t kMaxTitleName = 64;

// What the library remembers between launches, kept in
// <state_dir>/library.json. Unknown keys are ignored and a value out of range
// is left at its default, so the file can be edited by hand.
struct LibraryPrefs
{
    std::vector<SystemPref> systems;
    std::vector<RomFolder> rom_folders;
    bool setup_done = false; // the first run's "Where are your games?" was seen
    // Every file of a game RetroArch plays has a cover (bad dumps, hacks,
    // other regions); off, only the best of them (library::keep_best_versions).
    bool every_version = false;
    // Which of RomM's games the library lists (orion/romm.hpp): "missing",
    // the ones not on the console already, or "off". (Every one, a second copy
    // of each game the console has: a large catalogue ran the app out of
    // memory.)
    std::string romm_show = "missing";
    // New games for an emulator get box art from the internet on start.
    bool auto_art = true;
    // The dashboard looks' Metadata (looks/settings_screen.hpp). auto_art is
    // "Use LaunchBox"; these say which of its other pictures are fetched
    // beside the covers (off until the player asks: they are downloads), and
    // whether MAME's set names give way to their games' names.
    bool art_discs = false;
    bool art_carts = false;
    bool art_square = false;
    bool mame_names = true;
    // The systems whose tiles are square, by libretro database name ("" for
    // the console's own titles); every other system is portrait.
    std::vector<std::string> square_systems;
    bool square_system(const std::string &system) const;
    void set_square_system(const std::string &system, bool square);
    // Where pictures come from, first first (looks/metadata_sources.hpp ids).
    std::vector<std::string> source_order = {"launchbox"};
    // SteamGridDB, the second source: off until the player brings a key and
    // turns it on; then the covers others lacked, and Square pictures only
    // when asked (they are downloads).
    bool grid_on = false;
    bool grid_covers = true;
    bool grid_square = false;
    // Blades' card and list when no picture is square: "blur" (the cover
    // whole on its blur), "crop" (its middle) or "stretch".
    std::string square_fallback = "blur";

    bool system_enabled(const std::string &system) const;
    std::string system_player(const std::string &system) const;
    void set_system_player(const std::string &system, const std::string &key);
    void set_system_enabled(const std::string &system, bool enabled);

    // Titles (and games for an emulator) the player hid, by item id
    // (library::is_item_id).
    std::vector<std::string> hidden_titles;
    // How the player chose to play a game for an emulator (library::Player
    // key), by its id; games not listed play as found.
    std::vector<std::pair<std::string, std::string>> game_players;
    std::string game_player(const std::string &id) const;
    // An empty key goes back to the default.
    void set_game_player(const std::string &id, const std::string &key);
    bool title_hidden(const std::string &id) const;
    // False for an id that is not an item id, or when too many are hidden.
    bool set_title_hidden(const std::string &id, bool hidden);
    // The player's own names for titles, by item id (Options, Rename).
    std::vector<std::pair<std::string, std::string>> title_names;
    std::string title_name(const std::string &id) const;
    // An empty name gives the title its own back.
    void set_title_name(const std::string &id, const std::string &name);
};

// The folder box art goes in.
std::string art_folder(const std::string &state_dir);
// The player's game folders as the emulator scan takes them.
std::vector<library::GameFolder> game_folders(const LibraryPrefs &prefs);

LibraryPrefs load_prefs(const std::string &state_dir);
// Atomic; false when state_dir is empty or unwritable.
bool save_prefs(const std::string &state_dir, const LibraryPrefs &prefs);

} // namespace hui::orion
