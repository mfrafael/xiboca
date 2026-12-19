// Dashboard looks - Settings, Emulators: the systems shown and what plays them.
// Copyright (C) 2026 mfrafael
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "library/emulators.hpp"
#include "library/library.hpp"
#include "orion/prefs.hpp"

#include <string>
#include <vector>

namespace hui::looks
{

// One emulated system with games here, as its row tells it.
struct EmulatedSystem
{
    std::string system; // "Nintendo - Game Boy Advance"
    std::string label;  // "Game Boy Advance": its maker would crowd the row
    int games = 0;
    // Every way its games can be played, and the one they start in now.
    std::vector<library::Player> players;
    library::Player now;
};

// Them all, the ones turned off too, in the Emulators channel's order.
std::vector<EmulatedSystem> emulated_systems(const library::Library &library,
                                             const orion::LibraryPrefs &prefs);

// A player as a narrow row names it: a core without "RetroArch · ".
std::string short_player(const library::Player &player);

// "1 game", "216 games".
std::string games_text(int games);

} // namespace hui::looks
