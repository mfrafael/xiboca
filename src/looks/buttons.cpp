// Dashboard looks - The controller's buttons by name, the Xbox way or the PlayStation way.
// Copyright (C) 2026 mfrafael
// SPDX-License-Identifier: GPL-3.0-or-later

#include "looks/buttons.hpp"

#include "core/i18n.hpp"
#include "ui/glyphs.hpp"

#include <algorithm>
#include <cstdint>

namespace hui::looks
{

const char *button_name(const Settings &settings, Pad button)
{
    const bool xbox = settings.xbox_glyphs;
    switch (button)
    {
    case Pad::confirm:
        return xbox ? "A" : i18n::marked("Cross");
    case Pad::back:
        return xbox ? "B" : i18n::marked("Circle");
    case Pad::page_prev:
        return xbox ? "LB" : "L1";
    case Pad::page_next:
        return xbox ? "RB" : "R1";
    case Pad::jump_prev:
        return xbox ? "LT" : "L2";
    case Pad::jump_next:
        return xbox ? "RT" : "R2";
    case Pad::l3:
        return xbox ? "LS" : "L3";
    case Pad::r3:
        return xbox ? "RS" : "R3";
    case Pad::options:
        return xbox ? "Start" : "Options";
    case Pad::square:
        return xbox ? "X" : i18n::marked("Square");
    case Pad::triangle:
        return xbox ? "Y" : i18n::marked("Triangle");
    }
    return "";
}

bool draw_face(gfx::DrawList &list, const ui::Fonts &fonts, const Settings &settings, Pad button,
               const gfx::Rect &at, bool lit, float fill)
{
    if (settings.xbox_glyphs)
        return false;
    ui::Button face = ui::Button::cross;
    switch (button)
    {
    case Pad::back:
        face = ui::Button::circle;
        break;
    case Pad::square:
        face = ui::Button::square;
        break;
    case Pad::triangle:
        face = ui::Button::triangle;
        break;
    default:
        break;
    }
    ui::GlyphStyle style = ui::GlyphStyle::dark();
    if (!lit)
    {
        // The Xbox pictures' unlit buttons are grey: the face without its colour.
        style.tinted_faces = false;
        for (gfx::Color *color : {&style.body, &style.edge, &style.ink})
            color->a *= 0.55f;
    }
    const float size = std::min(at.w, at.h) * fill;
    const float x = at.x + (at.w - ui::button_width(face, size)) / 2.0f;
    ui::draw_button(list, fonts, style, face, x, at.y + at.h / 2.0f, size);
    return true;
}

float draw_hint_button(gfx::DrawList &list, const ui::Fonts &fonts, const Settings &settings,
                       Pad button, float x, float cy, float height)
{
    if (!settings.xbox_glyphs && button != Pad::l3 && button != Pad::r3)
    {
        ui::Button mark = ui::Button::cross;
        switch (button)
        {
        case Pad::confirm:
        case Pad::l3:
        case Pad::r3:
            break;
        case Pad::back:
            mark = ui::Button::circle;
            break;
        case Pad::page_prev:
            mark = ui::Button::l1;
            break;
        case Pad::page_next:
            mark = ui::Button::r1;
            break;
        case Pad::jump_prev:
            mark = ui::Button::l2;
            break;
        case Pad::jump_next:
            mark = ui::Button::r2;
            break;
        case Pad::options:
            mark = ui::Button::options;
            break;
        case Pad::square:
            mark = ui::Button::square;
            break;
        case Pad::triangle:
            mark = ui::Button::triangle;
            break;
        }
        ui::draw_button(list, fonts, ui::GlyphStyle::dark(), mark, x, cy, height);
        return ui::button_width(mark, height);
    }
    const char *name = button_name(settings, button);
    const ui::FontRef &bold = fonts.semibold;
    std::uint32_t colour = 0;
    switch (button)
    {
    case Pad::confirm:
        colour = 0x5fb91e;
        break;
    case Pad::back:
        colour = 0xd23a2a;
        break;
    case Pad::square:
        colour = 0x2f7fd8;
        break;
    case Pad::triangle:
        colour = 0xf0b400;
        break;
    default:
        break;
    }
    if (colour != 0)
    {
        // The 360's face button: a dark rim round the coloured cap, the
        // letter in white.
        const float r = height / 2.0f;
        list.circle(x + r, cy, r, gfx::Color::rgb(0x1a1c20));
        list.circle(x + r, cy, r * 0.84f, gfx::Color::rgb(colour));
        if (bold.font != nullptr)
            ui::text(list, bold, name, x + r, cy + height * 0.2f, height * 0.58f,
                     gfx::Color::rgb(0xffffff), gfx::Align::center);
        return height;
    }
    // LB, RB, LT, RT and Start: a key cap with the name on it.
    const float size = height * 0.5f;
    float w = height * 1.45f;
    if (bold.font != nullptr)
        w = std::max(w, bold.measure(name, size) + height * 0.7f);
    const gfx::Rect cap = {x, cy - height / 2.0f, w, height};
    list.rounded_rect(cap, height * 0.38f, gfx::Color::rgb(0xd8dbe0, 0.95f));
    list.rounded_rect({cap.x + 1.5f, cap.y + 1.5f, cap.w - 3.0f, cap.h - 3.0f}, height * 0.34f,
                      gfx::Color::rgb(0x2b2e33));
    if (bold.font != nullptr)
        ui::text(list, bold, name, x + w / 2.0f, cy + size * 0.36f, size, gfx::Color::rgb(0xffffff),
                 gfx::Align::center);
    return w;
}

} // namespace hui::looks
