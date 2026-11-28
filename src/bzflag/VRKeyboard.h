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

/* VRKeyboard:
 *  On-screen keyboard for VR (no physical keyboard on a headset). It is
 *  drawn into the 2D interface and operated with the controller pointer.
 *  Window coordinates here have y going down (like mouse events).
 */

#ifndef BZF_VRKEYBOARD_H
#define BZF_VRKEYBOARD_H

#include "common.h"

#include <string>
#include <vector>

class VRKeyboard
{
public:
    enum Action { None, Character, Backspace, Left, Right, Enter, Close, Recipient };
    /** recipient buttons (chat only): the id returned in press()'s c */
    enum { ToAll = 'a', ToTeam = 't', ToAdmin = 'A', ToPlayer = 'p' };

    VRKeyboard();

    /** show the recipient buttons (a row above the keys) or not */
    void    setRecipientRow(bool shown);
    /** the recipient button shown as selected (0 for none) */
    void    setSelectedRecipient(char id)
    {
        selectedRecipient = id;
    }

    /** place the keyboard at the top or bottom of a window of this size */
    void    layout(int windowWidth, int windowHeight, bool atTop);
    /** fill a panel (an image of its own) of this size */
    void    layoutPanel(int panelWidth, int panelHeight);

    bool    contains(int x, int y) const;
    /** a click at x, y; for Character, c is the character to type */
    Action  press(int x, int y, char& c);

    /** draw it (GL window coordinates set up by the caller); the key
        under the pointer is highlighted */
    void    render(int pointerX, int pointerY, bool pointerValid) const;

private:
    struct Key
    {
        Action  action;
        char    lower, upper;   // for Character keys
        const char* label;      // for other keys
        float   x, y, w;        // in key units, from the top-left
    };
    void    addRow(float x, float y, const char* lower, const char* upper);
    void    addKey(Action action, const char* label, float x, float y, float w);
    int     keyAt(int x, int y) const;
    void    keyRect(const Key& key, float& x0, float& y0, float& x1, float& y1) const;

    bool    isShown(const Key& key) const
    {
        return key.action != Recipient || recipientRow;
    }

    std::vector<Key> keys;
    bool    recipientRow;
    char    selectedRecipient;
    bool    shift;
    float   left, top, unit;    // position and key size in pixels
    int     windowHeight;
    float   columns, rows;
};

#endif // BZF_VRKEYBOARD_H

// Local Variables: ***
// mode: C++ ***
// tab-width: 4 ***
// c-basic-offset: 4 ***
// indent-tabs-mode: nil ***
// End: ***
// ex: shiftwidth=4 tabstop=4
