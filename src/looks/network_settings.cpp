// Dashboard looks - Settings, Game Locations: the folders whose games show here.
// Copyright (C) 2026 mfrafael
// SPDX-License-Identifier: GPL-3.0-or-later
//
// Part of SettingsScreen (looks/settings_screen.hpp): the tile's list, a
// drive's page and the search for one (the guide that opens the first time
// is looks/start_settings.cpp). What they show is looks/network.hpp's, built again when its
// revision grows.

#include "looks/settings_screen.hpp"

#include "core/i18n.hpp"
#include "looks/network.hpp"
#include "looks/settings_rows.hpp"
#include "orion/drives.hpp"
#include "orion/key_page.hpp"
#include "orion/prefs.hpp"
#include "orion/shares.hpp"

#include <algorithm>
#include <string>

namespace hui::looks
{

using namespace settings_rows;
using i18n::tr;
using i18n::trf;

namespace
{

const orion::Share *drive_with(const Network &network, const std::string &id)
{
    for (const orion::Share &drive : network.drives())
    {
        if (drive.id == id)
            return &drive;
    }
    return nullptr;
}

// The games that show from a folder of the console's own files.
int games_in(const library::Library &library, const std::string &folder)
{
    return static_cast<int>(
        std::count_if(library.titles.begin(), library.titles.end(), [&](const library::Title &title)
                      { return title.is_rom() && title.path.rfind(folder + "/", 0) == 0; }));
}

// "USB drive 1, roms" for /mnt/usb0/roms.
std::string place_name(const std::string &path)
{
    const std::string root = orion::drive_of(path);
    const std::string drive = orion::drive_name(root);
    if (drive.empty() || path.size() <= root.size())
        return drive.empty() ? path : drive;
    std::string name = drive;
    for (const char c : path.substr(root.size()))
        name += c == '/' ? std::string(", ") : std::string(1, c);
    return name;
}

} // namespace

int games_of(const library::Library &library, const std::string &id)
{
    const std::string there = std::string(orion::kShareScheme) + id + "/";
    const std::string here = library.state_dir + "/shares/" + id + "/";
    int games = 0;
    for (const library::Title &title : library.titles)
    {
        if (title.is_rom() && (title.remote.rfind(there, 0) == 0 || title.path.rfind(here, 0) == 0))
            ++games;
    }
    return games;
}

std::string plain_problem(const std::string &problem)
{
    const char *hint = orion::share_hint(problem);
    return *hint != '\0' ? tr(hint)
                         : trf("It did not answer. Is the computer on? ({0})", {problem});
}

bool SettingsScreen::has_places(const app::Context &context)
{
    return !context.network->drives().empty() ||
           !orion::load_prefs(context.library.state_dir).rom_folders.empty();
}

void SettingsScreen::build_network(const app::Context &context)
{
    const Network *network = context.network;
    if (network == nullptr)
    {
        form_.add_value(kDriveRow, tr("There is no network here"), "");
        return;
    }
    network_revision_ = network->revision();
    network_generation_ = context.library.generation;
    network_scanning_ = context.scanning;
    const auto browser = [&]()
    {
        if (!context.key_page_url.empty())
            form_.add_value(kPhonePage, tr("In a browser"), context.key_page_url);
    };
    switch (sub_)
    {
    case Sub::drive:
    {
        const orion::Share *drive = drive_with(*network, drive_);
        if (drive == nullptr)
        {
            form_.add_value(kDriveRow, tr("This drive was removed"), "");
            return;
        }
        form_.add_value(kDriveAddress, tr("Address"), orion::share_address(*drive));
        ui::FormRow &user = form_.add_action(kSignIn, tr("Signs in as"));
        user.text = drive->user.empty() ? tr("Guest") : drive->user;
        user.description = tr("Change the user and password");
        form_.add_value(kDriveGames, tr("Games"),
                        std::to_string(games_of(context.library, drive->id)));
        form_
            .add_action(kDriveRemove, sure_ ? tr("Press again to remove") : tr("Remove this drive"))
            .description = tr("Its games leave the list. Nothing on the drive changes");
        break;
    }
    case Sub::place:
        form_.add_value(kDriveAddress, tr("Folder"), place_);
        form_.add_value(kDriveGames, tr("Games"),
                        std::to_string(games_in(context.library, place_)));
        form_
            .add_action(kDriveRemove,
                        sure_ ? tr("Press again to remove") : tr("Remove this folder"))
            .description = tr("Its games leave the list. Nothing on the drive changes");
        break;
    case Sub::search:
        if (network->finding())
            form_.add_value(kServerRow, tr("Looking on your network..."), "");
        for (std::size_t i = 0; i < network->servers().size(); ++i)
        {
            const sys::SmbServer &server = network->servers()[i];
            ui::FormRow &row = form_.add_action(kServerRow + static_cast<int>(i),
                                                server.name.empty() ? server.address : server.name);
            row.text = server.name.empty() ? "" : server.address;
            row.description = tr("Shows the folders this computer shares");
        }
        if (!network->finding())
        {
            if (network->servers().empty())
                form_.add_value(kServerRow, tr("No computer answered"), "");
            form_.add_action(kSearchAgain, tr("Look again")).description =
                tr("It has to be on, sharing a folder, and on this network");
        }
        form_.add_action(kTypeAddress, tr("Type its address")).description =
            tr("For a computer that is not in the list");
        browser();
        break;
    case Sub::folders:
        if (network->finding())
            form_.add_value(kFolderRow, tr("Asking for its folders..."), "");
        else if (!network->find_error().empty())
            form_.add_action(kSearchAgain, tr("It did not let us in")).description =
                plain_problem(network->find_error());
        else if (network->folders().empty())
            form_.add_value(kFolderRow, tr("It shares no folder"), "");
        for (std::size_t i = 0; i < network->folders().size(); ++i)
            form_.add_action(kFolderRow + static_cast<int>(i), network->folders()[i]).description =
                tr("Adds this folder. Its games are in folders named for their systems");
        if (!network->finding())
            form_.add_action(kSignIn, tr("Sign in")).description =
                tr("With a user and password of that computer");
        break;
    case Sub::top:
        for (std::size_t i = 0; i < network->drives().size(); ++i)
        {
            const orion::Share &drive = network->drives()[i];
            const std::string problem = network->problem(drive.id);
            ui::FormRow &row = form_.add_action(
                kDriveRow + static_cast<int>(i),
                drive.folder.empty() ? drive.share : drive.share + "/" + drive.folder);
            row.text = network->looking() ? tr("Looking...")
                       : problem.empty()  ? games_text(games_of(context.library, drive.id))
                                          : tr("No answer");
            row.description =
                !network->looking() && !problem.empty()
                    ? plain_problem(problem)
                    : tr("Games open from the drive. One that cannot is copied here, and the "
                         "copy is deleted after you play");
        }
        {
            const orion::LibraryPrefs prefs = orion::load_prefs(context.library.state_dir);
            for (std::size_t i = 0; i < prefs.rom_folders.size(); ++i)
            {
                const std::string &path = prefs.rom_folders[i].path;
                ui::FormRow &row =
                    form_.add_action(kPlaceRow + static_cast<int>(i), place_name(path));
                row.text = context.scanning ? tr("Looking...")
                                            : games_text(games_in(context.library, path));
                row.description = tr("Its games show while the drive is plugged in");
            }
        }
        form_.add_action(kStart, tr("Add games")).description =
            tr("From a computer, a NAS or a USB drive");
        if (has_places(context))
        {
            form_.add_action(kLookDrives, tr("Look for games again")).description =
                tr("Reads every folder now. Xiboca also does it each time it opens");
        }
        break;
    default:
        build_start(context);
        break;
    }
}

void SettingsScreen::apply_network(app::Context &context, int id, ui::Event event,
                                   app::Feedback &feedback)
{
    Network *network = context.network;
    if (network == nullptr || event != ui::Event::activated)
        return;
    if (apply_start(context, id, feedback))
        return;
    const auto at = [&](int first, std::size_t count)
    { return id >= first && static_cast<std::size_t>(id - first) < count; };
    if (id == kSearchAgain)
    {
        network->find(orion::local_address());
        turn(context, Sub::search);
    }
    else if (id == kLookDrives)
    {
        network->look();
        context.rescan_requested = true; // the USB drives' too
        build(context);
        form_.focus_row(kLookDrives);
    }
    else if (id == kDriveRemove)
    {
        if (!sure_)
        {
            sure_ = true;
            build(context);
            form_.focus_row(kDriveRemove);
            return;
        }
        if (sub_ == Sub::place)
            keep_folder(context, place_, feedback); // there: so off it
        else
            network->remove(drive_);
        turn(context, Sub::top);
    }
    else if (sub_ == Sub::top && at(kDriveRow, network->drives().size()))
    {
        const orion::Share &drive = network->drives()[static_cast<std::size_t>(id - kDriveRow)];
        drive_ = drive.id;
        drive_name_ = drive.folder.empty() ? drive.share : drive.share + "/" + drive.folder;
        turn(context, Sub::drive);
    }
    else if (sub_ == Sub::top && id >= kPlaceRow && id < kPlaceRow + 16)
    {
        const orion::LibraryPrefs prefs = orion::load_prefs(context.library.state_dir);
        place_at_ = id - kPlaceRow;
        if (static_cast<std::size_t>(place_at_) >= prefs.rom_folders.size())
            return;
        place_ = prefs.rom_folders[static_cast<std::size_t>(place_at_)].path;
        drive_name_ = place_name(place_);
        turn(context, Sub::place);
    }
    else if (sub_ == Sub::search && at(kServerRow, network->servers().size()))
    {
        network->open_server(network->servers()[static_cast<std::size_t>(id - kServerRow)].address);
        turn(context, Sub::folders);
    }
    else if (sub_ == Sub::folders && at(kFolderRow, network->folders().size()))
    {
        drive_name_ = network->folders()[static_cast<std::size_t>(id - kFolderRow)];
        drive_ = network->add_folder(drive_name_);
        if (drive_.empty())
            feedback.play(audio::Cue::error);
        turn(context, drive_.empty() ? Sub::top : Sub::ready);
    }
}

// The rows follow the drives as they answer.
void SettingsScreen::follow_network(const app::Context &context)
{
    if (!open_ || page_ != Role::locations || context.network == nullptr ||
        (context.network->revision() == network_revision_ &&
         context.library.generation == network_generation_ &&
         context.scanning == network_scanning_))
        return;
    const int id = form_.focus_id();
    const int focus = form_.focus();
    const bool waited = form_.row_count() > 0 && form_.row_at(0).kind == ui::FormRowKind::value;
    build(context);
    // What was waited for is there: to it, from the row under the waiting.
    if (waited && sub_ != Sub::drive && form_.row_at(0).kind != ui::FormRowKind::value)
    {
        form_.set_focus(0);
        return;
    }
    form_.set_focus(std::clamp(focus, 0, std::max(0, form_.row_count() - 1)));
    form_.focus_row(id);
}

} // namespace hui::looks
