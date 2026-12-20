// Dashboard looks - What the looks show: the console's titles, or invented ones.
// Copyright (C) 2026 mfrafael
// SPDX-License-Identifier: GPL-3.0-or-later

#include "looks/content.hpp"

#include "core/i18n.hpp"
#include "looks/endless.hpp"
#include "looks/more.hpp"
#include "looks/order.hpp"

#include "core/save_file.hpp"
#include "library/emulators.hpp"
#include "library/library.hpp"

#include <algorithm>
#include <tuple>
#include <utility>
#include <cmath>

namespace hui::looks
{

namespace
{

// Xbox 360 covers, and most box art of the emulated consoles, are portrait.
constexpr float kPortrait = 0.72f;
Entry tile(const char *title, Role role, const char *detail)
{
    Entry entry;
    entry.title = i18n::tr(title);
    entry.role = role;
    entry.detail = i18n::tr(detail);
    return entry;
}

Section tiles_section(const char *label, Kind kind, std::vector<Entry> entries)
{
    Section section;
    section.label = i18n::tr(label);
    section.kind = kind;
    section.entries = std::move(entries);
    return section;
}

Section picture_section(const char *label, Kind kind, float aspect)
{
    Section section;
    section.label = i18n::tr(label);
    section.kind = kind;
    section.pictures = true;
    section.aspect = aspect;
    return section;
}

} // namespace

namespace
{

// A title's code and its line of facts (Entry::code, Entry::facts).
void describe(Entry &entry, const library::Title &title)
{
    std::string platform;
    if (title.is_rom())
    {
        platform = system_console(title.system);
        entry.code = platform;
    }
    else
    {
        entry.code = title.id;
        if (title.id.rfind("PPSA", 0) == 0)
            platform = "PlayStation 5";
        else if (title.id.rfind("CUSA", 0) == 0)
            platform = "PlayStation 4";
    }
    entry.platform = platform;
    for (const std::string *part : {&std::as_const(platform), &title.year, &title.maker})
    {
        if (part->empty())
            continue;
        entry.facts += (entry.facts.empty() ? "" : " \xC2\xB7 ") + *part;
    }
}

} // namespace

std::vector<Section> sections(const app::Context &context)
{
    std::vector<Section> all;
    const std::vector<library::Title> &titles = context.library.titles;
    // Each channel in the player's order (looks/order.hpp, R3).
    Section favourites = picture_section(i18n::marked("Favorites"), Kind::favourites, 1.0f);
    // Portrait, as the covers LaunchBox has for them, unless the player
    // shows PS5 or PS4 games square: then all of it (owner, 2026-12-13).
    const auto square = [&context](const char *system)
    {
        return std::find(context.square_systems.begin(), context.square_systems.end(), system) !=
               context.square_systems.end();
    };
    Section games = picture_section(i18n::marked("Game Library"), Kind::games,
                                    square("PS5") || square("PS4") ? 1.0f : kPortrait);
    // Games for the emulators, one system at a time (L1/R1,
    // looks/systems.hpp). Kind::retro inside, "Emulators" on screen.
    Section retro = picture_section(i18n::marked("Emulators"), Kind::retro, kPortrait);
    std::vector<std::pair<std::string, Entry>> retro_all;
    Section apps = picture_section(i18n::marked("Apps"), Kind::apps, 1.0f);
    // What the player hid: there only, last, to be shown again from More.
    Section hidden = picture_section(i18n::marked("Hidden"), Kind::hidden, 1.0f);
    for (std::size_t i = 0; i < titles.size(); ++i)
    {
        const library::Title &title = titles[i];
        if (system_off(context.library, title))
            continue;
        Entry entry;
        entry.title = title.name;
        entry.title_at = static_cast<int>(i);
        describe(entry, title);
        if (is_hidden(context.library, title.id))
        {
            hidden.entries.push_back(entry);
            continue;
        }
        // A favourite shows in Favorites and in its own channel too.
        if (is_favourite(context.library, title.id))
            favourites.entries.push_back(entry);
        // Where the player put it (Square, Move to), else by what it is.
        switch (channel_of(context.library, title))
        {
        case Kind::retro:
            // Game Boy games share the Game Boy Color's shelf, as in ORION.
            retro_all.emplace_back(
                title.is_rom() ? library::shelf_system(title.system) : std::string(), entry);
            break;
        case Kind::games:
            games.entries.push_back(entry);
            break;
        default:
            apps.entries.push_back(entry);
            break;
        }
    }
    for (const auto &[system, entry] : retro_all)
    {
        if (std::find(retro.systems.begin(), retro.systems.end(), system) == retro.systems.end())
            retro.systems.push_back(system);
    }
    std::sort(retro.systems.begin(), retro.systems.end(),
              [](const std::string &a, const std::string &b)
              {
                  // By maker, then console (Nintendo GameCube before Sega).
                  const auto order = [](const std::string &s)
                  { return std::pair{system_maker(s), system_console(s)}; };
                  return order(a) < order(b);
              });
    if (!retro.systems.empty())
    {
        const auto shown =
            std::find(retro.systems.begin(), retro.systems.end(), context.retro_system);
        retro.system_at =
            shown == retro.systems.end() ? 0 : static_cast<int>(shown - retro.systems.begin());
        const std::string &system = retro.systems[static_cast<std::size_t>(retro.system_at)];
        retro.label = system_label(system);
        // A system the player shows square (Settings, Metadata).
        if (std::find(context.square_systems.begin(), context.square_systems.end(), system) !=
            context.square_systems.end())
            retro.aspect = 1.0f;
        for (const auto &[of, entry] : retro_all)
        {
            if (of == system)
                retro.entries.push_back(entry);
        }
    }
    const Order order = order_of(context.settings.title_order);
    for (Section *section : {&favourites, &games, &retro, &apps, &hidden})
    {
        sort_entries(context.library, order, section->entries);
        if (!section->entries.empty())
            all.push_back(std::move(*section));
    }
    all.push_back(
        // "Settings", not "System Settings": the console has those.
        tiles_section(i18n::marked("Settings"), Kind::settings,
                      {tile(i18n::marked("Dashboard"), Role::dashboard,
                            i18n::marked("Choose the dashboard you use")),
                       tile(i18n::marked("Metadata"), Role::metadata,
                            i18n::marked("Where covers, discs and names come from")),
                       tile(i18n::marked("Emulators"), Role::emulators,
                            i18n::marked("The systems shown and what plays them")),
                       tile(i18n::marked("Game Locations"), Role::locations,
                            i18n::marked("Where your games are kept")),
                       tile(i18n::marked("Sound"), Role::sound,
                            i18n::marked("Music, effects and menu sounds")),
                       tile(i18n::marked("System"), Role::system,
                            i18n::marked("Boot video, controller buttons and language"))}));
    return all;
}

bool square_tiles(const Section &section)
{
    return (section.kind == Kind::retro || section.kind == Kind::games) && section.aspect >= 1.0f;
}

float cover_shape(const app::Context &context, const Section &section)
{
    if (section.aspect >= 1.0f)
        return 1.0f;
    std::vector<float> shapes;
    for (const Entry &entry : section.entries)
    {
        const Art art = art_of(context, entry);
        if (art.texture != 0)
            shapes.push_back(art.aspect);
    }
    if (shapes.empty())
        return section.aspect;
    std::sort(shapes.begin(), shapes.end());
    const std::size_t half = shapes.size() / 2;
    const float middle =
        shapes.size() % 2 == 1 ? shapes[half] : (shapes[half - 1] + shapes[half]) / 2.0f;
    return std::clamp(middle, 0.5f, 1.6f);
}

std::string shape_system(const library::Title &title)
{
    if (title.is_rom())
        return library::shelf_system(title.system);
    if (title.category != library::Category::game)
        return "";
    return library::platform_name(title.platform);
}

std::string shape_label(const std::string &system)
{
    if (system == "PS5")
        return "PlayStation 5";
    if (system == "PS4")
        return "PlayStation 4";
    return system_label(system);
}

namespace
{

// The maker and the console of a libretro name, as shown.
std::pair<std::string, std::string> maker_and_console(const std::string &system)
{
    if (system.empty())
        return {"", i18n::tr("Console")};
    if (system == "MAME")
        return {"Arcade", "MAME"};
    if (system.rfind("FBNeo", 0) == 0)
        return {"Arcade", "FBNeo"};
    if (system == "The 3DO Company - 3DO")
        return {"3DO", "3DO"};
    const std::size_t dash = system.find(" - ");
    if (dash == std::string::npos)
        return {"", system};
    std::string console = system.substr(dash + 3);
    // "Mega Drive - Genesis": one console under two names.
    for (std::size_t at = console.find(" - "); at != std::string::npos;
         at = console.find(" - ", at))
        console.replace(at, 3, " / ");
    return {system.substr(0, dash), console};
}

} // namespace

std::string system_maker(const std::string &system)
{
    return maker_and_console(system).first;
}

std::string system_console(const std::string &system)
{
    return maker_and_console(system).second;
}

std::string system_label(const std::string &system)
{
    const auto [maker, console] = maker_and_console(system);
    if (maker.empty() || console.rfind(maker, 0) == 0)
        return console;
    return maker + " " + console;
}

namespace
{

// What names an entry across looks: its title's ID, or an invented game's name.
std::string key_of(const app::Context &context, const Entry &entry)
{
    const std::vector<library::Title> &titles = context.library.titles;
    if (entry.title_at >= 0 && static_cast<std::size_t>(entry.title_at) < titles.size())
        return titles[static_cast<std::size_t>(entry.title_at)].id;
    return entry.title;
}

} // namespace

void note_place(app::Context &context, const std::vector<Section> &all,
                const std::vector<int> &index, int active)
{
    if (active < 0 || static_cast<std::size_t>(active) >= all.size() ||
        static_cast<std::size_t>(active) >= index.size())
        return;
    const Section &section = all[static_cast<std::size_t>(active)];
    context.place_kind = static_cast<int>(section.kind);
    const int at = index[static_cast<std::size_t>(active)];
    context.place_title = at >= 0 && static_cast<std::size_t>(at) < section.entries.size()
                              ? key_of(context, section.entries[static_cast<std::size_t>(at)])
                              : std::string();
}

bool refresh(const app::Context &context, int &generation, std::vector<Section> &all,
             std::vector<int> &index, int &active, bool to_place)
{
    if (context.library.generation == generation)
        return false;
    // The library itself changed (not the order, which starts over): the
    // title in focus stays in focus where it now is.
    const bool follow = generation >= 0;
    generation = context.library.generation;
    const bool had = !all.empty() && active >= 0 && static_cast<std::size_t>(active) < all.size();
    const Kind open = had ? all[static_cast<std::size_t>(active)].kind : Kind::games;
    std::vector<std::pair<Kind, int>> places;
    for (std::size_t i = 0; i < all.size() && i < index.size(); ++i)
        places.emplace_back(all[i].kind, index[i]);
    all = sections(context);
    index.assign(all.size(), 0);
    active = 0;
    for (std::size_t i = 0; i < all.size(); ++i)
    {
        for (const auto &[kind, place] : places)
        {
            if (kind == all[i].kind)
                index[i] = place;
        }
        const int last = std::max(0, static_cast<int>(all[i].entries.size()) - 1);
        index[i] = std::clamp(index[i], 0, last);
        if (had && all[i].kind == open)
            active = static_cast<int>(i);
    }
    if ((!to_place && !follow) || context.place_kind < 0)
        return true;
    for (std::size_t i = 0; i < all.size(); ++i)
    {
        if (static_cast<int>(all[i].kind) != context.place_kind)
            continue;
        if (to_place)
            active = static_cast<int>(i);
        for (std::size_t e = 0; e < all[i].entries.size(); ++e)
        {
            if (key_of(context, all[i].entries[e]) == context.place_title)
                index[i] = static_cast<int>(e);
        }
        break;
    }
    return true;
}

namespace
{

// The copy every title keeps, 256 pixels a side.
Art small_art(const library::Title &title)
{
    Art art;
    art.texture = title.texture;
    art.blur = title.blur_texture;
    if (title.icon_width > 0 && title.icon_height > 0)
        art.aspect = static_cast<float>(title.icon_width) / static_cast<float>(title.icon_height);
    return art;
}

} // namespace

Art art_of(const app::Context &context, const Entry &entry)
{
    Art art;
    const std::vector<library::Title> &titles = context.library.titles;
    if (entry.title_at < 0 || static_cast<std::size_t>(entry.title_at) >= titles.size())
        return art;
    const library::Title &title = titles[static_cast<std::size_t>(entry.title_at)];
    // A tile shown large has a sharp copy while it is (want_sharp).
    if (title.sharp_texture != 0 && title.sharp_width > 0 && title.sharp_height > 0)
    {
        art.texture = title.sharp_texture;
        art.aspect = static_cast<float>(title.sharp_width) / static_cast<float>(title.sharp_height);
        art.blur = title.blur_texture;
        return art;
    }
    return small_art(title);
}

namespace
{

// The part of a picture (its uv, its shape) that fills a frame: its middle.
gfx::Rect filling_uv(gfx::Rect uv, float aspect, const gfx::Rect &frame)
{
    const float shape = frame.w / frame.h;
    if (aspect < shape)
    {
        const float part = aspect / shape;
        uv.y += uv.h * (1.0f - part) / 2.0f;
        uv.h *= part;
    }
    else
    {
        const float part = shape / aspect;
        uv.x += uv.w * (1.0f - part) / 2.0f;
        uv.w *= part;
    }
    return uv;
}

} // namespace

void draw_backing(gfx::DrawList &list, const Art &art, const gfx::Rect &frame)
{
    if (frame.w <= 0.0f || frame.h <= 0.0f)
        return;
    list.push_clip(frame);
    if (art.blur != 0)
    {
        // The soft copy, stretched: the GPU's filtering of a 32-pixel blur
        // is the blur. A little wider than the frame, so its edges, where
        // the blur fades, stay out of sight.
        const float reach = std::max(frame.w, frame.h) * 0.06f;
        const gfx::Rect wide{frame.x - reach, frame.y - reach, frame.w + reach * 2.0f,
                             frame.h + reach * 2.0f};
        list.image(art.blur, wide, filling_uv(gfx::kFullUv, art.aspect, wide),
                   gfx::Color::rgb(0xffffff));
        list.rounded_rect(frame, 0.0f, gfx::Color::rgb(0x000000, 0.35f));
    }
    else if (art.texture != 0)
    {
        // No soft copy (a small copy of a picture): the filling copy
        // drawn again a little off in eight directions, faint, then a veil.
        const gfx::Rect uv = filling_uv(art.uv, art.aspect, frame);
        const float reach = std::max(frame.w, frame.h) * 0.035f;
        const gfx::Rect wide{frame.x - reach, frame.y - reach, frame.w + reach * 2.0f,
                             frame.h + reach * 2.0f};
        list.image(art.texture, wide, uv, gfx::Color::rgb(0xffffff));
        for (int i = 0; i < 8; ++i)
        {
            static constexpr float kDx[] = {1, 1, 0, -1, -1, -1, 0, 1};
            static constexpr float kDy[] = {0, 1, 1, 1, 0, -1, -1, -1};
            const gfx::Rect moved{wide.x + kDx[i] * reach, wide.y + kDy[i] * reach, wide.w, wide.h};
            list.image(art.texture, moved, uv, gfx::Color::rgb(0xffffff, 0.3f));
        }
        list.rounded_rect(frame, 0.0f, gfx::Color::rgb(0x000000, 0.5f));
    }
    else
        list.rounded_rect(frame, 0.0f, gfx::Color::rgb(0x1d2420));
    list.pop_clip();
}

void draw_framed(gfx::DrawList &list, const Art &art, const gfx::Rect &frame)
{
    if (art.texture == 0 || frame.w <= 0.0f || frame.h <= 0.0f)
        return;
    const gfx::Rect shown = fit(frame, art.aspect);
    if (shown.w >= frame.w - 0.5f && shown.h >= frame.h - 0.5f)
    {
        list.image(art.texture, frame, art.uv, gfx::Color::rgb(0xffffff));
        return;
    }
    draw_backing(list, art, frame);
    // The picture itself, lifted a little off the ground.
    list.shadow(shown, 0.0f, std::max(frame.w, frame.h) * 0.03f, gfx::Color::rgb(0x000000, 0.6f));
    list.image(art.texture, shown, art.uv, gfx::Color::rgb(0xffffff));
}

gfx::Rect fit(const gfx::Rect &frame, float aspect)
{
    if (frame.h <= 0.0f || aspect <= 0.0f)
        return frame;
    const float shape = frame.w / frame.h;
    // Shapes within a few percent are the same shape: fill the frame.
    if (std::abs(shape - aspect) < 0.03f * shape)
        return frame;
    float w = frame.w;
    float h = w / aspect;
    if (h > frame.h)
    {
        h = frame.h;
        w = h * aspect;
    }
    return {frame.x + (frame.w - w) / 2.0f, frame.y + (frame.h - h) / 2.0f, w, h};
}

// The places first..last of a channel: those it has, or with `round` as many
// as it has, counted on past its ends (endless::wrap gives the title).
static std::pair<int, int> places(int first, int last, int count, bool round)
{
    if (round)
        return {first, std::min(last, first + count)};
    return {std::max(0, first), std::min(count, last)};
}

void want_icons(app::Context &context, const Section &section, int first, int last, bool round)
{
    const std::vector<library::Title> &titles = context.library.titles;
    const int count = static_cast<int>(section.entries.size());
    const auto [from, to] = places(first, last, count, round);
    for (int i = from; i < to; ++i)
    {
        const int at = section.entries[static_cast<std::size_t>(endless::wrap(i, count))].title_at;
        if (at < 0 || static_cast<std::size_t>(at) >= titles.size())
            continue;
        const library::Title &title = titles[static_cast<std::size_t>(at)];
        if (!title.is_rom())
            continue;
        context.shown_icons.push_back(at);
        if (title.texture == 0 && !title.icon.empty() && title.icon != title.unread_icon)
            context.wanted_icons.push_back(title.id);
    }
}

void want_sharp(app::Context &context, const Section &section, int first, int last, int focus,
                library::SharpSize size, bool round)
{
    std::vector<std::string> sharp;
    const std::vector<library::Title> &titles = context.library.titles;
    const int count = static_cast<int>(section.entries.size());
    if (round)
        focus = first + endless::wrap(focus - first, count); // its place in these
    if (round && last - first > count)
    {
        // Each once, those nearest the focus.
        first = std::max(first, focus - count / 2);
        last = first + count;
    }
    else
        std::tie(first, last) = places(first, last, count, round);
    const auto want = [&](int i)
    {
        if (i < first || i >= last)
            return;
        const int at = section.entries[static_cast<std::size_t>(endless::wrap(i, count))].title_at;
        if (at >= 0 && static_cast<std::size_t>(at) < titles.size())
            sharp.push_back(titles[static_cast<std::size_t>(at)].id);
    };
    if (section.pictures && first < last)
    {
        want(focus);
        for (int away = 1; focus + away < last || focus - away >= first; ++away)
        {
            want(focus + away);
            want(focus - away);
        }
    }
    context.sharp_size = size;
    if (sharp != context.sharp_icons)
        context.sharp_icons = std::move(sharp);
}

Art square_art_of(const app::Context &context, const Entry &entry)
{
    Art art = art_of(context, entry);
    const std::vector<library::Title> &titles = context.library.titles;
    if (entry.title_at < 0 || static_cast<std::size_t>(entry.title_at) >= titles.size())
        return art;
    const library::Title &title = titles[static_cast<std::size_t>(entry.title_at)];
    // Drawn small, so from the small copy: the sharp one would come out jagged.
    if (title.texture != 0)
        art = small_art(title);
    // The usual picture when it is square already (a package's icon).
    if (art.texture != 0 && std::abs(art.aspect - 1.0f) < 0.03f)
        return art;
    if (title.square_texture != 0 && title.square_width > 0 && title.square_height > 0)
    {
        Art square;
        square.texture = title.square_texture;
        square.aspect =
            static_cast<float>(title.square_width) / static_cast<float>(title.square_height);
        square.blur = title.blur_texture;
        return square;
    }
    // Nothing square: as the player chose (Settings, Cover shape). Blur
    // keeps the picture whole (the look draws its blur around it); stretch
    // fills the square with it; crop takes its middle.
    if (context.square_fallback == "stretch")
        art.aspect = 1.0f;
    else if (context.square_fallback == "crop" && art.texture != 0 && art.aspect > 0.0f)
    {
        if (art.aspect < 1.0f)
            art.uv = {0.0f, (1.0f - art.aspect) / 2.0f, 1.0f, art.aspect};
        else
            art.uv = {(1.0f - 1.0f / art.aspect) / 2.0f, 0.0f, 1.0f / art.aspect, 1.0f};
        art.aspect = 1.0f;
    }
    return art;
}

void want_square(app::Context &context, const Section &section, int first, int last, bool round)
{
    std::vector<std::string> square;
    const std::vector<library::Title> &titles = context.library.titles;
    const int count = static_cast<int>(section.entries.size());
    const auto [from, to] = places(first, last, count, round);
    for (int i = from; section.pictures && i < to; ++i)
    {
        const int at = section.entries[static_cast<std::size_t>(endless::wrap(i, count))].title_at;
        if (at >= 0 && static_cast<std::size_t>(at) < titles.size() &&
            !titles[static_cast<std::size_t>(at)].square_icon.empty())
            square.push_back(titles[static_cast<std::size_t>(at)].id);
    }
    if (square != context.square_icons)
        context.square_icons = std::move(square);
}

} // namespace hui::looks
