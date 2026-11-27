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

/* interface header */
#include "HUDDialog.h"

// local interface headers
#include "HUDuiControl.h"
#include "HUDui.h"
#include "FontManager.h"

HUDDialog::HUDDialog() : focus(NULL)
{
    height = width = 0;
}

HUDDialog::~HUDDialog()
{
    // delete all controls left on list
    const int count = list.size();
    for (int i = 0; i < count; i++)
        delete list[i];
}

void            HUDDialog::render()
{
    const int count = list.size();
    for (int i = 0; i < count; i++)
        list[i]->render();
}

void            HUDDialog::resize(int _width, int _height)
{
    width     = _width;
    height    = _height;
}

HUDuiControl*       HUDDialog::getFocus() const
{
    return focus;
}

void            HUDDialog::setFocus(HUDuiControl* _focus)
{
    focus = _focus;
}

void HUDDialog::initNavigation(std::vector<HUDuiControl*> &listHUD,
                               int start, int end)
{
    int i;
    const int count = listHUD.size();

    for (i = 0; i < start; i++)
    {
        listHUD[i]->setNext(listHUD[i]);
        listHUD[i]->setPrev(listHUD[i]);
    }

    if (start < end)
    {
        listHUD[start]->setNext(listHUD[start+1]);
        listHUD[start]->setPrev(listHUD[end]);
        for (i = start+1; i < end; i++)
        {
            listHUD[i]->setNext(listHUD[i+1]);
            listHUD[i]->setPrev(listHUD[i-1]);
        }
        listHUD[end]->setNext(listHUD[start]);
        listHUD[end]->setPrev(listHUD[end-1]);
    }

    for (i = end+1; i < count; i++)
    {
        listHUD[i]->setNext(listHUD[i]);
        listHUD[i]->setPrev(listHUD[i]);
    }

    setFocus(listHUD[start]);
}

// Menus are vertical lists, so hit-test by row: each control occupies the
// band from a bit below its baseline to the top of its text.
static bool rowContains(const HUDuiControl* c, float py, float& distance)
{
    if (c->getFontFace() < 0)
        return false;
    const float h = FontManager::instance().getStrHeight(c->getFontFace(), c->getFontSize(), " ");
    if (py < c->getY() - 0.3f * h || py > c->getY() + 1.0f * h)
        return false;
    distance = fabsf(py - (c->getY() + 0.35f * h));
    return true;
}

bool                HUDDialog::isTitleAt(float px, float py) const
{
    (void)px;
    if (list.empty())
        return false;
    const HUDuiControl* title = list[0];
    float dist;
    return title->getNext() == title && title != focus && rowContains(title, py, dist);
}

bool                HUDDialog::isPointerTarget(const HUDuiControl* c) const
{
    return (c->getNext() != c) || (c == focus);
}

void                HUDDialog::pointerSelect(HUDuiControl* c)
{
    HUDui::setFocus(c);
}

HUDuiControl*       HUDDialog::getControlAt(float px, float py) const
{
    HUDuiControl* best = NULL;
    float bestDist = 0.0f;
    for (std::vector<HUDuiControl*>::const_iterator it = list.begin(); it != list.end(); ++it)
    {
        HUDuiControl* c = *it;
        float dist;
        if (!isPointerTarget(c) || !rowContains(c, py, dist))
            continue;
        if (!best || dist < bestDist)
        {
            best = c;
            bestDist = dist;
        }
    }
    (void)px;
    return best;
}

// Local Variables: ***
// mode: C++ ***
// tab-width: 4 ***
// c-basic-offset: 4 ***
// indent-tabs-mode: nil ***
// End: ***
// ex: shiftwidth=4 tabstop=4
