// Dashboard looks - Settings, Emulators: the systems shown and what plays them.
// Copyright (C) 2026 mfrafael
// SPDX-License-Identifier: GPL-3.0-or-later

#include "looks/emulator_settings.hpp"

#include "core/i18n.hpp"
#include "looks/content.hpp"
#include "looks/more.hpp"

#include <algorithm>
#include <utility>

namespace hui::looks
{

std::vector<EmulatedSystem> emulated_systems(const library::Library &library,
                                             const orion::LibraryPrefs &prefs)
{
    std::vector<EmulatedSystem> all;
    for (const library::Title &title : library.titles)
    {
        if (!title.is_rom())
            continue;
        const std::string system = library::shelf_system(title.system);
        auto at = std::find_if(all.begin(), all.end(),
                               [&](const EmulatedSystem &e) { return e.system == system; });
        if (at == all.end())
        {
            EmulatedSystem fresh;
            fresh.system = system;
            fresh.label = system_console(system);
            at = all.insert(all.end(), std::move(fresh));
        }
        ++at->games;
        // Its files may be of several kinds, each with players of its own.
        for (library::Player &player : library::players_for(library.emulator, title))
        {
            if (std::none_of(at->players.begin(), at->players.end(),
                             [&](const library::Player &p) { return p.key == player.key; }))
                at->players.push_back(std::move(player));
        }
        // A game with a choice of its own says nothing of its system.
        if (at->now.key.empty() && prefs.game_player(title.id).empty())
            at->now = player_of(library, prefs, title);
    }
    for (EmulatedSystem &one : all)
    {
        // The emulator that found a game is named as the list names it.
        for (const library::Player &player : one.players)
        {
            if (player.key == one.now.key)
                one.now.label = player.label;
        }
        if (one.now.label.empty() && one.now.app != nullptr)
            one.now.label = one.now.app->name;
    }
    std::sort(all.begin(), all.end(),
              [](const EmulatedSystem &a, const EmulatedSystem &b)
              {
                  const auto order = [](const std::string &s)
                  { return std::pair{system_maker(s), system_console(s)}; };
                  return order(a.system) < order(b.system);
              });
    return all;
}

std::string short_player(const library::Player &player)
{
    const std::string before = "RetroArch · ";
    return player.label.rfind(before, 0) == 0 ? player.label.substr(before.size()) : player.label;
}

std::string games_text(int games)
{
    return games == 1 ? i18n::tr("1 game") : i18n::trf("{0} games", {std::to_string(games)});
}

} // namespace hui::looks
