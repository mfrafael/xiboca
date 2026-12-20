// Dashboard looks - The rows of Settings' pages, by number.
// Copyright (C) 2026 mfrafael
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

namespace hui::looks::settings_rows
{

enum : int
{
    kMusic = 1,
    kEffects,
    kMenu,
    kTitleMusic,
    kBootVideo = 20,
    kButtons,
    kControls,
    kLanguage,
    kEndless,
    kLookRow = 50, // Dashboard: a row per look
    // Metadata's list: a row per source, then the shapes.
    kSourceRow = 100,
    kShapes = 200,
    kShapeRow = 300,
    kNoSquare = 299, // Cover shape: Blades' card with no square picture
    kCleanUp = 400,  // Clean up pictures, and its page's rows
    kCleanInfo,
    kCleanNow,
    kEveryVersion = 500, // Emulators' list, after its systems
    kLookAgain,
    kFound,
    kShowSystem, // a system's page
    kStartsIn,
    kFoundRow = 520,   // an emulator each
    kLookDrives = 600, // Game Locations' list, after its folders
    kDriveAddress,     // a drive's page
    kDriveUser,
    kDriveGames,
    kDriveRemove,
    kSearchAgain, // the search
    kPhonePage,
    kTypeAddress,
    kSignIn,
    kStart, // "Where are your games?", and its rows
    kOnNetwork,
    kOnDrive,
    kOnConsole,
    kDrivesAgain,
    kHowTo,
    kNotNow,
    kReady, // a drive just added
    kAddAnother,
    kAllSet,
    kGuideRow = 640,   // How to share: a kind of computer each
    kStepRow = 650,    // its steps
    kLocalRow = 660,   // On this console: an emulator each
    kPlaceRow = 750,   // a USB drive's folder each, in Game Locations' list
    kGamesRow = 700,   // On a USB drive: a folder found each
    kDriveRow = 2000,  // a drive each
    kServerRow = 2100, // a machine found each
    kFolderRow = 2400, // a folder it shares each
    kSystemRow = 1000, // a system each
    // Every source's page ends with these; a source's own rows stay under.
    kMoveUp = 900,
    kMoveDown,
};

} // namespace hui::looks::settings_rows
