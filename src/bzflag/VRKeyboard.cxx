/* bzflag
 * Copyright (c) 1993-2026 Tim Riker
 *
 * This package is free software;  you can redistribute it and/or
 * modify it under the terms of the license found in the file
 * named COPYING that should have accompanied this file.
 *
 * THIS PACKAGE IS PROVIDED ``AS IS'' AND WITHOUT ANY EXPRESS OR
 * IMPLIED WARRANTIES, INCLUDING, WITHOUT LIMITATION, THE IMPLIED
 * WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE.
 */

// interface header
#include "VRKeyboard.h"

#ifdef HAVE_OPENXR

// common headers
#include "bzfgl.h"
#include "FontManager.h"
#include "OpenGLGState.h"

// local headers
#include "MainMenu.h"

#include <string.h>
#include <algorithm>

VRKeyboard::VRKeyboard() : recipientRow(false), selectedRecipient(0), shift(false),
    left(0.0f), top(0.0f), unit(1.0f), windowHeight(0), columns(14.0f), rows(5.0f)
{
    // recipient buttons, a row above the keys (row -1, see setRecipientRow())
    static const struct
    {
        char id;
        const char* label;
    } recipients[] =
    {
        { ToAll, "All" }, { ToTeam, "Team" }, { ToAdmin, "Admin" }, { ToPlayer, "Player >" }
    };
    for (int i = 0; i < 4; i++)
    {
        addKey(Recipient, recipients[i].label, 3.5f * i, -1.0f, 3.5f);
        keys.back().lower = keys.back().upper = recipients[i].id;
    }
    // a US layout; the second string is the shifted row
    addRow(0.0f, 0.0f, "1234567890-=", "!@#$%^&*()_+");
    addKey(Backspace, "<--", 12.0f, 0.0f, 2.0f);
    addRow(0.5f, 1.0f, "qwertyuiop[]\\", "QWERTYUIOP{}|");
    addRow(1.0f, 2.0f, "asdfghjkl;'", "ASDFGHJKL:\"");
    addKey(Enter, "Enter", 12.0f, 2.0f, 2.0f);
    addKey(None, "Shift", 0.0f, 3.0f, 2.0f);           // toggles shift
    addRow(2.0f, 3.0f, "zxcvbnm,./", "ZXCVBNM<>?");
    addKey(None, "Shift", 12.0f, 3.0f, 2.0f);
    addKey(Close, "Close", 0.0f, 4.0f, 2.5f);
    addKey(Character, "", 2.5f, 4.0f, 7.5f);             // space bar
    keys.back().lower = keys.back().upper = ' ';
    addKey(Left, "<", 10.0f, 4.0f, 2.0f);
    addKey(Right, ">", 12.0f, 4.0f, 2.0f);
}

void VRKeyboard::addRow(float x, float y, const char* lower, const char* upper)
{
    const size_t n = strlen(lower);
    for (size_t i = 0; i < n; i++)
    {
        Key key = { Character, lower[i], upper[i], "", x + (float)i, y, 1.0f };
        keys.push_back(key);
    }
}

void VRKeyboard::addKey(Action action, const char* label, float x, float y, float w)
{
    Key key = { action, 0, 0, label, x, y, w };
    keys.push_back(key);
}

void VRKeyboard::setRecipientRow(bool shown)
{
    recipientRow = shown;
    rows = shown ? 6.0f : 5.0f;
}

void VRKeyboard::layout(int windowWidth, int _windowHeight, bool atTop)
{
    windowHeight = _windowHeight;
    // 85% of the window width, keys a bit wider than high
    unit = 0.85f * (float)windowWidth / columns;
    const float height = rows * unit * 0.8f;
    left = 0.5f * ((float)windowWidth - columns * unit);
    top = atTop ? 0.03f * windowHeight : (float)windowHeight - height - 0.03f * windowHeight;
}

void VRKeyboard::layoutPanel(int panelWidth, int panelHeight)
{
    windowHeight = panelHeight;
    // as big as fits, with the background padding (0.15 units) inside
    const float byWidth = (float)panelWidth / (columns + 0.3f);
    const float byHeight = (float)panelHeight / (rows * 0.8f + 0.3f);
    unit = std::min(byWidth, byHeight);
    left = 0.5f * ((float)panelWidth - columns * unit);
    top = 0.5f * ((float)panelHeight - rows * unit * 0.8f);
}

void VRKeyboard::keyRect(const Key& key, float& x0, float& y0, float& x1, float& y1) const
{
    const float gap = 0.06f * unit;
    // with the recipient row (y = -1) everything moves down a row
    const float y = recipientRow ? key.y + 1.0f : key.y;
    x0 = left + key.x * unit + gap;
    x1 = left + (key.x + key.w) * unit - gap;
    y0 = top + y * unit * 0.8f + gap;
    y1 = top + (y + 1.0f) * unit * 0.8f - gap;
}

bool VRKeyboard::contains(int x, int y) const
{
    return x >= left && x < left + columns * unit &&
           y >= top && y < top + rows * unit * 0.8f;
}

int VRKeyboard::keyAt(int x, int y) const
{
    for (size_t i = 0; i < keys.size(); i++)
    {
        if (!isShown(keys[i]))
            continue;
        float x0, y0, x1, y1;
        keyRect(keys[i], x0, y0, x1, y1);
        if (x >= x0 && x < x1 && y >= y0 && y < y1)
            return (int)i;
    }
    return -1;
}

VRKeyboard::Action VRKeyboard::press(int x, int y, char& c)
{
    const int index = keyAt(x, y);
    if (index < 0)
        return None;
    const Key& key = keys[index];
    if (key.action == None)        // shift
    {
        shift = !shift;
        return None;
    }
    if (key.action == Recipient)
        c = key.lower;
    if (key.action == Character)
    {
        c = shift ? key.upper : key.lower;
        shift = false;             // one shifted character, like a phone
    }
    return key.action;
}

void VRKeyboard::render(int pointerX, int pointerY, bool pointerValid) const
{
    const int hovered = pointerValid ? keyAt(pointerX, pointerY) : -1;
    const float h = (float)windowHeight;   // GL y goes up: flip

    OpenGLGState::resetState();
    glDisable(GL_TEXTURE_2D);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);

    // background
    const float pad = 0.15f * unit;
    glColor4f(0.05f, 0.05f, 0.08f, 0.9f);
    glRectf(left - pad, h - (top + rows * unit * 0.8f + pad),
            left + columns * unit + pad, h - (top - pad));

    // keys
    for (size_t i = 0; i < keys.size(); i++)
    {
        if (!isShown(keys[i]))
            continue;
        float x0, y0, x1, y1;
        keyRect(keys[i], x0, y0, x1, y1);
        const bool isShift = (keys[i].action == None);
        const bool isSelected = (keys[i].action == Recipient &&
                                 keys[i].lower == selectedRecipient);
        if ((int)i == hovered)
            glColor4f(0.45f, 0.55f, 0.75f, 1.0f);
        else if ((isShift && shift) || isSelected)
            glColor4f(0.35f, 0.45f, 0.30f, 1.0f);
        else if (keys[i].action == Recipient)
            glColor4f(0.16f, 0.20f, 0.28f, 1.0f);
        else
            glColor4f(0.22f, 0.22f, 0.26f, 1.0f);
        glRectf(x0, h - y1, x1, h - y0);
    }

    // labels: white, not dimmed (the menu behind may be)
    OpenGLGState::resetState();
    FontManager& fm = FontManager::instance();
    fm.setOpacity(1.0f);
    fm.setDarkness(1.0f);
    glColor4f(1.0f, 1.0f, 1.0f, 1.0f);
    const int face = MainMenu::getFontFace();
    for (size_t i = 0; i < keys.size(); i++)
    {
        const Key& key = keys[i];
        if (!isShown(key))
            continue;
        std::string label = key.label;
        if (key.action == Character && key.lower != ' ')
            label = std::string(1, shift ? key.upper : key.lower);
        if (label.empty())
            continue;
        float x0, y0, x1, y1;
        keyRect(key, x0, y0, x1, y1);
        // characters at a fixed size, longer labels shrunk to fit the key
        float size = 0.30f * unit;
        float width = fm.getStrLength(face, size, label);
        const float maxWidth = 0.8f * (x1 - x0);
        if (width > maxWidth)
        {
            size *= maxWidth / width;
            width = maxWidth;
        }
        // center capital letters / digits vertically in the key. Measured
        // with the menu font: they are about 1.08 * size high, starting
        // about 0.35 * size above the y passed to drawString()
        const float capHeight = 1.08f * size;
        const float x = 0.5f * (x0 + x1) - 0.5f * width;
        const float y = h - y1 + 0.5f * ((y1 - y0) - capHeight) - 0.35f * size;
        glColor4f(1.0f, 1.0f, 1.0f, 1.0f);
        fm.drawString(x, y, 0.0f, face, size, label);
    }
    OpenGLGState::resetState();
}

#endif // HAVE_OPENXR

// Local Variables: ***
// mode: C++ ***
// tab-width: 4 ***
// c-basic-offset: 4 ***
// indent-tabs-mode: nil ***
// End: ***
// ex: shiftwidth=4 tabstop=4
