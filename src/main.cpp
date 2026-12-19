// ORION Media Center - Application entry point.
// Copyright (C) 2026 BlackBearReloaded
// Copyright (C) 2026 mfrafael
// SPDX-License-Identifier: GPL-3.0-or-later
//
// Opens the display, controller and audio, then runs the shell every frame:
// read input, update, play the sounds it asked for, draw, present. Lifecycle
// markers and frame pacing are logged for hardware runs.

#include "app/shell.hpp"
#include "core/i18n.hpp"
#include "looks/languages.hpp"
#include "app/tour.hpp"
#include "audio/cues.hpp"
#include "audio/mixer.hpp"
#include "audio/music.hpp"
#include "audio/title_music.hpp"
#include "core/frame_stats.hpp"
#include "core/input.hpp"
#include "core/save_file.hpp"
#include "core/settings.hpp"
#include "core/stack_thread.hpp"
#include "core/tween.hpp"
#include "core/version.hpp"
#include "gfx/canvas.hpp"
#include "gfx/renderer.hpp"
#include "library/emulators.hpp"
#include "library/icon.hpp"
#include "library/library.hpp"
#include "library/folder_watch.hpp"
#include "library/picture_decoder.hpp"
#include "orion/prefs.hpp"
#include "orion/registered_titles.hpp"
#include "orion/romm.hpp"
#include "looks/metadata_sources.hpp"
#include "orion/key_page.hpp"
#include "orion/steamgriddb.hpp"
#include "looks/network.hpp"
#include "orion/shares.hpp"
#include "looks/art_cleanup.hpp"
#include "looks/boot_preview.hpp"
#include "looks/boot_screen.hpp"
#include "looks/cover_fetcher.hpp"
#include "looks/grid_fetcher.hpp"
#include "looks/gallery.hpp"
#include "xui/painter.hpp"
#include "looks/settings_screen.hpp"
#include "looks/launchbox.hpp"
#include "looks/more.hpp"
#include "looks/nxe_panels.hpp"
#include "looks/order.hpp"
#include "platform/ps5/audio_out.hpp"
#include "platform/ps5/display_egl.hpp"
#include "platform/ps5/pad.hpp"
#include "platform/ps5/smb.hpp"
#include "platform/ps5/system.hpp"

#include <csignal>
#include "ui/fonts.hpp"

#include <cstring>
#include <GL/glcorearb.h>
#include <arpa/inet.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <unistd.h>

#include <cstddef>
#include <atomic>
#include <ctime>
#include <algorithm>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <unordered_set>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <utility>
#include <thread>
#include <vector>

extern "C" void hui_heap_stats(std::size_t *live_bytes, std::size_t *peak_bytes,
                               std::size_t *blocks, std::size_t *failures);

namespace
{

constexpr const char *kAssets = "/app0/assets";
// Settings live in the title's own save area.
constexpr const char *kDataRoot = "/download0/hui";
// Development output (the tour's pictures and report, the log). A title's
// sandbox has no /data, so it lives in the title's own storage. While the
// title runs, a PC can *read* the folder over FTP as
// /mnt/sandbox/<TITLE_ID>_000/download0/hui/dev, but cannot write there.
constexpr const char *kDevRoot = "/download0/hui/dev";
// Requests therefore come in through the install folder, which a PC can
// write: /data/homebrew/<TITLE_ID>/dev/request.txt is /app0/dev/request.txt
// here. One line: "tour <design id|all> <token>" or "quit - <token>". A request is honoured once
// per token (the last one is remembered in kDevRoot).
constexpr const char *kRequestPath = "/app0/dev/request.txt";
// The same request in Xiboca's folder (tools/console-check.py): writing there
// leaves the install folder alone, which the console registers again after
// every change.
constexpr const char *kStateRequestPath = "/data/xiboca/dev-request.txt";
// How long a finished tour stays up so the PC can copy its evidence (the
// storage is unmounted when the title closes) before the app closes itself.
constexpr double kCollectSeconds = 240.0;
// Quarter of a quarter: the title's storage is small and a tour takes
// hundreds of pictures. Enough to compare layout and colour with the PC's.
constexpr int kCaptureWidth = 480;
constexpr int kCaptureHeight = 270;

void log_heap(std::uint64_t frames, const hui::gfx::GlBatch &batch)
{
    std::size_t live = 0;
    std::size_t peak = 0;
    std::size_t blocks = 0;
    std::size_t failures = 0;
    hui_heap_stats(&live, &peak, &blocks, &failures);
    hui::sys::log("[HUI] heap frames=%llu live=%zu peak=%zu blocks=%zu failures=%zu",
                  static_cast<unsigned long long>(frames), live, peak, blocks, failures);
    hui::sys::log("[HUI] textures=%zu bytes=%zu graphics-free=%zu", batch.texture_count(),
                  batch.texture_bytes(), hui::sys::free_graphics_memory());
}

// Opens at *resolution (an index into Settings::kResolutions), falling back
// to 1080p; *resolution reports the mode that opened.
bool open_display(hui::ps5::Display &display, int *resolution)
{
    using hui::Settings;
    const Settings::Resolution &mode = Settings::kResolutions[*resolution];
    if (display.open(mode.width, mode.height))
    {
        hui::sys::log("[HUI] display mode %s %dx%d", mode.label, display.width(), display.height());
        return true;
    }
    if (*resolution == 0)
        return false;
    hui::sys::log("[HUI] display mode %s failed, using 1080p", mode.label);
    *resolution = 0;
    return display.open(Settings::kResolutions[0].width, Settings::kResolutions[0].height);
}

bool load_font(hui::gfx::Renderer &renderer, const char *name, hui::gfx::Font *font,
               hui::ui::FontRef *ref)
{
    std::string data;
    const std::string path = std::string(kAssets) + "/fonts/" + name;
    if (!hui::save::read_file(path, &data) || !font->load(data))
    {
        hui::sys::log("[HUI] font %s failed: %s", name, font->error().c_str());
        return false;
    }
    ref->font = font;
    ref->texture = renderer.batch().create_font_texture(*font);
    return true;
}

// The frame as drawn, bottom row first, as a 24-bit BMP (tour pictures).
bool save_picture(const std::string &path, int width, int height)
{
    std::vector<unsigned char> pixels(static_cast<std::size_t>(width) * height * 4);
    glReadPixels(0, 0, width, height, GL_RGBA, GL_UNSIGNED_BYTE, pixels.data());
    const std::uint32_t row = (static_cast<std::uint32_t>(width) * 3 + 3) & ~3u;
    const std::uint32_t size = 54 + row * static_cast<std::uint32_t>(height);
    unsigned char header[54] = {'B', 'M'};
    const auto put = [&](int at, std::uint32_t value)
    {
        for (int i = 0; i < 4; ++i)
            header[at + i] = static_cast<unsigned char>(value >> (8 * i));
    };
    put(2, size);
    put(10, 54);
    put(14, 40);
    put(18, static_cast<std::uint32_t>(width));
    put(22, static_cast<std::uint32_t>(height));
    header[26] = 1;
    header[28] = 24;
    put(34, size - 54);
    std::FILE *file = std::fopen(path.c_str(), "wb");
    if (file == nullptr)
        return false;
    bool ok = std::fwrite(header, 1, sizeof(header), file) == sizeof(header);
    std::vector<unsigned char> line(row);
    for (int y = 0; ok && y < height; ++y)
    {
        const unsigned char *in = pixels.data() + static_cast<std::size_t>(y) * width * 4;
        for (int x = 0; x < width; ++x)
        {
            line[static_cast<std::size_t>(x) * 3 + 0] = in[x * 4 + 2];
            line[static_cast<std::size_t>(x) * 3 + 1] = in[x * 4 + 1];
            line[static_cast<std::size_t>(x) * 3 + 2] = in[x * 4 + 0];
        }
        ok = std::fwrite(line.data(), 1, line.size(), file) == line.size();
    }
    return std::fclose(file) == 0 && ok;
}

// How far start-up got, in /data/xiboca/boot.txt: klog is gone after a crash
// that takes the console down, this file is not. Each step is flushed to
// the disk before the next begins.
void boot_step(const char *step)
{
    static const std::int64_t start = hui::sys::monotonic_us();
    static bool first = true;
    hui::save::ensure_directory("/data/xiboca");
    std::FILE *file = std::fopen("/data/xiboca/boot.txt", first ? "w" : "a");
    first = false;
    if (file == nullptr)
        return;
    std::fprintf(file, "%lld ms  %s\n",
                 static_cast<long long>((hui::sys::monotonic_us() - start) / 1000), step);
    std::fflush(file);
    ::fsync(fileno(file));
    std::fclose(file);
}

// Started again by the launch helper as a game closed (looks/launch.hpp):
// the boot video is for opening the app, not for every way back to it. The
// helper writes "<start> <end> <id>" to play-log.txt in the app's folder
// (/app0 here) as the game closes and starts the app a moment later.
bool back_from_a_game()
{
    std::string log;
    if (!hui::save::read_file("/app0/play-log.txt", &log, 1u << 20))
        return false;
    while (!log.empty() && (log.back() == '\n' || log.back() == '\r'))
        log.pop_back();
    const std::size_t line = log.rfind('\n');
    long long started = 0;
    long long ended = 0;
    if (std::sscanf(log.c_str() + (line == std::string::npos ? 0 : line + 1), "%lld %lld", &started,
                    &ended) != 2)
        return false;
    const long long since = static_cast<long long>(std::time(nullptr)) - ended;
    return since >= 0 && since <= 60;
}

// What the looks' orders need from the system (looks/order.hpp): when each
// title was installed, its size, when it was last played. The system keeps
// them in a database the app's sandbox cannot open; payload/playtime reads
// it into the app's folder, sent to the ELF loader a few seconds in (the
// loader may just be starting after an autoboot, so twice more, ten
// seconds apart).
constexpr const char *kFactsReader = "/app0/assets/payloads/orion-playtime.elf";
constexpr float kFactsAfter = 5.0f;
// How often the games' folders are looked at (library/folder_watch.hpp).
constexpr int kGamesWatchMs = 30'000;

void send_facts_reader()
{
    std::string elf;
    if (!hui::save::read_file(kFactsReader, &elf, 8u << 20) || elf.empty())
        return;
    std::thread(
        [elf = std::move(elf)]()
        {
            for (int attempt = 0; attempt < 3; ++attempt)
            {
                if (attempt > 0)
                    std::this_thread::sleep_for(std::chrono::seconds(10));
                const int failed = hui::sys::send_payload(elf, 9021);
                if (failed == 0)
                    return;
                hui::sys::log("[HUI] facts reader: no ELF loader (errno %d), try %d", failed,
                              attempt + 1);
            }
        })
        .detach();
}

// The newest change among the reader's files: they were written again.
std::int64_t facts_stamp(const std::string &state_dir)
{
    std::int64_t newest = 0;
    for (const char *name : {"/installed.txt", "/sizes.txt", "/system-playtime.txt"})
    {
        struct stat info = {};
        if (::stat((state_dir + name).c_str(), &info) == 0)
            newest = std::max<std::int64_t>(newest, info.st_mtime);
    }
    return newest;
}

// The player's own pictures, then the sources' (looks/cover_fetcher.hpp,
// looks/grid_fetcher.hpp), over each title's own picture.
std::vector<std::string> apply_art(hui::library::Library &titles)
{
    // And a MAME set's game name, which the fetcher keeps beside its cover,
    // unless the player keeps the set names (Settings, Metadata; a name
    // given already stays until the app starts again).
    const hui::orion::LibraryPrefs prefs = hui::orion::load_prefs(titles.state_dir);
    hui::looks::launchbox::apply_known(titles, prefs.mame_names);
    // A game of a system shown square takes its Square picture first; the
    // sources in the player's order (Settings, Metadata).
    std::vector<std::string> changed = hui::library::apply_custom_art(
        titles,
        [&](const hui::library::Title &title)
        {
            const std::string system = hui::looks::shape_system(title);
            const bool square = !system.empty() && prefs.square_system(system);
            return hui::looks::art_folders(titles.state_dir, prefs, square, title.is_rom());
        });
    // Blades' card and list show a square picture where a source has one.
    hui::looks::attach_square_pictures(titles, prefs);
    return changed;
}

} // namespace

int main()
{
    using namespace hui;
    // A write to a socket whose other end has gone (the ELF loader, the FTP
    // server, ShadowMountPlus, a download) is an error to handle, not the end
    // of Xiboca: by default it raises SIGPIPE, which the system reports as the
    // app crashing.
    std::signal(SIGPIPE, SIG_IGN);
    boot_step("entry");
    sys::log("[HUI] entry");
    sys::log("[HUI] storage dir=%d", save::ensure_directory(kDataRoot) ? 1 : 0);

    // Where a player pastes keys for other services (orion/steamgriddb.hpp):
    // there from the start, so it can be edited over FTP.
    if (std::string keys; !save::read_file("/data/xiboca/keys.txt", &keys, 64u << 10))
        save::write_atomic("/data/xiboca/keys.txt",
                           "# Xiboca's keys for other services, one a line. Paste a key after\n"
                           "# the = and take the # away, then open Xiboca again.\n"
                           "# steamgriddb = \n");

    // The display opens at the saved resolution (1080p if that fails).
    const Settings saved = app::Shell::load_settings(kDataRoot);
    // The languages that come with the app, then the player's own files.
    // Before any list is made: its names are kept in the language chosen.
    save::ensure_directory("/data/xiboca/languages");
    std::vector<looks::Language> languages =
        looks::find_languages({std::string(kAssets) + "/languages", "/data/xiboca/languages"});
    looks::speak(languages, saved.language);
    sys::log("[HUI] languages=%zu, speaking %s", languages.size(), saved.language.c_str());
    int resolution = ps5::Display::supports_display_modes() ? saved.resolution : 0;
    ps5::Display display;
    if (!open_display(display, &resolution))
    {
        sys::log("[HUI] fatal: display open failed");
        sys::park();
    }

    boot_step("display open");
    gfx::Renderer renderer;
    gfx::Font regular;
    gfx::Font semibold;
    gfx::Font dashboard;
    gfx::Font segoe;
    gfx::Font segoe_semibold;
    ui::Fonts fonts;
    if (!renderer.init() ||
        !load_font(renderer, "inter-regular.huifont", &regular, &fonts.regular) ||
        !load_font(renderer, "inter-semibold.huifont", &semibold, &fonts.semibold) ||
        !load_font(renderer, "mc360.huifont", &dashboard, &fonts.dashboard) ||
        !load_font(renderer, "selawik-regular.huifont", &segoe, &fonts.segoe) ||
        !load_font(renderer, "selawik-semibold.huifont", &segoe_semibold, &fonts.segoe_semibold))
    {
        sys::log("[HUI] fatal: renderer init failed");
        sys::park();
    }
    boot_step("renderer and fonts");
    // A letter the dashboards' faces do not have (a title's name may be in
    // any alphabet) comes from the standard one.
    for (gfx::Font *face : {&dashboard, &segoe, &segoe_semibold})
        face->add_fallback(&regular, fonts.regular.texture);
    const std::int64_t art_start = hui::sys::monotonic_us();
    // The looks draw the dashboards' own pictures (src/looks/gallery.hpp).
    looks::load_gallery(renderer.batch(), kAssets);
    xui::load_dashboard(kAssets);          // Blades's scenes; without them it draws plain bands
    looks::nxe_panels::load_skin(kAssets); // NXE's focus bar; without it a plain green one
    sys::log("[HUI] the looks' pictures in %lld ms",
             static_cast<long long>((sys::monotonic_us() - art_start) / 1000));

    // The installed titles, as ShadowMountPlus sees them. /data is visible
    // here only because ShadowMountPlus mounts it into the titles it launches.
    boot_step("look pictures");
    library::Library titles;
    // The emulators' games: at start-up, and again when their folders change
    // or an emulator joins. The prefs hold the player's folders.
    const auto scan_emulators = [](library::Library &titles, bool starting)
    {
        const orion::LibraryPrefs prefs = orion::load_prefs(titles.state_dir);
        // The games on the player's network drives, as the last scan found
        // them (orion/shares.hpp), then RomM's, as the last sync listed them
        // (orion/romm.hpp). The drives first: the library lists only so many.
        std::vector<library::RemoteGame> remote;
        const std::vector<orion::Share> shares = orion::load_shares(titles.state_dir);
        std::string found;
        if (!shares.empty() &&
            save::read_file(titles.state_dir + "/share-games.tsv", &found, 32u << 20))
            remote =
                orion::share_remote_games(orion::read_share_files(found), shares, titles.state_dir);
        std::string catalogue;
        const std::string base =
            orion::romm_base(orion::read_service_key(titles.state_dir, orion::kRommUrl));
        if (!base.empty() && prefs.romm_show != "off" &&
            save::read_file(titles.state_dir + "/romm-games.tsv", &catalogue, 32u << 20))
        {
            std::vector<library::RemoteGame> romm = orion::romm_remote_games(
                orion::read_romm_catalogue(catalogue), base, titles.state_dir);
            remote.insert(remote.end(), std::make_move_iterator(romm.begin()),
                          std::make_move_iterator(romm.end()));
        }
        // Games downloaded from RomM are the console's own, found where they
        // landed: RomM's list (capped, see add_remote_games) may not name them.
        std::vector<library::GameFolder> folders = orion::game_folders(prefs);
        folders.push_back({orion::romm_folder(titles.state_dir) + "/games", "", ""});
        // And the network drives' games copied to the console already.
        for (const orion::Share &share : shares)
            folders.push_back({titles.state_dir + "/shares/" + share.id, "", ""});
        const int games = library::add_emulator_games(
            titles, folders, orion::art_folder(titles.state_dir), prefs.every_version,
            starting ? boot_step : std::function<void(const char *)>(), remote, true);
        // RomM covers an older Xiboca fetched for every game: the ones no
        // title shows (its emulator has art, or it is not listed) go.
        if (!remote.empty())
        {
            std::unordered_set<std::string> shown;
            for (const library::Title &title : titles.titles)
                shown.insert(title.icon);
            const std::string covers = orion::romm_folder(titles.state_dir) + "/covers";
            for (const save::DirectoryEntry &entry : save::list_directory(covers))
            {
                const std::string path = covers + "/" + entry.name;
                if (!entry.directory && shown.count(path) == 0)
                    std::remove(path.c_str());
            }
        }
        return games;
    };
    // The library is read on a thread of its own while the start screen
    // (looks/boot_screen.hpp) moves in place of the console's still picture;
    // what needs OpenGL (the icons' textures) waits for the thread.
    std::int64_t scan_start = 0;
    std::vector<std::string> report;
    std::string sandbox; // how this sandbox sees /data, for scan.txt
    std::atomic<bool> library_read{false};
    // What else the reader makes ready behind the start screen: the pictures
    // decoded (uploaded here, a few per frame) and the screen itself, which
    // took a second of a still picture between the two.
    library::DecodedPictures decoded;
    int icons = 0;
    std::unique_ptr<app::Shell> built;
    // The start screen outlives the reading: it fades out over the library.
    std::optional<looks::BootScreen> start;
    float start_fade = 1.0f;
    // The reader keeps off the core the frames are drawn on (sys::thread_cores
    // says why); it starts once the first frame is up.
    const std::uint64_t all_cores = sys::thread_cores();
    const std::uint64_t draw_core = all_cores & (~all_cores + 1); // the lowest
    StackThread reader;
    const auto read_library = [&]()
    {
        if ((all_cores & ~draw_core) != 0)
            sys::set_thread_cores(all_cores & ~draw_core);
        library::ScanOptions scan = library::console_defaults();
        {
            // Where the player told ShadowMountPlus to look, so that what it
            // mounts from there is listed too.
            std::string config;
            std::string manual;
            save::read_file("/data/shadowmount/config.ini", &config, 256u << 10);
            save::read_file("/data/shadowmount/manual.lst", &manual, 256u << 10);
            library::follow_shadowmount(&scan, config, manual);
        }
        std::string param;
        library::Title self;
        const bool known = save::read_file("/app0/sce_sys/param.json", &param) &&
                           library::read_param_json(param, &self);
        scan.report = &report;
        scan_start = hui::sys::monotonic_us();
        titles.titles = library::scan(scan);
        boot_step("titles scanned");
        // Xiboca is found like any title, so its folder is known, then left
        // out of what it lists.
        if (known)
        {
            const auto own = std::find_if(titles.titles.begin(), titles.titles.end(),
                                          [&](const library::Title &t) { return t.id == self.id; });
            if (own != titles.titles.end())
            {
                titles.self_path = own->path;
                titles.titles.erase(own);
            }
        }
        titles.scanned = true;
        titles.state_dir = "/data/xiboca";
        titles.self_id = known ? self.id : std::string();
        // What the system has registered beyond the homebrew folders, as the
        // last run found it (orion/registered_titles.hpp refreshes it).
        {
            std::string cache;
            if (save::read_file(titles.state_dir + "/registered.tsv", &cache, 4u << 20))
                library::merge_registered(titles, cache, titles.state_dir + "/icons",
                                          titles.self_id);
        }
        // ELF programs the player keeps for the loader (library::scan_payloads).
        for (library::Title &program :
             library::scan_payloads({titles.state_dir + "/payloads", "/data/payloads"}))
            titles.titles.push_back(std::move(program));
        titles.offer_setup = true;
        library::prefer_saved_icons(titles, titles.state_dir + "/icons");
        looks::clear_copies(titles.state_dir); // no game runs while this app does
        scan_emulators(titles, true);
        library::apply_names(titles, orion::load_prefs(titles.state_dir).title_names);
        apply_art(titles);
        // How this sandbox sees /data: a separate device for /data/homebrew
        // means a mount on top of /data that this view does not show.
        {
            save::ListingStats stats;
            const std::vector<save::DirectoryEntry> top = save::list_directory("/data", &stats);
            std::string names;
            for (const save::DirectoryEntry &entry : top)
                names += " " + entry.name + (entry.directory ? "/" : "");
            struct stat data_info = {};
            struct stat homebrew_info = {};
            const int data_rc = ::stat("/data", &data_info);
            const int homebrew_rc = ::stat("/data/homebrew", &homebrew_info);
            char line[192];
            std::snprintf(line, sizeof(line),
                          "/data: %zu entries (open errno %d); stat /data rc=%d dev=%llu; "
                          "/data/homebrew rc=%d dev=%llu mode=%o",
                          top.size(), stats.open_error, data_rc,
                          static_cast<unsigned long long>(data_info.st_dev), homebrew_rc,
                          static_cast<unsigned long long>(homebrew_info.st_dev),
                          static_cast<unsigned>(homebrew_info.st_mode));
            sandbox = std::string(line) + "\n/data names:" + names + "\n";
            sys::log("[HUI] library %s", line);
        }
        library::decode_pictures(titles, &decoded);
        boot_step("pictures decoded");
        // What the first frames would stall on, done here instead: the screen's
        // first updates, which lay the whole library out.
        built = std::make_unique<app::Shell>(fonts, titles, kDataRoot, app::concept_registry());
        boot_step("screen built");
        for (int i = 0; i < 3; ++i)
            built->update(InputFrame{}, 1.0f / 60.0f);
        boot_step("screen warmed");
        library_read = true;
    };
    {
        // Back from a game: no video, as with reduced motion (black until
        // the library is read, then it fades in).
        const bool returning = back_from_a_game();
        if (returning)
            boot_step("back from a game: no boot video");
        // The player can turn the video off (Settings, System).
        start.emplace(saved.reduced_motion || returning || !saved.boot_video,
                      looks::boot_folder(kAssets, saved));
        // The video's sound starts with its first frame, long before the
        // app's own audio output opens: a port of its own, closed after.
        audio::Mixer boot_mixer;
        ps5::AudioOut boot_out;
        bool boot_sound = false;
        // Only the drawing thread on its core while the screen shows.
        const bool pinned = draw_core != all_cores && sys::set_thread_cores(draw_core);
        const std::int64_t shown_from = hui::sys::monotonic_us();
        std::int64_t last = shown_from;
        bool first = true;
        bool reading = false; // the reader has started (or run here)
        int frames = 0;
        int slow = 0; // frames over 25 ms, a missed vsync or worse
        // Where the frames' time goes: the video's update, drawing, the swap.
        std::int64_t update_us = 0;
        std::int64_t draw_us = 0;
        std::int64_t swap_us = 0;
        std::int64_t worst = 0;
        gfx::DrawList list;
        // Until the library is read and the mark is whole (a half-drawn ring
        // cut short looks like a fault).
        std::size_t pending = 1; // pictures still to upload (unknown until read)
        while (!(library_read.load() && start->settled() && pending == 0))
        {
            if (library_read.load())
            {
                const std::size_t before = decoded.icons.size();
                pending = library::upload_decoded(titles, &decoded, renderer.batch(), 3);
                icons += static_cast<int>(before - decoded.icons.size());
            }
            const std::int64_t now = hui::sys::monotonic_us();
            if (!first)
            {
                ++frames;
                worst = std::max(worst, now - last);
                if (now - last > 25000)
                    ++slow;
            }
            start->update(static_cast<float>(now - last) / 1e6f, renderer.batch());
            const std::int64_t updated = hui::sys::monotonic_us();
            update_us += updated - now;
            last = now;
            list.clear();
            start->draw(list);
            renderer.begin();
            renderer.draw(list);
            glBindFramebuffer(GL_FRAMEBUFFER, 0);
            glClearColor(0.0f, 0.0f, 0.0f, 1.0f);
            glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT | GL_STENCIL_BUFFER_BIT);
            renderer.present(0, display.width(), display.height());
            const std::int64_t drawn = hui::sys::monotonic_us();
            draw_us += drawn - updated;
            const bool swapped = display.swap();
            swap_us += sys::monotonic_us() - drawn;
            if (!swapped)
            {
                sys::log("[HUI] start screen: swap failed");
                break;
            }
            if (std::exchange(first, false))
            {
                boot_step("start screen shown");
                if (start->sound() != nullptr && boot_out.start(boot_mixer))
                {
                    boot_sound = true;
                    boot_mixer.set_bus_gain(audio::Bus::sfx, Settings::gain(saved.sfx_volume));
                    boot_mixer.play_clip(start->sound(), audio::PlayParams{});
                }
                sys::log("[HUI] start screen splash_hidden=%d", sys::hide_splash_screen() ? 1 : 0);
                // The deep library code wants more stack than a console
                // thread's own (core/stack_thread.hpp).
                reading = true;
                if (!reader.start(read_library, 4u << 20))
                    read_library();
            }
        }
        if (boot_sound)
            boot_out.stop();
        {
            char video[256];
            std::snprintf(
                video, sizeof(video),
                "boot video: %d of %d frames shown, %d late, upload %lld ms in all "
                "(worst %lld ms, %s%s), %u cores; update %lld, draw %lld, swap %lld ms",
                start->frames_shown(), start->frame_count(), start->late(),
                static_cast<long long>(start->upload_us() / 1000),
                static_cast<long long>(start->upload_worst_us() / 1000),
                start->streaming() ? "through a buffer" : "texture uploads: ",
                start->streaming() ? "" : start->stream_failure(),
                std::thread::hardware_concurrency(), static_cast<long long>(update_us / 1000),
                static_cast<long long>(draw_us / 1000), static_cast<long long>(swap_us / 1000));
            boot_step(video);
        }
        if (!reading)
            read_library(); // no frame was shown: read it here all the same
        reader.join();
        const std::size_t before = decoded.icons.size();
        library::upload_decoded(titles, &decoded, renderer.batch(), 1 << 20);
        icons += static_cast<int>(before - decoded.icons.size());
        if (pinned)
            sys::set_thread_cores(all_cores);
        char line[160];
        std::snprintf(line, sizeof(line),
                      "start screen: %d frames in %lld ms, %d over 25 ms, worst %lld ms, cores "
                      "%llx, drawn on %llx",
                      frames, static_cast<long long>((last - shown_from) / 1000), slow,
                      static_cast<long long>(worst / 1000),
                      static_cast<unsigned long long>(all_cores),
                      static_cast<unsigned long long>(draw_core));
        boot_step(line);
        sys::log("[HUI] %s", line);
    }
    {
        char summary[128];
        std::snprintf(summary, sizeof(summary), "titles=%zu icons=%d in %lld ms",
                      titles.titles.size(), icons,
                      static_cast<long long>((sys::monotonic_us() - scan_start) / 1000));
        sys::log("[HUI] library %s", summary);
        // The same report where a PC can read it over FTP after the app has
        // closed (klog is gone by then): /data/xiboca/scan.txt.
        std::string text = std::string(summary) + "\n";
        for (const std::string &line : report)
        {
            sys::log("[HUI] library %s", line.c_str());
            text += line + "\n";
        }
        text += sandbox;
        if (save::ensure_directory("/data/xiboca"))
            save::write_atomic("/data/xiboca/scan.txt", text);
    }

    boot_step("library scanned");
    ps5::Pad pad;
    pad.open();
    InputTracker tracker;
    audio::Mixer mixer;
    // The music stream attaches to the mixer before the audio thread starts.
    audio::MusicPlayer music;
    // The player's own songs, in /data/xiboca/music (48 kHz .ogg),
    // a folder made here so it is there to copy songs into over FTP.
    save::ensure_directory("/data/xiboca/music");
    // And the folders a player fills over FTP: pictures and music per title.
    save::ensure_directory("/data/xiboca/custom-art");
    save::ensure_directory("/data/xiboca/payloads"); // the player's ELF programs
    // Only the player's own songs: no Xbox 360 dashboard played music behind
    // it, so Xiboca's three songs (assets/audio/music) are left out (owner).
    const int tracks = music.init(mixer, std::vector<std::string>{"/data/xiboca/music"},
                                  static_cast<std::uint64_t>(sys::monotonic_us()));
    sys::log("[HUI] music songs=%d", tracks);
    // A focused title's own song, on the second music deck over the playlist.
    audio::TitleMusic title_music;
    title_music.init(mixer, music);
    // Apart from the Music volume: 10 is twice the measured loudness, each
    // step the same curve as the other volumes.
    const auto title_scale = [](int volume) { return 2.0f * Settings::gain(volume); };

    ps5::AudioOut audio_out;
    audio_out.start(mixer);
    audio::SoundBank sounds;
    const auto bank = sounds.load(std::string(kAssets) + "/audio/sfx");
    sys::log("[HUI] sounds files=%d rejected=%d", bank.files, bank.rejected);
    for (const std::string &error : bank.errors)
        sys::log("[HUI] sound rejected %s", error.c_str());

    boot_step("audio");
    app::Shell &shell = *built;
    const std::string version = read_content_version("/app0/sce_sys/param.json");
    shell.set_version(version);
    shell.set_languages(std::move(languages));
    sys::log("[HUI] version %s designs=%zu", version.empty() ? "unknown" : version.c_str(),
             shell.concept_count());

    // A tour request turns this launch into an unattended validation run:
    // every design is shown with scripted input, pictures and a report are
    // written to kDevRoot, and the app closes itself a while later.
    std::unique_ptr<app::Tour> tour;
    save::ensure_directory(kDevRoot);
    const std::string handled_path = std::string(kDevRoot) + "/handled.txt";
    const std::string report_path = std::string(kDevRoot) + "/tour/report.txt";
    bool quit_requested = false;
    const auto start_tour = [&](const std::string &design)
    {
        save::ensure_directory(std::string(kDevRoot) + "/tour");
        std::remove(report_path.c_str()); // a new report must not be taken for an old one
        tour = std::make_unique<app::Tour>(shell, design == "all" ? std::string() : design);
    };
    const auto poll_request = [&]()
    {
        for (const char *path : {kRequestPath, kStateRequestPath})
        {
            std::string request;
            if (!save::read_file(path, &request, 256))
                continue;
            char verb[16] = {};
            char argument[64] = {};
            char token[64] = {};
            if (std::sscanf(request.c_str(), "%15s %63s %63s", verb, argument, token) != 3)
                continue;
            std::string handled;
            save::read_file(handled_path, &handled, 128);
            if (handled == token)
                continue; // this request was honoured by an earlier launch (or frame)
            save::write_atomic(handled_path, token);
            if (std::strcmp(verb, "quit") == 0)
            {
                quit_requested = true;
            }
            else if (std::strcmp(verb, "tour") == 0 && !tour)
            {
                start_tour(argument);
                sys::log("[HUI] tour requested: %s token=%s", argument, token);
            }
        }
    };
    poll_request();
    looks::BootPreview preview; // the boot video, small, in Settings
    double collect_wait = -1.0; // seconds a finished tour has waited to be collected

    std::int64_t previous = hui::sys::monotonic_us();
    std::uint64_t frames = 0;
    FrameStats stats;
    // The FPS readout averages over half a second so the number is readable.
    double fps_seconds = 0.0;
    int fps_frames = 0;
    PadSample samples[64];
    gfx::Canvas capture;
    std::int64_t last_frame_start = hui::sys::monotonic_us();
    std::vector<std::string> icon_queue; // box art wanted on screen, not loaded yet
    // Covers are read and decoded on a thread of their own: a frame only
    // uploads what is ready.
    library::PictureDecoder decoder(true);
    bool emulators_joined = false; // an emulator joined with the registered titles
    // Games copied to the console or deleted while the app is open. What
    // runs beside the frames keeps off the core they are drawn on.
    const auto leave_draw_core = [all_cores, draw_core]
    {
        if ((all_cores & ~draw_core) != 0)
            sys::set_thread_cores(all_cores & ~draw_core);
    };
    // Where they are: the emulators' own folders and the player's; not the
    // network drives, which are slow to ask.
    const auto game_roots = [&titles]
    {
        std::vector<std::string> folders;
        for (const library::EmulatorApp &app : titles.emulator.apps)
            folders.insert(folders.end(), app.folders.begin(), app.folders.end());
        for (const library::GameFolder &folder :
             orion::game_folders(orion::load_prefs(titles.state_dir)))
            folders.push_back(folder.path);
        return folders;
    };
    library::Library scan_copy;
    std::atomic<bool> scanned{false};
    bool scan_wanted = false;
    StackThread scanner;
    library::Library art_copy; // the pictures, looked for beside the frames
    std::vector<std::string> art_changed;
    std::atomic<bool> art_read{false};
    bool art_wanted = false;
    StackThread art_reader;
    std::vector<std::string> watched = game_roots();
    library::FolderWatcher games_watch;
    games_watch.start(watched, kGamesWatchMs, leave_draw_core);
    // The system's installed titles (PS5 and PS4 packages, images mounted
    // from anywhere): the app reads them once at start-up, on a thread
    // of its own, and merges them when it ends (orion/registered_titles.hpp).
    orion::RegisteredTitles registered;
    registered.start(titles.state_dir, orion::ftp_port_of(titles.state_dir, 2121));
    // Box art from LaunchBox for the games, on a thread of its own: run
    // again whenever the games the looks want covers for change.
    looks::CoverFetcher covers;
    float facts_clock = 0.0f;
    bool facts_sent = false;
    int facts_generation = -1;   // the library's when the facts were put on it
    std::int64_t facts_seen = 0; // the reader's files' newest time then
    int covers_generation = -1;
    std::string covers_wanted;
    // What the player asked LaunchBox for (Settings, Metadata), read again
    // when they change it.
    const auto fetch_choices = [&titles](bool *on)
    {
        const orion::LibraryPrefs prefs = orion::load_prefs(titles.state_dir);
        *on = prefs.auto_art;
        looks::launchbox::FetchChoices choices;
        choices.discs = prefs.art_discs;
        choices.carts = prefs.art_carts;
        choices.square = prefs.art_square;
        return choices;
    };
    bool launchbox_on = true;
    looks::launchbox::FetchChoices covers_choices = fetch_choices(&launchbox_on);
    bool covers_refresh = false; // "Update now": a new index, every miss asked again
    bool art_again = false;      // a system's shape changed: its pictures again
    bool art_chosen = false;     // the player chose a picture: it is being read
    shell.set_square_systems(orion::load_prefs(titles.state_dir).square_systems);
    // Choose picture's downloads from the run before (nothing is choosing yet).
    looks::forget_picks(titles.state_dir);
    shell.set_square_fallback(orion::load_prefs(titles.state_dir).square_fallback);
    // SteamGridDB, the second source: after LaunchBox's run, never beside it
    // (one download thread at a time), for what the sources above it lack.
    looks::GridFetcher grid([](const std::string &url, const std::vector<std::string> &headers,
                               std::size_t limit, std::string *body, std::string *error)
                            { return sys::http_get(url, headers, limit, body, error); });
    std::string grid_wanted;   // what the last run was started for
    bool grid_refresh = false; // "Fetch now": every miss asked again
    // Whether to see if a run is due: only when something it depends on
    // changed, so a frame does not read the prefs and the key every time.
    bool grid_check = true;
    bool told_no_key = false; // said once a run, and again on "Fetch now"
    int grid_generation = -1;
    bool covers_were_running = false;
    // The key typed on a phone or PC (orion/key_page.hpp), while the app is open.
    orion::KeyPage key_page;
    key_page.set_share_check(sys::smb_list);
    // The player's network drives: what they hold was listed as they were
    // last looked through, and is looked at again now.
    looks::Network network(
        titles.state_dir,
        {sys::smb_list, sys::smb_find_servers, sys::smb_shares,
         [dir = titles.state_dir](
             const std::string &url, const std::string &path, std::atomic<std::uint64_t> *done,
             std::atomic<std::uint64_t> *size, const std::atomic<bool> *cancel, std::string *error)
         { return orion::download_share_file(dir, url, path, error, done, size, cancel); },
         [dir = titles.state_dir](const std::string &url, std::string *error)
         {
             orion::Share share;
             std::string file;
             return orion::share_of_url(orion::load_shares(dir), url, &share, &file) &&
                    sys::smb_opens_plain(orion::share_login(share, dir), error);
         }});
    shell.set_network(&network);
    if (!network.drives().empty())
        network.look();
    if (key_page.start(titles.state_dir))
    {
        const std::string address = orion::local_address();
        if (!address.empty())
            shell.set_key_page_url("http://" + address + ":" + std::to_string(orion::kKeyPagePort));
    }
    else
        sys::log("[LOOKS] key page: port %d is taken", orion::kKeyPagePort);
    // The start screen stays until frames come steadily; early frames that
    // took long are written to boot.txt with where the time went.
    int steady = 0;
    int slow_logged = 0;
    int late_logged = 0;
    for (;;)
    {
        const std::int64_t now = hui::sys::monotonic_us();
        // Animation time is start-to-start (one full frame), not the gap
        // between the previous swap returning and this frame beginning.
        float dt = frames == 0 ? 1.0f / 60.0f : static_cast<float>(now - last_frame_start) / 1e6f;
        last_frame_start = now;
        if (dt > 0.05f)
            dt = 0.05f; // a hitch must not teleport the animations
        const std::size_t count = pad.read(samples);
        InputFrame input = tracker.update(std::span<const PadSample>(samples, count),
                                          static_cast<std::uint64_t>(now));
        if (tour)
            input = tour->step(dt);

        if (key_page.take_shares_changed())
            network.reload();
        network.update();
        covers.hold(network.copying());
        grid.hold(network.copying());
        if (network.take_games_changed())
            scan_wanted = true;
        // Before the design's update, which rebuilds on the new generation
        // before it touches an index into the titles.
        // Games came or went (their folders' dates say so), or an emulator
        // joined: a copy of the library is scanned on a thread of its own,
        // and only what differs is taken from it.
        if (shell.take_rescan_request() || std::exchange(emulators_joined, false) ||
            games_watch.take_changed())
            scan_wanted = true;
        if (scan_wanted && !scanner.joinable())
        {
            scan_wanted = false;
            scanned = false;
            scan_copy = titles;
            scanner.start(
                [&]
                {
                    leave_draw_core();
                    scan_emulators(scan_copy, false);
                    const orion::LibraryPrefs prefs = orion::load_prefs(scan_copy.state_dir);
                    library::apply_names(scan_copy, prefs.title_names);
                    apply_art(scan_copy);
                    looks::apply_system_facts(scan_copy); // the new ones' sizes
                    scanned = true;
                });
        }
        if (scanner.joinable() && scanned.load())
        {
            const std::int64_t joining = sys::monotonic_us();
            scanner.join();
            std::vector<std::uint32_t> released;
            const bool changed = library::adopt_games(titles, std::move(scan_copy), &released);
            scan_copy = library::Library();
            for (const std::uint32_t texture : released)
                renderer.batch().delete_texture(texture);
            if (changed)
                ++titles.generation;
            if (const std::vector<std::string> folders = game_roots(); folders != watched)
            {
                watched = folders;
                games_watch.start(watched, kGamesWatchMs, leave_draw_core);
            }
            sys::log("[LOOKS] games scanned again: %zu titles%s, taken in %lld us",
                     titles.titles.size(), changed ? "" : ", nothing new",
                     static_cast<long long>(sys::monotonic_us() - joining));
        }
        shell.set_scanning(scanner.joinable());
        // The player renamed titles.
        if (auto names = shell.take_new_names(); !names.empty())
        {
            library::apply_names(titles, names);
            ++titles.generation;
        }
        // A look moved a title or changed the favourites (looks/more.hpp).
        if (shell.take_choices_change())
        {
            looks::load_choices(titles);
            ++titles.generation;
        }
        // The system's registered titles changed: the new ones join.
        const bool registered_now = registered.take_finished() && registered.result().changed;
        if (registered_now)
        {
            std::string cache;
            if (save::read_file(titles.state_dir + "/registered.tsv", &cache, 4u << 20) &&
                library::merge_registered(titles, cache, titles.state_dir + "/icons",
                                          titles.self_id) > 0)
            {
                library::apply_names(titles, orion::load_prefs(titles.state_dir).title_names);
                apply_art(titles);
                library::load_icons(titles, renderer.batch());
                ++titles.generation;
                // An emulator installed while Xiboca ran (a package, so it
                // joins only now): its games are looked for next frame.
                for (const library::Title &title : titles.titles)
                {
                    const std::string key = library::emulator_key(title);
                    if (!key.empty() && titles.emulator.app(key) == nullptr)
                        emulators_joined = true;
                }
            }
        }
        if (shell.take_metadata_change())
        {
            covers_choices = fetch_choices(&launchbox_on);
            covers_generation = -1; // the wants again, with the new choices
            grid_check = true;
            const orion::LibraryPrefs prefs = orion::load_prefs(titles.state_dir);
            shell.set_square_systems(prefs.square_systems);
            shell.set_square_fallback(prefs.square_fallback);
            art_again = true;
        }
        if (shell.take_metadata_refresh())
        {
            covers_refresh = true;
            covers_generation = -1;
        }
        // "Fetch now" asks again for every miss; a new key only lifts a
        // refusal (the misses were SteamGridDB's own answers).
        const bool fetch_now = shell.take_grid_refresh();
        const bool key_saved = key_page.take_saved();
        if (fetch_now || key_saved)
        {
            if (fetch_now)
                grid_refresh = true;
            if (key_saved)
                looks::forget_refused_key(titles.state_dir);
            grid_wanted.clear();
            grid_check = true;
        }
        if (launchbox_on && titles.generation != covers_generation && !covers.running() &&
            !grid.running())
        {
            covers_generation = titles.generation;
            if (std::exchange(covers_refresh, false))
            {
                ::unlink((titles.state_dir + "/launchbox/index.tsv").c_str());
                ::unlink((titles.state_dir + "/launchbox/misses.txt").c_str());
                covers_wanted.clear();
            }
            std::vector<looks::launchbox::Want> wants = looks::launchbox::wants(titles);
            std::string wanted = std::to_string(covers_choices.discs) +
                                 std::to_string(covers_choices.carts) +
                                 std::to_string(covers_choices.square) + "\n";
            for (const looks::launchbox::Want &want : wants)
                wanted += want.id + "\t" +
                          (want.names.empty() ? std::string() : want.names.front()) + "\n";
            if (wanted != covers_wanted)
            {
                covers_wanted = wanted;
                covers.start(titles.state_dir, std::move(wants), covers_choices);
            }
        }
        // A run that just ended, or new games, may leave gaps.
        if (titles.generation != grid_generation || (covers_were_running && !covers.running()))
            grid_check = true;
        covers_were_running = covers.running();
        if (grid_check && !covers.running() && !grid.running())
        {
            grid_check = false;
            grid_generation = titles.generation;
            // Asked when what it would be started for changed: the games,
            // the choices, the order, a new key or "Fetch now".
            const orion::LibraryPrefs prefs = orion::load_prefs(titles.state_dir);
            std::vector<looks::GridWant> wants;
            std::string wanted;
            std::string key;
            // A refused key is not asked with again until one is saved or
            // "Fetch now" (looks/grid_fetcher.hpp).
            const bool asking =
                prefs.grid_on && (grid_refresh || !looks::grid_key_refused(titles.state_dir));
            if (asking)
                key = orion::read_service_key(titles.state_dir, orion::kSteamGridDb);
            // Turned on without a key, or "Fetch now" while off: said, not
            // left to look as if SteamGridDB found nothing.
            if (asking && key.empty() && (!told_no_key || grid_refresh))
            {
                told_no_key = true;
                grid_refresh = false;
                sys::notify(i18n::tr("SteamGridDB has no key: Settings, Metadata, SteamGridDB"));
            }
            else if (!prefs.grid_on && std::exchange(grid_refresh, false))
                sys::notify(i18n::tr("SteamGridDB is off"));
            if (!key.empty())
            {
                wants = looks::grid_wants(titles, prefs);
                wanted = std::to_string(prefs.grid_covers) + std::to_string(prefs.grid_square);
                for (const std::string &source : prefs.source_order)
                    wanted += source + ",";
                wanted += "\n";
                for (const looks::GridWant &want : wants)
                    wanted += want.id + "\t" + want.name + (want.square ? "+\n" : "\n");
            }
            if (!wanted.empty() && wanted != grid_wanted)
            {
                grid_wanted = wanted;
                looks::GridChoices choices;
                choices.covers = prefs.grid_covers;
                choices.square = prefs.grid_square;
                grid.start(titles.state_dir, key, std::move(wants), choices, prefs,
                           std::exchange(grid_refresh, false));
            }
        }
        // Pictures arriving: found on a thread, as a library of thousands
        // takes a tenth of a second to go through, and over a second when
        // the drive is asked for every one. What the player chose has the
        // looks make their lists again.
        if (shell.take_custom_art_change() || std::exchange(art_again, false))
            art_wanted = art_chosen = true;
        if (covers.take_new())
            art_wanted = true;
        if (grid.take_new())
            art_wanted = true;
        if (art_wanted && !art_reader.joinable())
        {
            art_wanted = false;
            art_read = false;
            art_copy = titles;
            art_reader.start(
                [&]
                {
                    leave_draw_core();
                    art_changed = apply_art(art_copy);
                    art_read = true;
                });
        }
        bool arrived = false;
        if (art_reader.joinable() && art_read.load())
        {
            art_reader.join();
            // The library changed meanwhile: looked at again.
            arrived = art_copy.generation == titles.generation &&
                      art_copy.titles.size() == titles.titles.size();
            art_wanted = art_wanted || !arrived;
        }
        if (arrived)
        {
            std::vector<std::string> squares_before;
            for (const library::Title &title : titles.titles)
                squares_before.push_back(title.square_icon);
            // One already shown (new_icons, as it was chosen) stays.
            std::vector<std::string> changed = std::move(art_changed);
            for (std::size_t i = 0; i < titles.titles.size(); ++i)
            {
                if (titles.titles[i].icon == art_copy.titles[i].icon)
                    std::erase(changed, titles.titles[i].id);
            }
            const bool renamed = looks::take_pictures(titles, std::move(art_copy));
            // A square picture that changed alone is loaded again too.
            for (std::size_t i = 0; i < titles.titles.size() && i < squares_before.size(); ++i)
            {
                library::Title &title = titles.titles[i];
                if (title.square_icon == squares_before[i])
                    continue;
                if (title.square_texture != 0)
                    renderer.batch().delete_texture(title.square_texture);
                title.square_texture = 0;
                title.square_width = title.square_height = 0;
            }
            for (const std::string &id : changed)
            {
                for (library::Title &title : titles.titles)
                {
                    if (title.id != id)
                        continue;
                    if (title.texture != 0)
                        renderer.batch().delete_texture(title.texture);
                    if (title.sharp_texture != 0)
                        renderer.batch().delete_texture(title.sharp_texture);
                    if (title.blur_texture != 0)
                        renderer.batch().delete_texture(title.blur_texture);
                    if (title.square_texture != 0)
                        renderer.batch().delete_texture(title.square_texture);
                    title.texture = title.sharp_texture = title.blur_texture = 0;
                    title.square_texture = 0;
                    title.sharp_width = title.sharp_height = 0;
                    title.square_width = title.square_height = 0;
                    if (!title.icon.empty())
                        icon_queue.insert(icon_queue.begin(), id);
                }
            }
            // The looks read a picture off its title each frame; making their
            // lists again costs three frames, so only a new name does.
            // One chosen while this was being read is in the next.
            if (renamed || (art_chosen && !art_wanted))
                ++titles.generation;
            art_chosen = art_chosen && art_wanted;
        }
        // The facts the orders need: on the titles whenever the library
        // changed, and again (the channels made again) when the reader
        // wrote them, which it does once, in its first minute.
        facts_clock += dt;
        if (!facts_sent && facts_clock > kFactsAfter && sys::on_console())
        {
            facts_sent = true;
            send_facts_reader();
        }
        bool facts_new = false;
        if (facts_clock < 60.0f &&
            static_cast<int>(facts_clock) != static_cast<int>(facts_clock - dt))
            facts_new = facts_stamp(titles.state_dir) != facts_seen;
        if (facts_new || titles.generation != facts_generation)
        {
            facts_seen = facts_stamp(titles.state_dir);
            looks::apply_system_facts(titles);
            looks::load_choices(titles);
            // The looks made their channels before the first time.
            if (facts_new || facts_generation < 0)
                ++titles.generation;
            facts_generation = titles.generation;
        }
        const std::int64_t at_update = hui::sys::monotonic_us();
        shell.update(input, dt);
        const std::int64_t after_update = hui::sys::monotonic_us();
        // Games' box art that comes into view, a few a frame. The newest
        // wishes go first: after a quick run through the tabs, the one on
        // screen loads before those passed on the way.
        if (auto wanted = shell.take_wanted_icons(); !wanted.empty())
        {
            // Asked for on every frame until it is there: each waits once.
            std::erase_if(wanted,
                          [&](const std::string &id)
                          {
                              return std::find(icon_queue.begin(), icon_queue.end(), id) !=
                                     icon_queue.end();
                          });
            icon_queue.insert(icon_queue.begin(), wanted.begin(), wanted.end());
        }
        library::note_shown(titles, shell.take_shown_icons());
        library::release_icons(titles, renderer.batch());
        if (!icon_queue.empty())
            library::ask_wanted_icons(titles, &icon_queue, decoder);
        // Sharp copies for what is shown large.
        library::ask_sharp_icons(titles, shell.sharp_icons(), shell.sharp_size(), renderer.batch(),
                                 decoder);
        // Square pictures for Blades' card and list; one chosen again is
        // read again (its path is the same).
        for (const std::string &id : shell.take_new_squares())
        {
            for (library::Title &title : titles.titles)
            {
                if (title.id != id)
                    continue;
                if (title.square_texture != 0)
                    renderer.batch().delete_texture(title.square_texture);
                title.square_texture = 0;
                title.square_width = title.square_height = 0;
            }
        }
        library::ask_square_icons(titles, shell.square_icons(), renderer.batch(), decoder);
        library::ask_thumbs(titles, shell.thumbs(), renderer.batch(), decoder);
        // The disc of a game being started: one small picture, read as the
        // launch scene begins (its disc shows a moment later).
        library::load_disc(titles, shell.disc_wanted(), renderer.batch());
        // What has been decoded since the last frame: a few uploads a frame.
        library::upload_pictures(titles, decoder, renderer.batch(), 3);
        // Box art Xiboca downloaded: loaded as the scan's icons were (a
        // game's picture waits until it is wanted).
        if (auto icons = shell.take_new_icons(); !icons.empty())
        {
            for (const auto &[id, path] : icons)
            {
                for (library::Title &title : titles.titles)
                {
                    if (title.id != id)
                        continue;
                    // A picture already shown is replaced (Download HD picture);
                    // a game's first one waits until it is wanted on screen.
                    const bool shown = title.texture != 0;
                    if (shown)
                        renderer.batch().delete_texture(title.texture);
                    if (title.sharp_texture != 0)
                        renderer.batch().delete_texture(title.sharp_texture);
                    if (title.blur_texture != 0)
                        renderer.batch().delete_texture(title.blur_texture);
                    if (title.square_texture != 0)
                        renderer.batch().delete_texture(title.square_texture);
                    title.texture = title.sharp_texture = title.blur_texture = 0;
                    title.square_texture = 0;
                    title.sharp_width = title.sharp_height = 0;
                    title.square_width = title.square_height = 0;
                    title.icon = path;
                    art_copy.generation = -1; // one being looked through is older
                    if (shown || !title.is_rom())
                        icon_queue.insert(icon_queue.begin(), id);
                }
            }
        }
        // The names the looks keep are made again in the new language.
        if (shell.take_language_change())
            ++titles.generation;
        if (shell.take_settings_changed())
        {
            const Settings &settings = shell.settings();
            mixer.set_bus_gain(audio::Bus::music,
                               preview.playing() ? 0.0f : Settings::gain(settings.music_volume));
            mixer.set_bus_gain(audio::Bus::sfx, Settings::gain(settings.sfx_volume));
            mixer.set_bus_gain(audio::Bus::ui, Settings::gain(settings.ui_volume));
            title_music.set_volume(title_scale(settings.title_volume));
            InputSettings input_settings = tracker.settings();
            input_settings.swap_confirm = settings.swap_confirm;
            tracker.set_settings(input_settings);
        }
        // The boot video shown small in Settings; its sound in the music's
        // place. Before the cues: stopping it stops what sounds play.
        {
            std::string folder;
            if (const int wanted = shell.boot_preview(); wanted > 0)
            {
                Settings shown = shell.settings();
                shown.boot_intro = wanted - 1;
                folder = looks::boot_folder(kAssets, shown);
            }
            const bool played = preview.playing();
            preview.update(folder, dt, renderer.batch(), &mixer);
            if (preview.playing() != played)
                mixer.set_bus_gain(audio::Bus::music,
                                   played ? Settings::gain(shell.settings().music_volume) : 0.0f);
            shell.set_boot_preview(preview.texture(), preview.ended());
        }
        const app::Feedback &feedback = shell.feedback();
        for (const audio::CueEvent &event : feedback.cues)
        {
            sounds.play(mixer, event.set == audio::SoundSet::count ? shell.sound_set() : event.set,
                        event);
            if (event.cue == audio::Cue::welcome)
                music.duck();
        }
        if (shell.settings().haptics && feedback.rumble_strength > 0.0f)
            pad.rumble(feedback.rumble_strength, feedback.rumble_seconds);
        pad.tick(dt);
        if (shell.settings().light_bar)
        {
            const gfx::Color accent = shell.accent();
            pad.set_light_bar(static_cast<std::uint8_t>(accent.r * 255.0f),
                              static_cast<std::uint8_t>(accent.g * 255.0f),
                              static_cast<std::uint8_t>(accent.b * 255.0f));
        }
        music.pump(dt);
        title_music.play(shell.title_music());
        title_music.pump(dt);
        // What a focused title's music did, in /data/xiboca/title-music.txt:
        // the file asked for, and why it would not play.
        {
            static std::string asked;
            static std::string failed;
            if (shell.title_music() != asked && !shell.title_music().empty())
                save::append_log(titles.state_dir + "/title-music.txt",
                                 "asked: " + shell.title_music());
            asked = shell.title_music();
            if (title_music.error() != failed && !title_music.error().empty())
                save::append_log(titles.state_dir + "/title-music.txt",
                                 "cannot play: " + title_music.error());
            failed = title_music.error();
        }

        const std::int64_t at_compose = hui::sys::monotonic_us();
        shell.compose(renderer);
        steady = dt < 0.03f ? steady + 1 : 0;
        if (start)
        {
            // The start screen gives way: its last frame fades out over
            // the library's first frames.
            if (steady >= 4 || frames > 300 || start_fade < 1.0f)
                start_fade -= std::min(dt, 0.034f) / 0.5f;
            if (start_fade <= 0.0f || saved.reduced_motion)
            {
                start->release(renderer.batch());
                start.reset();
            }
            else
            {
                start->update(dt, renderer.batch());
                const float shown = tween::smoothstep(start_fade);
                gfx::DrawList over;
                start->draw(over, shown);
                renderer.draw(over);
            }
        }
        glBindFramebuffer(GL_FRAMEBUFFER, 0);
        glClearColor(0.0f, 0.0f, 0.0f, 1.0f);
        glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT | GL_STENCIL_BUFFER_BIT);
        renderer.present(0, display.width(), display.height());
        if (tour && !tour->capture().empty())
        {
            // The picture is the same frame drawn once more into a small
            // off-screen target: reading the display surface back is slow, and
            // a quarter-size picture is enough to compare with the PC render.
            if (capture.texture() == 0)
                capture.create(kCaptureWidth, kCaptureHeight, 1);
            capture.bind();
            glClearColor(0.0f, 0.0f, 0.0f, 1.0f);
            glClear(GL_COLOR_BUFFER_BIT);
            renderer.present(capture.framebuffer(), kCaptureWidth, kCaptureHeight);
            glBindFramebuffer(GL_FRAMEBUFFER, capture.framebuffer());
            const std::string path = std::string(kDevRoot) + "/tour/" + tour->capture() + ".bmp";
            const bool ok = save_picture(path, kCaptureWidth, kCaptureHeight);
            glBindFramebuffer(GL_FRAMEBUFFER, 0);
            sys::log("[HUI] tour picture %s ok=%d", tour->capture().c_str(), ok ? 1 : 0);
            tour->capture_done();
            last_frame_start = hui::sys::monotonic_us(); // saving is slow; the frame was not
        }
        if (!display.swap())
        {
            sys::log("[HUI] fatal: swap failed frame=%llu error=%s",
                     static_cast<unsigned long long>(frames),
                     ps5::egl_error_name(display.last_error()));
            sys::park();
        }
        ++frames;
        const std::int64_t presented = hui::sys::monotonic_us();
        if (frames >= 900 && late_logged < 40 && presented - now > 50000)
        {
            ++late_logged;
            sys::log("[HUI] slow frame %llu: %lld ms: before update %lld, update %lld, pictures "
                     "%lld, draw and swap %lld",
                     static_cast<unsigned long long>(frames),
                     static_cast<long long>((presented - now) / 1000),
                     static_cast<long long>((at_update - now) / 1000),
                     static_cast<long long>((after_update - at_update) / 1000),
                     static_cast<long long>((at_compose - after_update) / 1000),
                     static_cast<long long>((presented - at_compose) / 1000));
        }
        if (frames < 900 && slow_logged < 16 && presented - now > 40000)
        {
            ++slow_logged;
            char line[200];
            std::snprintf(line, sizeof(line),
                          "frame %llu took %lld ms: before update %lld, update %lld, pictures "
                          "%lld, draw and swap %lld",
                          static_cast<unsigned long long>(frames),
                          static_cast<long long>((presented - now) / 1000),
                          static_cast<long long>((at_update - now) / 1000),
                          static_cast<long long>((after_update - at_update) / 1000),
                          static_cast<long long>((at_compose - after_update) / 1000),
                          static_cast<long long>((presented - at_compose) / 1000));
            boot_step(line);
        }
        const float frame_ms = static_cast<float>(presented - previous) / 1000.0f;
        app::Telemetry &telemetry = shell.telemetry();
        if (frames == 1)
        {
            boot_step("first frame shown");
            sys::log("[HUI] first-swap ok shapes=%zu draws=%zu", renderer.last_instances(),
                     renderer.last_draw_calls());
            const bool hidden = sys::hide_splash_screen();
            sys::log("[HUI] ready splash_hidden=%d", hidden ? 1 : 0);
            log_heap(frames, renderer.batch());
        }
        else
        {
            stats.add(static_cast<double>(frame_ms));
            telemetry.push(frame_ms);
            if (tour)
                tour->record_frame(frame_ms, renderer.last_draw_calls(), renderer.last_instances());
        }
        previous = presented;
        telemetry.draw_calls = renderer.last_draw_calls();
        telemetry.instances = renderer.last_instances();
        telemetry.voices = mixer.active_voices();
        fps_seconds += static_cast<double>(frame_ms) / 1000.0;
        ++fps_frames;
        if (fps_seconds >= 0.5)
        {
            telemetry.fps = static_cast<float>(fps_frames / fps_seconds);
            telemetry.average_ms = static_cast<float>(fps_seconds * 1000.0 / fps_frames);
            fps_seconds = 0.0;
            fps_frames = 0;
        }

        if (tour && tour->finished())
        {
            std::string report;
            for (const std::string &line : tour->report())
            {
                sys::log("[HUI] %s", line.c_str());
                report += line + "\n";
            }
            save::write_atomic(report_path, report);
            sys::log("[HUI] tour finished designs=%zu", tour->report().size());
            // The storage is unmounted when the title closes, so the app stays
            // up for a while: the PC copies the evidence, then the app closes.
            tour.reset();
            collect_wait = 0.0;
        }
        if (collect_wait >= 0.0)
            collect_wait += static_cast<double>(frame_ms) / 1000.0;
        // A design handed the console to another title: close the way the
        // system expects (never a kill), and let the launch helper take over.
        if (shell.exit_requested())
        {
            sys::log("[HUI] closing: a launch was handed to the helper");
            pad.close();
            sys::quit();
        }
        if (frames % 60 == 0)
        {
            poll_request();
            if (quit_requested || collect_wait > kCollectSeconds)
            {
                sys::log("[HUI] closing: %s",
                         quit_requested ? "quit requested" : "tour evidence window over");
                pad.close();
                sys::quit();
            }
        }
        if (stats.count() == 600)
        {
            char summary[160];
            stats.format(summary, sizeof(summary));
            sys::log("[HUI] %s draws=%zu shapes=%zu", summary, renderer.last_draw_calls(),
                     renderer.last_instances());
            sys::log("[HUI] audio grains=%llu errors=%llu voices=%d music=%s underruns=%llu",
                     static_cast<unsigned long long>(audio_out.grains()),
                     static_cast<unsigned long long>(audio_out.errors()), mixer.active_voices(),
                     music.current().c_str(),
                     static_cast<unsigned long long>(mixer.stream_underruns()));
            stats.reset();
            if (frames % 3600 < 600)
                log_heap(frames, renderer.batch());
        }
    }
}
