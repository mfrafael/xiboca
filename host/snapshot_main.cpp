// ORION Media Center - Headless host renderer: runs the tour and writes PNG files.
// Copyright (C) 2026 BlackBearReloaded
// Copyright (C) 2026 mfrafael
// SPDX-License-Identifier: GPL-3.0-or-later
//
// usage: hui_snapshots <assets dir> <output dir> [design id|all] [width height]
//
// HUI_LIBRARY=<dir> shows that library instead of tests/fixtures/library.
// HUI_LANGUAGE=<code> draws in that language (assets/languages).
// HUI_PREFS=<json> starts Xiboca with that library.json (game folders, ...).
//
// Runs the same shell, designs and tour script as the console build, through
// Mesa's surfaceless EGL (llvmpipe), with a fixed 60 Hz clock. Only the frames
// the tour marks are rendered, so a full run takes seconds.

#include "app/shell.hpp"
#include "app/tour.hpp"
#include "core/save_file.hpp"
#include "looks/languages.hpp"
#include "gfx/gl_program.hpp"
#include "gfx/renderer.hpp"
#include "library/emulators.hpp"
#include "library/favourites.hpp"
#include "library/icon.hpp"
#include "library/picture_decoder.hpp"
#include "library/json.hpp"
#include "library/library.hpp"
#include "orion/prefs.hpp"
#include "orion/launch_scene.hpp"
#include "looks/network.hpp"
#include "looks/gallery.hpp"
#include "xui/painter.hpp"
#include "looks/nxe_panels.hpp"
#include "looks/more.hpp"
#include "looks/boot_preview.hpp"
#include "looks/boot_screen.hpp"
#include "looks/settings_screen.hpp"
#include "ui/fonts.hpp"

#include <EGL/egl.h>
#include <EGL/eglext.h>
#include <GL/glcorearb.h>

#define STB_IMAGE_WRITE_IMPLEMENTATION
#include "../third_party/stb/stb_image_write.h"

#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <cstdlib>
#include <string>
#include <vector>

#include <unistd.h>

namespace
{

bool open_context()
{
    auto get_platform_display = reinterpret_cast<PFNEGLGETPLATFORMDISPLAYEXTPROC>(
        eglGetProcAddress("eglGetPlatformDisplayEXT"));
    EGLDisplay display =
        get_platform_display != nullptr
            ? get_platform_display(EGL_PLATFORM_SURFACELESS_MESA, EGL_DEFAULT_DISPLAY, nullptr)
            : eglGetDisplay(EGL_DEFAULT_DISPLAY);
    EGLint major = 0;
    EGLint minor = 0;
    if (display == EGL_NO_DISPLAY || !eglInitialize(display, &major, &minor) ||
        !eglBindAPI(EGL_OPENGL_API))
        return false;
    const EGLint context_attributes[] = {EGL_CONTEXT_MAJOR_VERSION,
                                         4,
                                         EGL_CONTEXT_MINOR_VERSION,
                                         5,
                                         EGL_CONTEXT_OPENGL_PROFILE_MASK,
                                         EGL_CONTEXT_OPENGL_CORE_PROFILE_BIT,
                                         EGL_NONE};
    EGLContext context =
        eglCreateContext(display, EGL_NO_CONFIG_KHR, EGL_NO_CONTEXT, context_attributes);
    return context != EGL_NO_CONTEXT &&
           eglMakeCurrent(display, EGL_NO_SURFACE, EGL_NO_SURFACE, context);
}

bool load_font(hui::gfx::Renderer &renderer, const std::string &path, hui::gfx::Font *font,
               hui::ui::FontRef *ref)
{
    std::string data;
    if (!hui::save::read_file(path, &data) || !font->load(data))
    {
        std::fprintf(stderr, "cannot load font %s\n", path.c_str());
        return false;
    }
    ref->font = font;
    ref->texture = renderer.batch().create_font_texture(*font);
    return true;
}

} // namespace

int main(int argc, char **argv)
{
    if (argc < 3)
    {
        std::fprintf(stderr, "usage: %s <assets dir> <output dir> [design id|all] [width height]\n",
                     argv[0]);
        return 2;
    }
    const std::string assets = argv[1];
    const std::string output = argv[2];
    const std::string only = argc > 3 && std::string(argv[3]) != "all" ? argv[3] : "";
    const int width = argc > 5 ? std::atoi(argv[4]) : 1920;
    const int height = argc > 5 ? std::atoi(argv[5]) : 1080;

    if (!open_context())
    {
        std::fprintf(stderr, "no surfaceless EGL OpenGL 4.5 context\n");
        return 1;
    }
    std::fprintf(stderr, "GL %s / %s\n", reinterpret_cast<const char *>(glGetString(GL_VERSION)),
                 reinterpret_cast<const char *>(glGetString(GL_RENDERER)));
    hui::gfx::set_glsl_prefix("#version 450 core\n");
    const std::vector<hui::looks::Language> languages =
        hui::looks::find_languages({assets + "/languages"});
    if (const char *code = std::getenv("HUI_LANGUAGE"))
        hui::looks::speak(languages, code);

    hui::gfx::Renderer renderer;
    hui::gfx::Font regular;
    hui::gfx::Font semibold;
    hui::gfx::Font dashboard;
    hui::gfx::Font segoe;
    hui::gfx::Font segoe_semibold;
    hui::ui::Fonts fonts;
    if (!renderer.init() ||
        !load_font(renderer, assets + "/fonts/inter-regular.huifont", &regular, &fonts.regular) ||
        !load_font(renderer, assets + "/fonts/inter-semibold.huifont", &semibold,
                   &fonts.semibold) ||
        !load_font(renderer, assets + "/fonts/mc360.huifont", &dashboard, &fonts.dashboard) ||
        !load_font(renderer, assets + "/fonts/selawik-regular.huifont", &segoe, &fonts.segoe) ||
        !load_font(renderer, assets + "/fonts/selawik-semibold.huifont", &segoe_semibold,
                   &fonts.segoe_semibold))
        return 1;
    // A letter the dashboards' faces do not have (a title's name may be in
    // any alphabet) comes from the standard one.
    for (hui::gfx::Font *face : {&dashboard, &segoe, &segoe_semibold})
        face->add_fallback(&regular, fonts.regular.texture);
    if (const int failed = hui::looks::load_gallery(renderer.batch(), assets); failed != 0)
        std::fprintf(stderr, "look pictures: %d unreadable\n", failed);
    if (!hui::xui::load_dashboard(assets))
        std::fprintf(stderr, "Blades scenes: unreadable\n");
    if (!hui::looks::nxe_panels::load_skin(assets))
        std::fprintf(stderr, "NXE skin: unreadable\n");

    // HUI_START_SCREEN=<dir>: frames of the opening (looks/boot_screen.hpp)
    // as it comes together. Then stop.
    if (const char *start_dir = std::getenv("HUI_START_SCREEN"))
    {
        GLuint target = 0;
        GLuint storage = 0;
        glGenFramebuffers(1, &target);
        glGenRenderbuffers(1, &storage);
        glBindRenderbuffer(GL_RENDERBUFFER, storage);
        glRenderbufferStorage(GL_RENDERBUFFER, GL_RGBA8, width, height);
        glBindFramebuffer(GL_FRAMEBUFFER, target);
        glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_RENDERBUFFER, storage);
        const std::string dir = start_dir;
        hui::save::ensure_directory(dir);
        std::vector<unsigned char> pixels(static_cast<std::size_t>(width) *
                                          static_cast<std::size_t>(height) * 4);
        stbi_flip_vertically_on_write(1);
        bool ok = true;
        // Frames at these ages (ticks of 1/60 s), through the whole video.
        constexpr int kFrames[] = {12, 60, 120, 180, 240, 300, 360, 420, 480, 520};
        {
            hui::looks::BootScreen start(false, assets + "/boot");
            std::fprintf(stderr, "boot video: %s, sound %s\n", start.settled() ? "none" : "found",
                         start.sound() != nullptr ? "found" : "none");
            int age = 0;
            for (const int frame : kFrames)
            {
                for (; age < frame; ++age)
                {
                    start.update(1.0f / 60.0f, renderer.batch());
                    // The frames are decoded on threads: let the one due arrive.
                    for (int wait = 0; wait < 500 && !start.caught_up(); ++wait)
                    {
                        usleep(2000);
                        start.update(0.0f, renderer.batch());
                    }
                }
                hui::gfx::DrawList list;
                start.draw(list);
                renderer.begin();
                renderer.draw(list);
                glBindFramebuffer(GL_FRAMEBUFFER, target);
                glClearColor(0, 0, 0, 1);
                glClear(GL_COLOR_BUFFER_BIT);
                renderer.present(target, width, height);
                glBindFramebuffer(GL_FRAMEBUFFER, target);
                glReadPixels(0, 0, width, height, GL_RGBA, GL_UNSIGNED_BYTE, pixels.data());
                for (std::size_t i = 3; i < pixels.size(); i += 4)
                    pixels[i] = 255;
                char name[64];
                std::snprintf(name, sizeof(name), "/start-%03d.png", frame);
                const std::string path = dir + name;
                ok =
                    stbi_write_png(path.c_str(), width, height, 4, pixels.data(), width * 4) != 0 &&
                    ok;
                std::fprintf(stderr, "wrote %s: %zu shapes, GL error 0x%x\n", path.c_str(),
                             renderer.last_instances(), glGetError());
            }
            std::fprintf(stderr, "boot video went %s\n",
                         start.streaming() ? "through a buffer" : "by texture uploads");
            start.release(renderer.batch());
        }
        glDeleteRenderbuffers(1, &storage);
        glDeleteFramebuffers(1, &target);
        return ok ? 0 : 1;
    }

    // HUI_LAUNCH_SCENE=<dir>: frames of the launch scene (orion/launch_scene.hpp)
    // for a disc into a console, a cartridge into a console and a cartridge
    // into a handheld, with no cover (the library's tour shows it with one).
    // Then stop.
    if (const char *scene_dir = std::getenv("HUI_LAUNCH_SCENE"))
    {
        GLuint target = 0;
        GLuint storage = 0;
        glGenFramebuffers(1, &target);
        glGenRenderbuffers(1, &storage);
        glBindRenderbuffer(GL_RENDERBUFFER, storage);
        glRenderbufferStorage(GL_RENDERBUFFER, GL_RGBA8, width, height);
        glBindFramebuffer(GL_FRAMEBUFFER, target);
        glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_RENDERBUFFER, storage);
        const std::string dir = scene_dir;
        hui::save::ensure_directory(dir);
        std::vector<unsigned char> pixels(static_cast<std::size_t>(width) *
                                          static_cast<std::size_t>(height) * 4);
        stbi_flip_vertically_on_write(1);
        bool ok = true;
        struct Kind
        {
            const char *name;
            const char *system;
            float aspect;
            std::uint32_t plastic;
        };
        const Kind kinds[] = {
            {"disc", "", 135.0f / 170.0f, 0x1b62e6},
            {"disc-art", "", 135.0f / 190.0f, 0xe9eaee},
            {"cartridge", "Nintendo - Nintendo 64", 178.0f / 127.0f, 0x4b4e55},
            {"handheld", "Nintendo - Game Boy Color", 1.0f, 0x4b4e55},
        };
        // An invented disc picture, as a source's are: round, its hole and
        // corners clear, bands of colour and a pale hub.
        constexpr int kDisc = 256;
        std::vector<unsigned char> disc(static_cast<std::size_t>(kDisc) * kDisc * 4, 0);
        for (int y = 0; y < kDisc; ++y)
        {
            for (int x = 0; x < kDisc; ++x)
            {
                const float dx = (static_cast<float>(x) + 0.5f) / kDisc * 2.0f - 1.0f;
                const float dy = (static_cast<float>(y) + 0.5f) / kDisc * 2.0f - 1.0f;
                const float r = std::sqrt(dx * dx + dy * dy);
                if (r > 1.0f || r < 0.12f)
                    continue;
                unsigned char *p = &disc[(static_cast<std::size_t>(y) * kDisc + x) * 4];
                const bool hub = r < 0.3f;
                const bool band = dy > 0.25f && dy < 0.5f;
                p[0] = hub ? 0xd8 : band ? 0xf2 : 0x1c;
                p[1] = hub    ? 0xdc
                       : band ? 0xb0
                              : static_cast<unsigned char>(0x50 + 60.0f * (dy + 1.0f));
                p[2] = hub ? 0xe4 : band ? 0x3c : 0xa8;
                p[3] = 255;
            }
        }
        const std::uint32_t disc_art = renderer.batch().create_texture(kDisc, kDisc, disc.data());
        // Frames at these ages (ticks of 1/60 s).
        constexpr int kFrames[] = {14, 34, 50, 70, 88, 104, 116, 140};
        for (const Kind &kind : kinds)
        {
            hui::orion::LaunchGame game;
            game.aspect = kind.aspect;
            game.plastic = hui::gfx::Color::rgb(kind.plastic);
            game.medium = hui::orion::medium_of(kind.system);
            game.machine = hui::orion::machine_of(kind.system);
            game.machine_body = hui::gfx::Color::rgb(hui::orion::machine_colour(kind.system));
            if (std::string_view(kind.name) == "disc-art")
                game.disc_art = disc_art;
            // The launch, then the case only opened to look into (one frame).
            for (const bool look : {false, true})
            {
                hui::orion::LaunchScene scene;
                if (look)
                    scene.open(game);
                else
                    scene.begin(game);
                int age = 0;
                for (const int frame : kFrames)
                {
                    if (look && frame != 70)
                        continue;
                    for (; age < frame; ++age)
                        scene.update(1.0f / 60.0f);
                    hui::gfx::DrawList list;
                    scene.draw(list);
                    renderer.begin();
                    renderer.draw(list);
                    glBindFramebuffer(GL_FRAMEBUFFER, target);
                    glClearColor(0, 0, 0, 1);
                    glClear(GL_COLOR_BUFFER_BIT);
                    renderer.present(target, width, height);
                    glBindFramebuffer(GL_FRAMEBUFFER, target);
                    glReadPixels(0, 0, width, height, GL_RGBA, GL_UNSIGNED_BYTE, pixels.data());
                    for (std::size_t i = 3; i < pixels.size(); i += 4)
                        pixels[i] = 255;
                    char name[64];
                    if (look)
                        std::snprintf(name, sizeof(name), "/launch-%s-open.png", kind.name);
                    else
                        std::snprintf(name, sizeof(name), "/launch-%s-%03d.png", kind.name, frame);
                    const std::string path = dir + name;
                    ok = stbi_write_png(path.c_str(), width, height, 4, pixels.data(), width * 4) !=
                             0 &&
                         ok;
                    std::fprintf(stderr, "wrote %s: %zu shapes, GL error 0x%x\n", path.c_str(),
                                 renderer.last_instances(), glGetError());
                }
            }
        }
        glDeleteRenderbuffers(1, &storage);
        glDeleteFramebuffers(1, &target);
        return ok ? 0 : 1;
    }

    GLuint framebuffer = 0;
    GLuint color = 0;
    glGenFramebuffers(1, &framebuffer);
    glGenRenderbuffers(1, &color);
    glBindRenderbuffer(GL_RENDERBUFFER, color);
    glRenderbufferStorage(GL_RENDERBUFFER, GL_RGBA8, width, height);
    glBindFramebuffer(GL_FRAMEBUFFER, framebuffer);
    glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_RENDERBUFFER, color);
    if (glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE)
        return 1;

    // Settings are not read from (or written to) a real save: a scratch folder.
    const std::string data_root = output + "/.data";
    hui::save::ensure_directory(output);
    hui::save::ensure_directory(data_root);
    std::remove((data_root + "/settings.bin").c_str());
    // HUI_LIBRARY=<dir>: the library to show, laid out like a console's /data
    // (<dir>/homebrew, <dir>/icon-cache). The default is the invented one the
    // unit tests use, so pictures do not depend on what this PC has.
    hui::library::Library titles;
    {
        const char *library_dir = std::getenv("HUI_LIBRARY");
        const std::string base =
            library_dir != nullptr ? library_dir : assets + "/../tests/fixtures/library";
        hui::library::ScanOptions scan;
        scan.roots = {base + "/homebrew"};
        scan.icon_cache = base + "/icon-cache";
        titles.titles = hui::library::scan(scan);
        titles.scanned = true;
        // Favourites go to the scratch folder and start empty, like settings.
        titles.state_dir = data_root;
        for (const char *file : {"/favourites.json", "/library.json"})
            std::remove((data_root + file).c_str());
        if (const char *prefs = std::getenv("HUI_PREFS"))
            hui::save::write_atomic(data_root + "/library.json", std::string(prefs) + "\n");
        // The emulators' games, with the folders HUI_PREFS names.
        const hui::orion::LibraryPrefs prefs = hui::orion::load_prefs(titles.state_dir);
        hui::library::add_emulator_games(titles, hui::orion::game_folders(prefs),
                                         titles.state_dir + "/art");
        // The dashboard looks' channel choices and favourites (looks/more.hpp).
        hui::looks::load_choices(titles);
        const int icons = hui::library::load_icons(titles, renderer.batch());
        std::fprintf(stderr, "library: %zu titles, %d icons from %s\n", titles.titles.size(), icons,
                     base.c_str());
    }
    hui::app::Shell shell(fonts, titles, data_root);
    shell.set_version("host");
    shell.set_languages(languages);
    // The systems shown square (Settings, Metadata), as the app reads them.
    if (!titles.state_dir.empty())
        shell.set_square_systems(hui::orion::load_prefs(titles.state_dir).square_systems);
    // An invented network drive, for Settings, Network; a game copied from it
    // stays at 43%.
    const std::string network_dir = data_root + "/network";
    hui::save::ensure_directory(network_dir);
    hui::orion::save_shares(network_dir, {{"s1", "192.0.2.20", "ROMs"}});
    // A search of the network goes on until the pictures are taken, so that
    // they do not depend on when its thread ends.
    std::atomic<bool> pictures_taken{false};
    const auto search = [&pictures_taken](const std::string &, std::string *,
                                          const std::function<void(const std::string &)> &)
    {
        while (!pictures_taken.load())
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        return std::vector<hui::sys::SmbServer>{};
    };
    hui::looks::Network network(
        network_dir,
        {hui::sys::smb_list, search, hui::sys::smb_shares,
         [](const std::string &, const std::string &, std::atomic<std::uint64_t> *done,
            std::atomic<std::uint64_t> *size, const std::atomic<bool> *cancel, std::string *)
         {
             *size = 120000000;
             *done = 51600000;
             while (!cancel->load())
                 std::this_thread::sleep_for(std::chrono::milliseconds(1));
             return false;
         }});
    struct Taken
    {
        std::atomic<bool> &flag;
        ~Taken()
        {
            flag = true;
        }
    } const at_the_end{pictures_taken};
    shell.set_network(&network);
    shell.set_key_page_url("http://192.0.2.50:9062");

    constexpr float kDt = 1.0f / 60.0f;
    hui::library::PictureDecoder thumbs(false);
    hui::looks::BootPreview preview;

    std::vector<unsigned char> pixels(static_cast<std::size_t>(width * height * 4));
    stbi_flip_vertically_on_write(1);
    bool ok = true;
    const auto render = [&](const std::string &name)
    {
        shell.compose(renderer);
        glBindFramebuffer(GL_FRAMEBUFFER, framebuffer);
        glClearColor(0, 0, 0, 1);
        glClear(GL_COLOR_BUFFER_BIT);
        renderer.present(framebuffer, width, height);
        glBindFramebuffer(GL_FRAMEBUFFER, framebuffer);
        glReadPixels(0, 0, width, height, GL_RGBA, GL_UNSIGNED_BYTE, pixels.data());
        // The PNG is opaque whatever the blending left in the alpha channel.
        for (std::size_t i = 3; i < pixels.size(); i += 4)
            pixels[i] = 255;
        const std::string path = output + "/" + name + ".png";
        ok = stbi_write_png(path.c_str(), width, height, 4, pixels.data(), width * 4) != 0 && ok;
        std::fprintf(stderr, "wrote %s: %zu shapes, %zu draw calls, GL error 0x%x\n", path.c_str(),
                     renderer.last_instances(), renderer.last_draw_calls(), glGetError());
    };

    hui::app::Tour tour(shell, only);
    if (tour.finished())
    {
        std::fprintf(stderr, "no design named '%s'\n", only.c_str());
        return 2;
    }
    long frames = 0;
    while (!tour.finished() && frames < 60 * 60 * 60)
    {
        const hui::InputFrame input = tour.step(kDt);
        // Nothing is presented here, so the numbers a console would measure
        // are stood in for: 60 Hz with a little jitter and a rare long frame.
        hui::app::Telemetry &telemetry = shell.telemetry();
        const float jitter = static_cast<float>((frames * 7919) % 97) / 97.0f;
        telemetry.push(16.3f + jitter * 0.8f + (frames % 211 == 0 ? 5.5f : 0.0f));
        telemetry.fps = 59.9f;
        telemetry.average_ms = 16.7f;
        telemetry.voices = static_cast<int>(frames / 40 % 4);
        telemetry.draw_calls = renderer.last_draw_calls();
        telemetry.instances = renderer.last_instances();
        // Scan for emulators, as main.cpp does it (pictures are not kept here).
        if (shell.take_rescan_request())
        {
            const hui::orion::LibraryPrefs prefs = hui::orion::load_prefs(titles.state_dir);
            hui::library::add_emulator_games(titles, hui::orion::game_folders(prefs),
                                             titles.state_dir + "/art");
            hui::library::load_icons(titles, renderer.batch());
            ++titles.generation;
        }
        // A look's More moved, starred, hid or renamed a title, as main.cpp applies it.
        if (auto names = shell.take_new_names(); !names.empty())
        {
            hui::library::apply_names(titles, names);
            ++titles.generation;
        }
        if (shell.take_choices_change())
        {
            hui::looks::load_choices(titles);
            ++titles.generation;
        }
        shell.update(input, kDt);
        // All at once: a picture is taken when its covers are there.
        shell.take_shown_icons();
        if (auto wanted = shell.take_wanted_icons(); !wanted.empty())
            hui::library::load_wanted_icons(titles, &wanted, renderer.batch(), 1 << 20);
        hui::library::load_sharp_icons(titles, shell.sharp_icons(), shell.sharp_size(),
                                       renderer.batch(), 1);
        hui::library::load_disc(titles, shell.disc_wanted(), renderer.batch());
        hui::library::ask_thumbs(titles, shell.thumbs(), renderer.batch(), thumbs);
        {
            std::string folder;
            if (const int wanted = shell.boot_preview(); wanted > 0)
            {
                hui::Settings shown;
                shown.boot_intro = wanted - 1;
                folder = hui::looks::boot_folder(assets, shown);
            }
            preview.update(folder, kDt, renderer.batch(), nullptr);
            // Decoded on threads: the frame due is let arrive.
            for (int wait = 0; wait < 500 && !preview.caught_up(); ++wait)
            {
                usleep(2000);
                preview.update(folder, 0.0f, renderer.batch(), nullptr);
            }
            shell.set_boot_preview(preview.texture(), preview.ended());
        }
        hui::library::upload_pictures(titles, thumbs, renderer.batch(), 1 << 20);
        ++frames;
        if (!tour.capture().empty())
        {
            render(tour.capture());
            tour.capture_done();
        }
        else
        {
            shell.rehearse(); // as on the console, every frame is drawn
        }
    }
    preview.release(renderer.batch());
    std::fprintf(stderr, "tour: %ld frames simulated\n", frames);
    return ok ? 0 : 1;
}
