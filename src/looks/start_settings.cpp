// Dashboard looks - Settings, Game Locations: "Where are your games?", the first-run guide.
// Copyright (C) 2026 mfrafael
// SPDX-License-Identifier: GPL-3.0-or-later
//
// Part of SettingsScreen (looks/settings_screen.hpp). It opens by itself the
// first time, when there is no game for an emulator and no network drive,
// and from Add games in the list after that: games on a computer (found, or its
// address typed here; signed in to when it asks), games on this console, and
// how to share a folder from each kind of computer. Nothing in it needs a
// phone, a computer's terminal or the name of a protocol.

#include "looks/settings_screen.hpp"

#include "core/i18n.hpp"
#include "looks/network.hpp"
#include "looks/settings_rows.hpp"
#include "orion/key_page.hpp"
#include "orion/shares.hpp"

#include <algorithm>
#include <array>
#include <string>
#include <utility>

namespace hui::looks
{

using namespace settings_rows;
using i18n::marked;
using i18n::tr;
using i18n::trf;

namespace
{

constexpr std::size_t kMostTyped = 120;

struct Step
{
    const char *what;
    const char *how;
};
struct Guide
{
    const char *name;
    std::array<Step, 4> steps;
};

constexpr const char *kFolders = marked("The one with a folder for each system in it, such as "
                                        "PlayStation, SNES or Nintendo 64");

const std::array<Guide, 4> &guides()
{
    static const std::array<Guide, 4> all = {{
        {"Windows",
         {{{marked("1. Right-click your games' folder"), kFolders},
           {marked("2. Properties, Sharing, Share"),
            marked("Your own user is in the list already. Press Share, then Done")},
           {marked("3. Make the network private"),
            marked("Windows Settings, Network and internet, Properties: a public network hides "
                   "the computer")},
           {marked("4. Find the computer here"),
            marked("Sign in with your Windows user and password. A Microsoft account uses its "
                   "email address and password, not the PIN")}}}},
        {"Mac",
         {{{marked("1. Turn on File Sharing"), marked("System Settings, General, Sharing")},
           {marked("2. Add your games' folder"),
            marked("The i button beside File Sharing, then + under Shared Folders")},
           {marked("3. Options, then turn on your user"),
            marked("Under Windows File Sharing. The Mac asks for your password")},
           {marked("4. Find the Mac here"), marked("Sign in with that user and password")}}}},
        {"Linux",
         {{{marked("1. Right-click your games' folder"), kFolders},
           {marked("2. Share it on the network"),
            marked("Properties, Share, or Sharing Options. It offers to install Samba when it is "
                   "missing")},
           {marked("3. Let a user with a password in"),
            marked("Games open straight from the network for a user. For guests some have to be "
                   "copied first")},
           {marked("4. Find the computer here"), marked("Sign in with that user and password")}}}},
        {"NAS",
         {{{marked("1. Turn on SMB"),
            marked("In the NAS's own settings, under file services or sharing")},
           {marked("2. Share your games' folder"), kFolders},
           {marked("3. Let your user open it"), marked("Reading is enough: nothing is changed "
                                                       "on it")},
           {marked("4. Find the NAS here"), marked("Sign in with that user and password")}}}},
    }};
    return all;
}

} // namespace

std::string guide_name(int guide)
{
    return guide >= 0 && static_cast<std::size_t>(guide) < guides().size()
               ? guides()[static_cast<std::size_t>(guide)].name
               : "";
}

// The first run: nothing to play on an emulator yet, and nobody said where.
bool SettingsScreen::wants_start(const app::Context &context)
{
    if (first_asked_ || !context.library.scanned || !context.library.offer_setup ||
        context.network == nullptr)
        return false;
    first_asked_ = true;
    const std::vector<library::Title> &titles = context.library.titles;
    return context.network->drives().empty() &&
           std::none_of(titles.begin(), titles.end(),
                        [](const library::Title &title) { return title.is_rom(); }) &&
           !orion::load_prefs(context.library.state_dir).setup_done;
}

// Seen, whatever was answered: it does not open by itself again.
void SettingsScreen::finish_start(const app::Context &context)
{
    if (!open_ || !std::exchange(first_, false))
        return;
    orion::LibraryPrefs prefs = orion::load_prefs(context.library.state_dir);
    prefs.setup_done = true;
    orion::save_prefs(context.library.state_dir, prefs);
}

void SettingsScreen::turn(const app::Context &context, Sub to)
{
    sub_ = to;
    sure_ = false;
    if (to == Sub::start)
        guided_ = true;
    else if (to == Sub::top)
        guided_ = false;
    build(context);
    form_.set_focus(0);
}

void SettingsScreen::build_start(const app::Context &context)
{
    const Network &network = *context.network;
    const std::vector<library::EmulatorApp> &apps = context.library.emulator.apps;
    switch (sub_)
    {
    case Sub::start:
        form_.add_action(kOnNetwork, tr("On a computer or a NAS")).description =
            tr("Xiboca finds it on your network, and its games open from there");
        form_.add_action(kOnDrive, tr("On a USB drive")).description =
            tr("A stick or a disk plugged into the console, or its extended storage");
        form_.add_action(kOnConsole, tr("On this console")).description =
            tr("Where to copy them, for each emulator you have");
        form_.add_action(kHowTo, tr("How to share a folder")).description =
            tr("Step by step, for Windows, Mac, Linux or a NAS");
        form_.add_action(kNotNow, tr("Not now")).description =
            tr("You can add games later in Settings, Game Locations");
        break;
    case Sub::plugged:
    {
        if (drive_look_.running())
        {
            form_.add_value(kGamesRow, tr("Looking at the drives..."), "");
            break;
        }
        const orion::LibraryPrefs prefs = orion::load_prefs(context.library.state_dir);
        for (std::size_t i = 0; i < on_drives_.folders.size(); ++i)
        {
            const GamesOnDrive &one = on_drives_.folders[i];
            const bool kept = std::any_of(prefs.rom_folders.begin(), prefs.rom_folders.end(),
                                          [&](const orion::RomFolder &folder)
                                          { return folder.path == one.path; });
            ui::FormRow &row = form_.add_action(kGamesRow + static_cast<int>(i), one.name);
            row.text = kept ? tr("Added") : "";
            std::string systems;
            for (std::size_t s = 0; s < one.systems.size() && s < 4; ++s)
                systems += (s == 0 ? "" : ", ") + one.systems[s];
            if (one.systems.size() > 4)
                systems =
                    trf("{0} and {1} more", {systems, std::to_string(one.systems.size() - 4)});
            row.description = trf(kept ? "{0}. Press to take its games off the list"
                                       : "{0}. Press to add its games",
                                  {systems});
        }
        if (on_drives_.folders.empty())
            form_
                .add_action(kGamesRow, on_drives_.drives == 0 ? tr("No drive is plugged in")
                                                              : tr("No games found on it"))
                .description = tr("Games have to be in folders named for their systems, such as "
                                  "PlayStation or SNES. The drive is exFAT or FAT32");
        form_.add_action(kDrivesAgain, tr("Look again")).description =
            tr("After plugging in a drive");
        break;
    }
    case Sub::local:
        for (std::size_t i = 0; i < apps.size(); ++i)
        {
            if (apps[i].folders.empty())
                continue;
            form_.add_action(kLocalRow + static_cast<int>(i), apps[i].name).description =
                trf("Copy each system's games into a folder named for it, in {0}",
                    {apps[i].folders.front()});
        }
        if (form_.row_count() == 0)
            form_.add_action(kLocalRow, tr("No emulator here yet")).description =
                tr("Install one first, such as RetroArch for PS5. Its games then show here");
        break;
    case Sub::guides:
        for (std::size_t i = 0; i < guides().size(); ++i)
            form_.add_action(kGuideRow + static_cast<int>(i), guides()[i].name).description =
                tr("Four steps, done on that computer");
        break;
    case Sub::steps:
        for (std::size_t i = 0; i < 4; ++i)
        {
            const Step &step = guides()[static_cast<std::size_t>(guide_)].steps[i];
            form_.add_action(kStepRow + static_cast<int>(i), tr(step.what)).description =
                tr(step.how);
        }
        form_.add_action(kOnNetwork, tr("Find it now")).description =
            tr("Looks for computers on your network");
        break;
    default: // Sub::ready
    {
        const std::string problem = network.problem(drive_);
        const int games = games_of(context.library, drive_);
        if (network.looking() || context.scanning)
        {
            form_.add_value(kReady, tr("Looking for your games..."), "");
            break;
        }
        if (!problem.empty())
        {
            form_.add_action(kReady, tr("It did not open")).description = plain_problem(problem);
            form_.add_action(kSignIn, tr("Sign in")).description =
                tr("With a user and password of that computer");
        }
        else
        {
            ui::FormRow &row = form_.add_action(kReady, tr("Found"));
            row.text = games_text(games);
            row.description =
                games > 0 ? tr("They are in their systems' places now, covers on the way")
                : apps.empty()
                    ? tr("Xiboca needs an emulator to play them. RetroArch for PS5 plays most "
                         "systems")
                    : tr("Games have to be in folders named for their systems, such as "
                         "PlayStation or SNES, and an emulator here has to play them");
        }
        form_.add_action(kAllSet, tr("Done"));
        form_.add_action(kAddAnother, tr("Add another folder"));
        break;
    }
    }
}

// What the guide's rows do, and those that bring the keyboard up.
// The rows that only tell something are actions too: a plain value takes no
// focus, and what it has to say shows with it.
bool SettingsScreen::apply_start(app::Context &context, int id, app::Feedback &feedback)
{
    switch (id)
    {
    case kStart:
        turn(context, Sub::start);
        return true;
    case kOnNetwork:
    case kAddAnother:
        context.network->find(orion::local_address());
        turn(context, Sub::search);
        return true;
    case kOnDrive:
    case kDrivesAgain:
        drive_look_.start(mounts_, context.library.emulator);
        turn(context, Sub::plugged);
        return true;
    case kOnConsole:
        turn(context, Sub::local);
        return true;
    case kHowTo:
        turn(context, Sub::guides);
        return true;
    case kNotNow:
    case kAllSet:
        if (first_ || !has_places(context))
        {
            finish_start(context);
            open_ = false;
            feedback.play(audio::Cue::modal_close);
        }
        else
            turn(context, Sub::top);
        return true;
    case kTypeAddress:
        type(Field::address);
        feedback.play(audio::Cue::modal_open);
        return true;
    case kSignIn:
        type(Field::user);
        feedback.play(audio::Cue::modal_open);
        return true;
    default:
        break;
    }
    if (id >= kGuideRow && static_cast<std::size_t>(id - kGuideRow) < guides().size())
    {
        guide_ = id - kGuideRow;
        turn(context, Sub::steps);
        return true;
    }
    if (sub_ == Sub::plugged && id >= kGamesRow &&
        static_cast<std::size_t>(id - kGamesRow) < on_drives_.folders.size())
    {
        keep_folder(context, on_drives_.folders[static_cast<std::size_t>(id - kGamesRow)].path,
                    feedback);
        build(context);
        form_.focus_row(id);
        return true;
    }
    return false;
}

void SettingsScreen::follow_drives(const app::Context &context)
{
    if (!drive_look_.take_finished(&on_drives_) || !open_ || page_ != Role::locations ||
        sub_ != Sub::plugged)
        return;
    build(context);
    form_.set_focus(0);
}

// On the library's list of folders, or off it when it is there.
void SettingsScreen::keep_folder(app::Context &context, const std::string &path,
                                 app::Feedback &feedback)
{
    orion::LibraryPrefs prefs = orion::load_prefs(context.library.state_dir);
    if (std::erase_if(prefs.rom_folders,
                      [&](const orion::RomFolder &folder) { return folder.path == path; }) == 0)
        prefs.rom_folders.push_back({path, "", ""});
    // As many, and as long, as the file keeps (orion/prefs.cpp).
    if (prefs.rom_folders.size() > 16 || path.size() > 160 ||
        !orion::save_prefs(context.library.state_dir, prefs))
    {
        feedback.play(audio::Cue::error);
        return;
    }
    context.rescan_requested = true;
}

void SettingsScreen::type(Field field)
{
    field_ = field;
    switch (field)
    {
    case Field::address:
        typing_.open(tr("Its address"),
                     tr("Its name or its number. A / and a folder's name may follow"), "",
                     kMostTyped);
        break;
    case Field::user:
        typing_.open(tr("User"), tr("As you sign in to that computer. Empty: as a guest"), "",
                     kMostTyped);
        break;
    case Field::password:
        typing_.open(tr("Password"), trf("Of {0}. It stays on this console", {user_}), "",
                     kMostTyped, true);
        break;
    }
}

void SettingsScreen::typed(app::Context &context, app::Feedback &feedback)
{
    Network &network = *context.network;
    std::string text = typing_.text();
    if (field_ == Field::address)
    {
        orion::Share share;
        if (orion::parse_share_address(text, &share))
        {
            drive_name_ = share.folder.empty() ? share.share : share.share + "/" + share.folder;
            drive_ = network.add(std::move(share));
            turn(context, Sub::ready);
            return;
        }
        // The computer alone, spaces and slashes around it or not.
        std::erase_if(text, [](char c) { return c == '/' || c == '\\' || c == ' '; });
        if (text.empty())
        {
            feedback.play(audio::Cue::error);
            return;
        }
        network.open_server(text);
        turn(context, Sub::folders);
        return;
    }
    if (field_ == Field::user)
    {
        user_ = text;
        if (!user_.empty())
        {
            type(Field::password);
            return;
        }
        text.clear();
    }
    if (sub_ == Sub::folders)
    {
        network.open_server(std::string(network.server()), user_, text);
        turn(context, Sub::folders);
    }
    else
    {
        if (!network.sign_in(drive_, user_, text))
            feedback.play(audio::Cue::error);
        turn(context, Sub::ready);
    }
}

} // namespace hui::looks
