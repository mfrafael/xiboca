// Dashboard looks - Starting the title a tile stands for.
// Copyright (C) 2026 mfrafael
// SPDX-License-Identifier: GPL-3.0-or-later

#include "looks/launch.hpp"

#include "looks/content.hpp"
#include "looks/launchbox.hpp"
#include "looks/more.hpp"
#include "looks/network.hpp"

#include "core/i18n.hpp"
#include "core/save_file.hpp"
#include "library/case_shapes.hpp"
#include "library/emulators.hpp"
#include "library/library.hpp"
#include "orion/prefs.hpp"
#include "orion/shares.hpp"
#include "platform/ps5/system.hpp"

#include <algorithm>
#include <cstdio>
#include <ctime>
#include <thread>
#include <tuple>
#include <utility>

#include <sys/stat.h>

namespace hui::looks
{
namespace
{

using i18n::tr;
using i18n::trf;

// Built with the app (payload/launcher), from where it is sent to the loader.
constexpr const char *kHelperPath = "/app0/assets/payloads/orion-launcher.elf";
constexpr int kLoaderPort = 9021;
// Long enough to hear the cue and see the press, then the app gets out of
// the way: the helper waits for it to close before it starts the title.
constexpr float kExitDelay = 0.9f;

// One line, for the request (a name with a line break would split it).
std::string one_line(std::string text)
{
    for (char &c : text)
    {
        if (c == '\n' || c == '\r' || c == '\t')
            c = ' ';
    }
    return text;
}

// Appends "<time> <id> <what>" to <state_dir>/launch.txt.
void log_step(const std::string &dir, const library::Title &title, const std::string &what)
{
    if (dir.empty())
        return;
    std::FILE *file = std::fopen((dir + "/launch.txt").c_str(), "a");
    if (file == nullptr)
        return;
    std::fprintf(file, "%lld %s %s: %s\n", static_cast<long long>(std::time(nullptr)),
                 title.id.c_str(), one_line(title.name).c_str(), what.c_str());
    std::fclose(file);
}

// Longer paths do not fit the helper's request lines.
constexpr std::size_t kMaxRequestPath = 1024;

// The start of the request for a game for an emulator: the app that plays it,
// told the game each in its own way (library/emulators.hpp), as ORION's
// library does. Files the emulator is to read are staged in the app's folder
// and put in place by the helper, outside any sandbox. Empty why when ready.
// from_drive: RetroArch reads it on its network drive.
std::string emulator_request(const library::Library &library, const library::Title &title,
                             bool from_drive, std::string *request)
{
    // The one the player chose for it (More, Play with), else its own.
    const library::Player player = player_of(library, title);
    const library::EmulatorApp *app = player.app;
    if (app == nullptr)
        return tr("the emulator for it is not installed (Settings, Emulators: Scan)");
    const std::string &dir = library.state_dir;
    const std::string &launcher = app->title_id;
    std::string rom = player.rom;
    orion::Share share;
    if (from_drive)
    {
        std::string file;
        if (!orion::share_of_url(orion::load_shares(dir), title.remote, &share, &file))
            return tr("its network drive was removed");
        rom = orion::retroarch_smb_url(share, file);
    }
    if (rom.size() > kMaxRequestPath)
        return tr("its path is too long");
    if (app->key == "retroarch")
    {
        // RetroArch, as its own ES-DE does: -L <core> <game>.
        const std::string &core = player.core;
        if (core.empty())
            return trf("no core plays {0}", {system_label(title.system)});
        if (rom.size() > library::kRetroArchArgMax)
            return tr("its path is longer than RetroArch reads");
        // Unique to this start: the helper tells its files from a later start's.
        const std::string token = std::to_string(std::time(nullptr)) + "-" +
                                  std::to_string(sys::monotonic_us() % 1000000);
        const std::string staged_args = dir + "/retroarch-args.txt";
        const std::string staged_test_run = dir + "/retroarch-test-run.txt";
        if (!save::write_quick(staged_args, library::retroarch_args(core, rom, token)).empty())
            return trf("could not write {0}", {staged_args});
        if (!save::write_quick(staged_test_run, "Xiboca " + token + "\n").empty())
            return trf("could not write {0}", {staged_test_run});
        *request = launcher + "\n@install " + staged_args + "\t" + app->root +
                   "/args.txt\n@install " + staged_test_run + "\t" + app->root + "/test-run.txt\n";
        if (from_drive)
        {
            // The server it may read from; its own is put back as it closes.
            const std::string staged_server = dir + "/retroarch-smb.cfg";
            const std::string password =
                orion::read_service_key(dir, orion::share_password_key(share.id));
            if (!save::write_quick(staged_server,
                                   orion::retroarch_smb_config(share, password, token))
                     .empty())
                return trf("could not write {0}", {staged_server});
            *request += "@install " + staged_server + "\t" + app->root + "/config/smb.cfg\n";
        }
    }
    else if (app->key == "porpoise" || app->key == "ecam" || app->key == "psswanstation" ||
             app->key == "eden")
        // These start a game from their command line, as their own home-screen
        // tiles do, and close when it ends, so the app comes back.
        *request = launcher + "\n" + library::porpoise_arguments(launcher, rom, true);
    else if (app->key == "ps5x360")
        *request = launcher + "\n" + library::game_arguments(rom);
    else if (app->key == "ps5sx2")
    {
        // The note PS5SX2's disc helper leaves it, written by the helper:
        // /data/PCSX2 is out of this app's reach.
        const std::string staged_note = dir + "/ps5sx2-launch.txt";
        if (!save::write_quick(staged_note, library::ps5sx2_launch_note(rom)).empty())
            return trf("could not write {0}", {staged_note});
        *request =
            launcher + "\n@install " + staged_note + "\t" + library::kPs5sx2LaunchNote + "\n";
    }
    else
        *request = launcher + "\n"; // opens it; the game is picked there
    *request +=
        "@notify Close " + one_line(title.name) + " from the PS button menu to return to Xiboca\n";
    return "";
}

// The request the helper reads: what to start, then where to come back to
// and where its play time goes. Empty why when it went to the loader.
std::string hand_over(const library::Library &library, const library::Title &title, bool from_drive)
{
    const std::string &dir = library.state_dir;
    if (dir.empty())
        return tr("could not write the launch request");
    std::string request = title.id + "\n";
    if (title.is_rom())
    {
        if (const std::string why = emulator_request(library, title, from_drive, &request);
            !why.empty())
            return why;
    }
    if (!library.self_id.empty())
        request += "@return " + library.self_id + "\n";
    if (!library.self_path.empty())
        request += "@record " + title.id + "\t" + library.self_path + "/play-log.txt\n";
    const std::int64_t sending = sys::monotonic_us();
    if (!save::write_quick(dir + "/launch-request.txt", request).empty())
        return tr("could not write the launch request");
    std::string elf;
    if (!save::read_file(kHelperPath, &elf, 4u << 20) || elf.empty())
        return trf("the launch helper is missing ({0})", {kHelperPath});
    const std::int64_t asked = sys::monotonic_us();
    const int error = sys::send_payload(elf, kLoaderPort);
    // A start that keeps the player waiting says where in launch.txt.
    log_step(dir, title,
             "request " + std::to_string((asked - sending) / 1000) + " ms, loader " +
                 std::to_string((sys::monotonic_us() - asked) / 1000) + " ms");
    if (error == 0)
        return "";
    std::remove((dir + "/launch-request.txt").c_str());
    return trf("the ELF loader did not answer (errno {0})", {std::to_string(error)});
}

// The part of a picture that fills a shape (width / height): its middle
// across, and down from_top of what is left over (0.3: nearer its top,
// where a cover's title usually is).
std::pair<std::uint32_t, gfx::Rect> crop(const Art &art, float shape, float from_top = 0.5f)
{
    if (art.texture == 0)
        return {0u, gfx::kFullUv};
    const float picture = std::max(0.2f, art.aspect);
    gfx::Rect uv = art.uv;
    if (picture > shape)
    {
        const float keep = shape / picture;
        uv.x += uv.w * (1.0f - keep) * 0.5f;
        uv.w *= keep;
    }
    else
    {
        const float keep = picture / shape;
        uv.y += uv.h * (1.0f - keep) * from_top;
        uv.h *= keep;
    }
    return {art.texture, uv};
}

// A picture of the player's choosing, saved beside the covers.
std::string chosen_picture(const app::Context &context, const library::Title &title,
                           const char *folder, bool wanted)
{
    if (!wanted || context.library.state_dir.empty())
        return "";
    const std::string file =
        context.library.state_dir + "/launchbox-art/" + folder + "/" + title.id + ".png";
    struct stat info{};
    return ::stat(file.c_str(), &info) == 0 ? file : std::string();
}

// What the launch scene shows of a title, as ORION's library sets it up.
orion::LaunchGame scene_game(const app::Context &context, const Entry &entry,
                             const library::Title &title)
{
    const Art art = art_of(context, entry);
    const library::CaseShape shape = library::case_shape(title);
    orion::LaunchGame game;
    game.aspect = shape.width / std::max(shape.height, 1.0f);
    std::tie(game.cover, game.cover_uv) = crop(art, game.aspect);
    // A box is card, not plastic: what holds the cartridge inside is grey.
    game.plastic = gfx::Color::rgb(shape.kind == library::CaseKind::box ? 0x4b4e55 : shape.plastic);
    game.medium = orion::medium_of(title.system);
    game.machine = orion::machine_of(title.system);
    game.machine_body = gfx::Color::rgb(orion::machine_colour(title.system));
    const bool disc = game.medium == orion::Medium::disc;
    std::tie(game.print, game.print_uv) =
        crop(art, disc ? 1.0f : orion::LaunchScene::kLabelAspect, 0.3f);
    const library::CaseShape cartridge = library::cartridge_of(title.system);
    if (cartridge.kind == library::CaseKind::cartridge)
    {
        game.cartridge = gfx::Color::rgb(cartridge.plastic);
        game.cartridge_aspect = cartridge.height / std::max(cartridge.width, 1.0f);
    }
    return game;
}

// A game gets the launch scene; apps and programs do not, as in ORION.
bool has_scene(const app::Context &context, const library::Title &title)
{
    return !context.settings.reduced_motion &&
           (title.is_rom() || title.category == library::Category::game);
}

} // namespace

std::string disc_picture(const app::Context &context, const library::Title &title)
{
    if (context.library.state_dir.empty())
        return "";
    return chosen_picture(context, title, launchbox::kDiscFolder,
                          orion::load_prefs(context.library.state_dir).art_discs);
}

std::string cart_picture(const app::Context &context, const library::Title &title)
{
    if (context.library.state_dir.empty())
        return "";
    return chosen_picture(context, title, launchbox::kCartFolder,
                          orion::load_prefs(context.library.state_dir).art_carts);
}

gfx::Rect label_uv(int width, int height)
{
    Art art;
    art.texture = 1;
    art.aspect = height > 0 ? static_cast<float>(width) / static_cast<float>(height) : 1.0f;
    return crop(art, orion::LaunchScene::kLabelAspect).second;
}

bool Launcher::take_question(Entry *entry)
{
    if (!asking_)
        return false;
    asking_ = false;
    *entry = asked_;
    return true;
}

bool Launcher::take_copy(Entry *entry, int *disc)
{
    if (!copying_)
        return false;
    copying_ = false;
    *entry = asked_;
    *disc = copy_disc_;
    return true;
}

bool Launcher::can_stream(const library::Library &library, const library::Title &title,
                          const std::string &remote)
{
    const library::Player player = player_of(library, title);
    orion::Share share;
    std::string file;
    return player.app != nullptr && player.app->key == "retroarch" && !player.core.empty() &&
           !remote.ends_with(".7z") && !remote.ends_with(".7Z") &&
           orion::share_of_url(orion::load_shares(library.state_dir), remote, &share, &file) &&
           orion::retroarch_smb_url(share, file).size() <= library::kRetroArchArgMax;
}

void Launcher::press(app::Context &context, const Entry &entry, app::Feedback &feedback, int disc,
                     bool from_drive)
{
    if (leaving() || playing())
        return;
    const std::vector<library::Title> &titles = context.library.titles;
    if (entry.title_at < 0 || entry.title_at >= static_cast<int>(titles.size()))
    {
        // A tile that opens nothing (an invented game); Settings' tiles
        // open their page before this (looks/settings_screen.hpp).
        feedback.play(audio::Cue::select);
        return;
    }
    library::Title title = titles[static_cast<std::size_t>(entry.title_at)];
    if (title.discs.size() > 1)
    {
        if (disc < 0 || static_cast<std::size_t>(disc) >= title.discs.size())
        {
            asking_ = true;
            asked_ = entry;
            return;
        }
        title.rom = title.discs[static_cast<std::size_t>(disc)].rom;
        title.path = title.discs[static_cast<std::size_t>(disc)].path;
        title.remote = title.discs[static_cast<std::size_t>(disc)].remote;
    }
    if (!from_drive && context.network != nullptr && to_copy(title.remote, title.path))
    {
        copying_ = true;
        copy_disc_ = disc;
        asked_ = entry;
        return;
    }
    const std::string &dir = context.library.state_dir;
    std::string why;
    if (!sys::on_console())
        why = tr("not on a console");
    else if (title.source == library::Source::payload)
    {
        // A program runs beside the app: it goes to the loader as it is.
        std::string elf;
        if (!save::read_file(title.path, &elf, 64u << 20) || elf.empty())
            why = trf("could not read {0}", {title.path});
        else
        {
            log_step(dir, title, "program sent to the ELF loader");
            std::thread([elf = std::move(elf)]() { sys::send_payload(elf, kLoaderPort); }).detach();
            sys::notify(trf("{0} is sent to the ELF loader", {title.name}));
            feedback.play(audio::Cue::launch);
            return;
        }
    }

    if (why.empty())
    {
        const bool scene = has_scene(context, title);
        if (scene)
        {
            scene_.begin(scene_game(context, entry, title));
            want_picture(context, title);
        }
        leave(title, scene ? orion::LaunchScene::kLength : kExitDelay,
              [library = context.library, title, from_drive]()
              {
                  const std::int64_t from = sys::monotonic_us();
                  std::string failed = hand_over(library, title, from_drive);
                  const std::string took =
                      " (" + std::to_string((sys::monotonic_us() - from) / 1000) + " ms)";
                  log_step(library.state_dir, title,
                           failed.empty() ? "sent the helper; closing" + took
                                          : "not started: " + failed + took);
                  return failed;
              });
        feedback.play(audio::Cue::launch);
        return;
    }
    if (!sys::on_console() && has_scene(context, title))
    {
        // Nothing starts off the console; the scene shows, for the pictures.
        scene_.begin(scene_game(context, entry, title));
        want_picture(context, title);
        feedback.play(audio::Cue::launch);
        return;
    }
    log_step(dir, title, "not started: " + why);
    sys::notify(trf("Could not start {0}: {1}", {title.name, why}));
    feedback.play(audio::Cue::error);
}

bool Launcher::look(app::Context &context, const Entry &entry, app::Feedback &feedback)
{
    const std::vector<library::Title> &titles = context.library.titles;
    if (leaving() || playing() || entry.title_at < 0 ||
        entry.title_at >= static_cast<int>(titles.size()))
        return false;
    const library::Title &title = titles[static_cast<std::size_t>(entry.title_at)];
    if (!has_scene(context, title))
    {
        feedback.play(audio::Cue::error);
        return false;
    }
    scene_.open(scene_game(context, entry, title));
    want_picture(context, title);
    feedback.play(audio::Cue::toggle);
    return true;
}

void Launcher::want_picture(const app::Context &context, const library::Title &title)
{
    cartridge_ = orion::medium_of(title.system) != orion::Medium::disc;
    picture_ = cartridge_ ? cart_picture(context, title) : disc_picture(context, title);
}

void Launcher::leave(const library::Title &title, float after,
                     std::function<std::string()> hand_over)
{
    exit_in_ = after;
    leaving_for_ = title.name;
    why_.clear();
    handed_ = false;
    const auto work = [this, hand_over = std::move(hand_over)]()
    {
        why_ = hand_over();
        handed_ = true;
    };
    if (!handing_.start(work))
        work();
}

void Launcher::update(app::Context &context, float dt)
{
    context.starting = leaving();
    if (leaving() && handed_.load())
    {
        handing_.join();
        if (!why_.empty())
        {
            sys::notify(trf("Could not start {0}: {1}", {leaving_for_, why_}));
            exit_in_ = 0.0f;
            scene_ = {};
        }
    }
    // Still handing over: the scene waits on its last, dark picture.
    else if (leaving() && exit_in_ - dt <= 0.05f)
        return;
    scene_.update(dt);
    if (!picture_.empty())
    {
        if (!scene_.running())
        {
            picture_.clear();
            context.disc_wanted.clear();
        }
        else
        {
            context.disc_wanted = picture_;
            const library::Library &library = context.library;
            if (library.disc_file == picture_ && library.disc_texture != 0)
            {
                if (cartridge_)
                    scene_.set_print(library.disc_texture,
                                     label_uv(library.disc_width, library.disc_height));
                else
                    scene_.set_disc_art(library.disc_texture);
            }
        }
    }
    if (exit_in_ <= 0.0f)
        return;
    exit_in_ -= dt;
    if (exit_in_ <= 0.0f)
    {
        exit_in_ = 0.0f;
        context.exit_requested = true;
    }
}

void Launcher::draw(gfx::DrawList &list) const
{
    scene_.draw(list);
}

} // namespace hui::looks
