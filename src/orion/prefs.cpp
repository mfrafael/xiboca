// ORION Media Center - The library's preferences: folders, systems, names, pictures.
// Copyright (C) 2026 BlackBearReloaded
// Copyright (C) 2026 mfrafael
// SPDX-License-Identifier: GPL-3.0-or-later

#include "orion/prefs.hpp"

#include "core/save_file.hpp"
#include "library/json.hpp"
#include "library/library.hpp"

#include <algorithm>
#include <utility>

namespace hui::orion
{

namespace
{

constexpr std::size_t kMaxTitles = 4000; // hidden, named or with a player of their own

// The on and off choices, as library.json names them.
struct Switch
{
    const char *key;
    bool LibraryPrefs::*value;
};
constexpr Switch kSwitches[] = {
    {"setup_done", &LibraryPrefs::setup_done},   {"every_version", &LibraryPrefs::every_version},
    {"auto_art", &LibraryPrefs::auto_art},       {"art_discs", &LibraryPrefs::art_discs},
    {"art_carts", &LibraryPrefs::art_carts},     {"art_square", &LibraryPrefs::art_square},
    {"mame_names", &LibraryPrefs::mame_names},   {"grid_on", &LibraryPrefs::grid_on},
    {"grid_covers", &LibraryPrefs::grid_covers}, {"grid_square", &LibraryPrefs::grid_square},
};

std::string file_of(const std::string &state_dir)
{
    return state_dir + "/library.json";
}

SystemPref &system_pref(std::vector<SystemPref> &systems, const std::string &system)
{
    for (SystemPref &pref : systems)
    {
        if (pref.system == system)
            return pref;
    }
    return systems.emplace_back(SystemPref{system, true, ""});
}

// A folder of the player's: absolute, under /data/ or /mnt/, no "..", no
// control characters, at most 160 bytes.
bool valid_folder(std::string_view path)
{
    if (path.size() < 7 || path.size() > 160 ||
        (path.rfind("/data/", 0) != 0 && path.rfind("/mnt/", 0) != 0) ||
        path.find("..") != std::string_view::npos || path.back() == '/')
        return false;
    return std::none_of(path.begin(), path.end(),
                        [](char c) { return static_cast<unsigned char>(c) < 0x20 || c == '\\'; });
}

std::string list_text(const std::vector<std::string> &values)
{
    std::string text = "[";
    for (std::size_t i = 0; i < values.size(); ++i)
        text += (i == 0 ? "" : ", ") + json::quote(values[i]);
    return text + "]";
}

std::string pairs_text(const std::vector<std::pair<std::string, std::string>> &values)
{
    std::string text = "{";
    for (std::size_t i = 0; i < values.size(); ++i)
        text += std::string(i == 0 ? "\n" : ",\n") + "    " + json::quote(values[i].first) + ": " +
                json::quote(values[i].second);
    return text + (values.empty() ? "}" : "\n  }");
}

} // namespace

bool LibraryPrefs::system_enabled(const std::string &system) const
{
    for (const SystemPref &pref : systems)
    {
        if (pref.system == system)
            return pref.enabled;
    }
    return true;
}

std::string LibraryPrefs::system_player(const std::string &system) const
{
    for (const SystemPref &pref : systems)
    {
        if (pref.system == system)
            return pref.player;
    }
    return "";
}

void LibraryPrefs::set_system_player(const std::string &system, const std::string &key)
{
    if (key.size() <= 96)
        system_pref(systems, system).player = key;
}

void LibraryPrefs::set_system_enabled(const std::string &system, bool enabled)
{
    system_pref(systems, system).enabled = enabled;
}

std::string LibraryPrefs::game_player(const std::string &id) const
{
    for (const auto &[game, key] : game_players)
    {
        if (game == id)
            return key;
    }
    return "";
}

void LibraryPrefs::set_game_player(const std::string &id, const std::string &key)
{
    std::erase_if(game_players, [&](const auto &entry) { return entry.first == id; });
    if (!key.empty() && key.size() <= 96 && library::is_item_id(id) &&
        game_players.size() < kMaxTitles)
        game_players.emplace_back(id, key);
}

std::string LibraryPrefs::title_name(const std::string &id) const
{
    for (const auto &[title, name] : title_names)
    {
        if (title == id)
            return name;
    }
    return "";
}

void LibraryPrefs::set_title_name(const std::string &id, const std::string &name)
{
    std::erase_if(title_names, [&](const auto &entry) { return entry.first == id; });
    if (!name.empty() && name.size() <= kMaxTitleName && library::is_item_id(id) &&
        title_names.size() < kMaxTitles)
        title_names.emplace_back(id, name);
}

bool LibraryPrefs::square_system(const std::string &system) const
{
    return std::find(square_systems.begin(), square_systems.end(), system) != square_systems.end();
}

void LibraryPrefs::set_square_system(const std::string &system, bool square)
{
    std::erase(square_systems, system);
    if (square && system.size() <= 96 && square_systems.size() < 256)
        square_systems.push_back(system);
}

bool LibraryPrefs::title_hidden(const std::string &id) const
{
    return std::find(hidden_titles.begin(), hidden_titles.end(), id) != hidden_titles.end();
}

bool LibraryPrefs::set_title_hidden(const std::string &id, bool hidden)
{
    if (!library::is_item_id(id))
        return false;
    std::erase(hidden_titles, id);
    if (!hidden)
        return true;
    if (hidden_titles.size() >= kMaxTitles)
        return false;
    hidden_titles.push_back(id);
    return true;
}

std::string art_folder(const std::string &state_dir)
{
    return state_dir + "/art";
}

std::vector<library::GameFolder> game_folders(const LibraryPrefs &prefs)
{
    std::vector<library::GameFolder> folders;
    for (const RomFolder &folder : prefs.rom_folders)
        folders.push_back({folder.path, folder.system, folder.emulator});
    return folders;
}

LibraryPrefs load_prefs(const std::string &state_dir)
{
    LibraryPrefs prefs;
    std::string text;
    json::Value root;
    if (state_dir.empty() || !save::read_file(file_of(state_dir), &text, 1u << 20) ||
        !json::parse(text, &root) || !root.is_object())
        return prefs;

    for (const Switch &one : kSwitches)
        prefs.*one.value = root[one.key].bool_or(prefs.*one.value);
    for (const json::Value &value : root["hidden_titles"].elements())
        prefs.set_title_hidden(value.string_or(""), true);
    for (const auto &member : root["game_players"].members())
        prefs.set_game_player(member.first, member.second.string_or(""));
    for (const auto &member : root["title_names"].members())
        prefs.set_title_name(member.first, member.second.string_or(""));
    for (const auto &member : root["systems"].members())
    {
        if (member.first.empty() || member.first.size() > 80 || prefs.systems.size() >= 64)
            continue;
        SystemPref pref;
        pref.system = member.first;
        pref.enabled = member.second["enabled"].bool_or(true);
        const std::string player = member.second["player"].string_or("");
        if (player.size() <= 96)
            pref.player = player;
        prefs.systems.push_back(std::move(pref));
    }
    if (const std::string show = root["romm_show"].string_or("");
        show == "missing" || show == "off")
        prefs.romm_show = show; // "all", from before, reads as "missing"
    if (const std::string fallback = root["square_fallback"].string_or("");
        fallback == "blur" || fallback == "crop" || fallback == "stretch")
        prefs.square_fallback = fallback;
    for (const json::Value &value : root["square_systems"].elements())
        prefs.set_square_system(value.string_or(""), true);
    if (root["source_order"].elements().size() > 0)
    {
        prefs.source_order.clear();
        for (const json::Value &value : root["source_order"].elements())
        {
            const std::string id = value.string_or("");
            if (!id.empty() && id.size() <= 32 && prefs.source_order.size() < 16 &&
                std::find(prefs.source_order.begin(), prefs.source_order.end(), id) ==
                    prefs.source_order.end())
                prefs.source_order.push_back(id);
        }
        if (prefs.source_order.empty())
            prefs.source_order = {"launchbox"};
    }
    for (const json::Value &value : root["rom_folders"].elements())
    {
        RomFolder folder;
        folder.path = value["path"].string_or("");
        folder.system = value["system"].string_or("");
        folder.emulator = value["emulator"].string_or("");
        if (valid_folder(folder.path) && folder.system.size() <= 80 &&
            folder.emulator.size() <= 16 && prefs.rom_folders.size() < 16)
            prefs.rom_folders.push_back(std::move(folder));
    }
    return prefs;
}

bool save_prefs(const std::string &state_dir, const LibraryPrefs &prefs)
{
    if (state_dir.empty() || !save::ensure_directory(state_dir))
        return false;
    std::string text = "{\n";
    for (const Switch &one : kSwitches)
        text += "  " + json::quote(one.key) + ": " + (prefs.*one.value ? "true" : "false") + ",\n";
    text += "  \"romm_show\": " + json::quote(prefs.romm_show) + ",\n";
    text += "  \"square_fallback\": " + json::quote(prefs.square_fallback) + ",\n";
    text += "  \"square_systems\": " + list_text(prefs.square_systems) + ",\n";
    text += "  \"source_order\": " + list_text(prefs.source_order) + ",\n";
    text += "  \"hidden_titles\": " + list_text(prefs.hidden_titles) + ",\n";
    text += "  \"game_players\": " + pairs_text(prefs.game_players) + ",\n";
    text += "  \"title_names\": " + pairs_text(prefs.title_names) + ",\n";
    text += "  \"rom_folders\": [";
    for (std::size_t i = 0; i < prefs.rom_folders.size(); ++i)
    {
        text += i == 0 ? "\n" : ",\n";
        text += "    {\"path\": " + json::quote(prefs.rom_folders[i].path) +
                ", \"system\": " + json::quote(prefs.rom_folders[i].system) +
                ", \"emulator\": " + json::quote(prefs.rom_folders[i].emulator) + "}";
    }
    text += prefs.rom_folders.empty() ? "],\n" : "\n  ],\n";
    text += "  \"systems\": {";
    for (std::size_t i = 0; i < prefs.systems.size(); ++i)
    {
        const SystemPref &pref = prefs.systems[i];
        text += i == 0 ? "\n" : ",\n";
        text += "    " + json::quote(pref.system) +
                ": {\"enabled\": " + (pref.enabled ? "true" : "false") +
                ", \"player\": " + json::quote(pref.player) + "}";
    }
    text += prefs.systems.empty() ? "}\n}\n" : "\n  }\n}\n";
    return save::write_atomic(file_of(state_dir), text).empty();
}

} // namespace hui::orion
