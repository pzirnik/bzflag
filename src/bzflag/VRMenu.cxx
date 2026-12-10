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

#include "common.h"

/* interface header */
#include "VRMenu.h"

/* common implementation headers */
#include "FontManager.h"
#include "StateDatabase.h"
#include "TextUtils.h"

/* local implementation headers */
#include "MainMenu.h"
#include "HUDuiList.h"
#include "HUDuiLabel.h"

static HUDuiList* addList(std::vector<HUDuiControl*>& listHUD, int fontFace,
                          const char* label, const char* key,
                          std::initializer_list<const char*> values)
{
    HUDuiList* option = new HUDuiList;
    option->setFontFace(fontFace);
    option->setLabel(label);
    option->setCallback(VRMenu::callback, key);
    std::vector<std::string>& options = option->getList();
    for (const char* v : values)
        options.push_back(v);
    option->update();
    listHUD.push_back(option);
    return option;
}

VRMenu::VRMenu()
{
    std::vector<HUDuiControl*>& listHUD = getControls();
    const int fontFace = MainMenu::getFontFace();

    HUDuiLabel* label = new HUDuiLabel;
    label->setFontFace(fontFace);
    label->setString("VR Settings");
    listHUD.push_back(label);

    // against motion sickness (see drawVRFrame() in playing.cxx)
    addList(listHUD, fontFace, "Comfort Vignette:", "V",
    { "Off", "Light", "Strong" });
    addList(listHUD, fontFace, "Turning View:", "W",
    { "Smooth", "30 Degree Steps", "45 Degree Steps" });
    // looking one way while the tank turns the other way
    // (see vrLookLockRotation() in playing.cxx)
    addList(listHUD, fontFace, "Look Lock:", "L",
    { "Off", "Tank Follows Look", "No Turn Looking Away", "Vignette Looking Away" });

    // thumbsticks (left = drive, either = turn), like a real tank (each
    // thumbstick drives the tread on its side) or right stick turns the turret
    addList(listHUD, fontFace, "Steering:", "D",
    { "Thumbsticks", "Tank Treads", "Turret" });

    // radar and messages inside the view (desktop layout) or on own panels
    addList(listHUD, fontFace, "Panel Layout:", "P",
    { "Classic", "Separate Panels" });

    // display refresh rate; higher is smoother but needs more frame time
    addList(listHUD, fontFace, "Refresh Rate:", "H",
    { "72 Hz", "90 Hz", "120 Hz" });
    // frame rate on the HUD (the T key on a keyboard)
    addList(listHUD, fontFace, "Show FPS:", "f",
    { "Off", "On" });

    initNavigation(listHUD, 1, listHUD.size() - 1);
}

void VRMenu::resize(int _width, int _height)
{
    HUDDialog::resize(_width, _height);

    const float titleFontSize = (float)_height / 15.0f;
    const float fontSize = (float)_height / 40.0f;
    FontManager &fm = FontManager::instance();
    const int fontFace = MainMenu::getFontFace();

    std::vector<HUDuiControl*>& listHUD = getControls();
    HUDuiLabel* title = (HUDuiLabel*)listHUD[0];
    title->setFontSize(titleFontSize);
    const float titleWidth = fm.getStrLength(fontFace, titleFontSize, title->getString());
    const float titleHeight = fm.getStrHeight(fontFace, titleFontSize, " ");
    float x = 0.5f * ((float)_width - titleWidth);
    float y = (float)_height - titleHeight;
    title->setPosition(x, y);

    // groups: comfort (1-3), steering (4), panels (5), display (6-7)
    x = 0.5f * (float)_width;
    y -= 0.6f * titleHeight;
    const float h = fm.getStrHeight(fontFace, fontSize, " ");
    const int count = listHUD.size();
    for (int i = 1; i < count; i++)
    {
        listHUD[i]->setFontSize(fontSize);
        listHUD[i]->setPosition(x, y);
        y -= (i == 3 || i == 4 || i == 5) ? 1.75f * h : 1.0f * h;
    }

    // load current settings (defaults match playing.cxx)
    int i = 1;
    const int level = BZDB.isSet("vrComfortVignette") ? BZDB.evalInt("vrComfortVignette") : 1;
    ((HUDuiList*)listHUD[i++])->setIndex(std::min(std::max(level, 0), 2));
    const int snap = BZDB.isSet("vrSnapTurn") ? BZDB.evalInt("vrSnapTurn") : 0;
    ((HUDuiList*)listHUD[i++])->setIndex(snap >= 45 ? 2 : (snap > 0 ? 1 : 0));
    const int lock = BZDB.isSet("vrLookLock") ? BZDB.evalInt("vrLookLock") : 0;
    ((HUDuiList*)listHUD[i++])->setIndex(std::min(std::max(lock, 0), 3));
    ((HUDuiList*)listHUD[i++])->setIndex(BZDB.isSet("vrTankDrive") &&
                                         BZDB.evalInt("vrTankDrive") == 2 ? 2 :
                                         BZDB.isTrue("vrTankDrive") ? 1 : 0);
    const bool split = !BZDB.isSet("vrPanelLayout") || BZDB.evalInt("vrPanelLayout") == 1;
    ((HUDuiList*)listHUD[i++])->setIndex(split ? 1 : 0);
    const int hz = BZDB.isSet("vrRefreshRate") ? BZDB.evalInt("vrRefreshRate") : 72;
    ((HUDuiList*)listHUD[i++])->setIndex(hz >= 120 ? 2 : (hz >= 90 ? 1 : 0));
    ((HUDuiList*)listHUD[i++])->setIndex(BZDB.isTrue("vrShowFPS") ? 1 : 0);
}

void VRMenu::callback(HUDuiControl* w, const void* data)
{
    HUDuiList* list = (HUDuiList*)w;
    switch (((const char*)data)[0])
    {
    case 'V':
        BZDB.set("vrComfortVignette", TextUtils::format("%d", list->getIndex()));
        break;
    case 'W':
    {
        static const char* steps[] = { "0", "30", "45" };
        BZDB.set("vrSnapTurn", steps[list->getIndex()]);
        break;
    }
    case 'L':
        BZDB.set("vrLookLock", TextUtils::format("%d", list->getIndex()));
        break;
    case 'D':
        BZDB.set("vrTankDrive", TextUtils::format("%d", list->getIndex()));
        break;
    case 'P':
        BZDB.set("vrPanelLayout", TextUtils::format("%d", list->getIndex()));
        break;
    case 'H':
    {
        static const char* rates[] = { "72", "90", "120" };
        BZDB.set("vrRefreshRate", rates[list->getIndex()]);
        break;
    }
    case 'f':
        BZDB.set("vrShowFPS", list->getIndex() ? "1" : "0");
        break;
    }
}

// Local Variables: ***
// mode: C++ ***
// tab-width: 4 ***
// c-basic-offset: 4 ***
// indent-tabs-mode: nil ***
// End: ***
// ex: shiftwidth=4 tabstop=4
