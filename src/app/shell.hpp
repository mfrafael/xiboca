// ORION Media Center - The shell: switches between designs and draws shared chrome.
// Copyright (C) 2026 BlackBearReloaded
// Copyright (C) 2026 mfrafael
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "app/concept.hpp"
#include "core/tween.hpp"

#include "library/icon.hpp"
#include "library/icon.hpp"

#include <atomic>
#include <cstddef>
#include <deque>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <utility>
#include <vector>

namespace hui::gfx
{
class Renderer;
}

namespace hui::app
{

// Owns every design and shows one at a time.
//
//   swipe      across the touchpad: a finger to the left the next design,
//              to the right the previous (cross-fade and slide)
//   touchpad   help: what each button does (looks/help.hpp)
//
// Everything else goes to the active design. The shell also keeps the
// settings on disk and feeds the telemetry the designs may display.
class Shell
{
  public:
    // designs is what a swipe cycles through; with a single design there is no
    // switch and no design banner.
    Shell(const ui::Fonts &fonts, const library::Library &library, std::string data_root,
          std::span<const ConceptFactory> designs = concept_registry());

    static Settings load_settings(const std::string &data_root);
    // True once a design asked for the app to close (see Context).
    bool exit_requested() const
    {
        return context_.exit_requested;
    }
    // Pictures the designs found since the last call (title id, PNG path).
    std::vector<std::pair<std::string, std::string>> take_new_icons()
    {
        return std::exchange(context_.new_icons, {});
    }
    // Titles whose icons the designs want on screen since the last call.
    std::vector<std::string> take_wanted_icons()
    {
        return std::exchange(context_.wanted_icons, {});
    }
    std::vector<int> take_shown_icons()
    {
        return std::exchange(context_.shown_icons, {});
    }
    const std::vector<std::string> &square_icons() const
    {
        return context_.square_icons;
    }
    std::vector<std::string> take_new_squares()
    {
        return std::exchange(context_.new_squares, {});
    }
    // Picture files the designs show small now (Context::thumbs).
    const std::vector<std::string> &thumbs() const
    {
        return context_.thumbs;
    }
    // The boot video asked for (Context::boot_preview), and what plays.
    int boot_preview() const
    {
        return context_.boot_preview;
    }
    void set_boot_preview(std::uint32_t texture, bool ended)
    {
        context_.boot_preview_texture = texture;
        context_.boot_preview_ended = ended;
    }
    // The disc picture the designs show now (Context::disc_wanted).
    const std::string &disc_wanted() const
    {
        return context_.disc_wanted;
    }
    void set_languages(std::vector<looks::Language> languages)
    {
        context_.languages = std::move(languages);
    }
    bool take_language_change()
    {
        return std::exchange(context_.language_changed, false);
    }
    // Titles the designs show large now (Context::sharp_icons).
    const std::vector<std::string> &sharp_icons() const
    {
        return context_.sharp_icons;
    }
    library::SharpSize sharp_size() const
    {
        return context_.sharp_size;
    }
    // True once since a design asked for the emulators to be scanned again.
    bool take_rescan_request()
    {
        return std::exchange(context_.rescan_requested, false);
    }
    void set_scanning(bool scanning)
    {
        context_.scanning = scanning;
    }
    const std::string &title_music() const
    {
        return context_.title_music;
    }
    bool take_custom_art_change()
    {
        return std::exchange(context_.custom_art_changed, false);
    }
    bool take_metadata_change()
    {
        return std::exchange(context_.metadata_changed, false);
    }
    bool take_metadata_refresh()
    {
        return std::exchange(context_.metadata_refresh, false);
    }
    bool take_grid_refresh()
    {
        return std::exchange(context_.grid_refresh, false);
    }
    std::vector<std::pair<std::string, std::string>> take_new_names()
    {
        return std::exchange(context_.new_names, {});
    }
    bool take_choices_change()
    {
        return std::exchange(context_.choices_changed, false);
    }

    void update(const InputFrame &input, float dt);
    // Queues this frame's layers; the caller presents them.
    void compose(gfx::Renderer &renderer);
    // Records the active design's frame without rendering it. A console draws
    // every frame; a tour on a PC only renders its pictures, so it calls this
    // on the other frames to keep draw-time work (lazy text layout) honest.
    void rehearse();

    // Sounds and rumble requested during the last update.
    const Feedback &feedback() const
    {
        return feedback_;
    }
    audio::SoundSet sound_set() const;
    gfx::Color accent() const;

    const Settings &settings() const
    {
        return settings_;
    }
    // True once after the settings changed: apply volumes, button swap, ...
    bool take_settings_changed();

    Telemetry &telemetry()
    {
        return telemetry_;
    }
    void set_square_systems(std::vector<std::string> systems)
    {
        context_.square_systems = std::move(systems);
    }
    void set_square_fallback(std::string fallback)
    {
        context_.square_fallback = std::move(fallback);
    }
    void set_network(looks::Network *network)
    {
        context_.network = network;
    }
    void set_key_page_url(std::string url)
    {
        context_.key_page_url = std::move(url);
    }
    void set_version(std::string version)
    {
        version_ = std::move(version);
        context_.version = version_;
    }

    // ---- for the tour and tests ----
    std::size_t concept_count() const
    {
        return concepts_.size();
    }
    std::size_t current() const
    {
        return current_;
    }
    const Concept &concept_at(std::size_t index) const
    {
        return *concepts_[index];
    }
    // animate = false switches at once (and still restarts the entrance).
    void show(std::size_t index, bool animate);
    void set_info_open(bool open);
    // Drops the switcher banner at once (the tour keeps it out of pictures).
    void hide_banner()
    {
        banner_ = 0.0f;
        banner_show_.snap(0.0f);
    }
    bool transitioning() const
    {
        return transition_.running;
    }

    ~Shell();
    Shell(const Shell &) = delete;
    Shell &operator=(const Shell &) = delete;

  private:
    void record(Frame &frame, const Concept &design, float opacity, float dx, float scale);
    // A large picture read and decoded on a thread of its own (a 4K PNG
    // takes a while), then uploaded by compose().
    struct PictureLoad
    {
        std::thread worker;
        std::atomic<bool> busy{false};
        std::atomic<bool> cancel{false}; // another picture is wanted: the worker stops
        std::mutex mutex;
        std::string decoding; // the path the worker was asked for
        library::Image image; // what it made, waiting for compose()
        std::string made;     // ... and for which request
        bool ready = false;
        std::string shown;         // the request the texture holds
        std::uint32_t retired = 0; // freed a frame later: lists may still use it
    };
    void load_picture(PictureLoad &load, const std::string &path, int size);
    // Uploads what was made.
    void upload_picture(PictureLoad &load, gfx::Renderer &renderer, std::uint32_t *texture,
                        float *aspect);
    void load_backdrop();
    void upload_backdrop(gfx::Renderer &renderer);
    void draw_chrome();
    void save_settings();

    // fonts_ in a design's own face, while it runs or draws.
    void wear(const Concept &design)
    {
        fonts_ = ui::with_face(kit_fonts_, design.info().face);
    }

    const ui::Fonts kit_fonts_;
    ui::Fonts fonts_; // what Context::fonts is
    std::string data_root_;
    Settings settings_;
    Telemetry telemetry_;
    Context context_;
    std::vector<std::unique_ptr<Concept>> concepts_;
    std::size_t current_ = 0;
    std::size_t previous_ = 0;
    int direction_ = 1;
    tween::Timer transition_;
    Frame frames_[2];
    gfx::DrawList chrome_;
    Feedback feedback_;
    gfx::DrawList ground_; // the flat colours behind the looks
    std::string version_;
    float banner_ = 0.0f; // seconds the switcher banner stays up
    tween::Spring banner_show_;
    bool info_open_ = false;
    float help_shown_ = 0.0f;      // 0 to 1 at an even pace
    bool settings_changed_ = true; // applied once at start-up
    float save_delay_ = 0.0f;      // > 0: a save is pending
    bool welcomed_ = false;
    // The picture Context::backdrop_path names.
    PictureLoad backdrop_;
};

} // namespace hui::app
