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

/* VRSystem:
 *  Interface between the game renderer and a VR runtime (OpenXR).
 *
 *  Per frame the game calls beginFrame(); when it returns true it renders
 *  each eye after bindEye(i) and the 2D user interface after bindUI(), then
 *  calls endFrame(). While an eye or the UI is bound, all rendering to
 *  framebuffer 0 goes into that image.
 *
 *  Coordinates of eye poses are in the runtime's tracking space: x right,
 *  y up, -z forward, meters; the origin is where the head was when the
 *  game started (or was recentered).
 *
 *  Controller input for the UI is delivered as ordinary mouse/key events:
 *  the controller ray on the UI panel moves the pointer, the trigger is the
 *  left mouse button, B/Y/menu are Escape. The thumbsticks and the other
 *  buttons are offered to the game as a joystick (VRJoystick).
 */

#ifndef BZF_VRSYSTEM_H
#define BZF_VRSYSTEM_H

#include "common.h"

class VRSystem
{
public:
    struct Eye
    {
        int     width, height;      // image size in pixels
        float   position[3];        // tracking space
        float   orientation[4];     // quaternion x, y, z, w
        float   tanLeft, tanRight;  // field of view (left/down negative)
        float   tanUp, tanDown;
    };

    virtual ~VRSystem() {}

    /** the VR system, created on the first call (with a current GL
        context); NULL if VR is not available */
    static VRSystem* get();
    /** the VR system if get() has already created it, else NULL (never
        creates it; safe to call before there is a GL context) */
    static VRSystem* current();

    /** wait for and start the next frame; false if the VR session is not
        running (then don't render and don't call endFrame()) */
    virtual bool    beginFrame() = 0;
    /** false if the frame was started but must not be rendered */
    virtual bool    shouldRender() const = 0;
    virtual void    endFrame() = 0;

    virtual int     getEyeCount() const = 0;
    virtual const Eye&  getEye(int index) const = 0;
    virtual void    bindEye(int index) = 0;

    /** the UI panel; it uses the size of the game window. It need not be
        drawn in every frame: without bindUI() the last image is shown */
    virtual void    bindUI() = 0;

    /** where the controller points at the UI panel, in window
        coordinates (y down); false if it does not point at it */
    virtual bool    getUIPointer(int& x, int& y) const = 0;
    /** the on-screen keyboard panel while chatting: shown below radar and
        messages in the frames it is drawn in (after bindKeyboard()); its
        own image of getKeyboardSize() pixels */
    virtual void    getKeyboardSize(int& w, int& h) const = 0;
    virtual void    bindKeyboard() = 0;
    /** where the controller points at the keyboard panel, in its pixels
        (y down); false if it does not point at it */
    virtual bool    getKeyboardPointer(int& x, int& y) const = 0;
    /** only send pointer motion to the game while this is enabled (in
        menus); otherwise moving the controller would steer the tank */
    virtual void    setUIPointerEnabled(bool enabled) = 0;
    /** chatting with the keyboard panel: the pointer is for the keyboard,
        but thumbsticks and buttons still control the tank */
    void            setChatInput(bool on)
    {
        chatInput = on;
    }
    bool            getChatInput() const
    {
        return chatInput;
    }

    /** a rectangle of the game window in pixels, origin bottom-left */
    struct Rect
    {
        int x, y, w, h;
    };
    /** how the UI image is shown: in menus as one big panel (usable with
        the pointer); while playing split into the HUD (far, sized so that
        window pixels match the 3D view: horizontal field of view hudFovX
        across the window width, viewCenterY = window row of the view
        center; hudFovX may be enlarged to show the HUD bigger, it stays
        centered on the view), at hudDistance meters, and the radar and
        messages as instruments in front of the player */
    virtual void    setUILayout(bool menu, const Rect& hud, float hudFovX,
                                int viewCenterY, float hudDistance,
                                const Rect& radar, const Rect& messages) = 0;

    /** game controls (state as of the last beginFrame()) */
    enum Hand { LeftHand = 0, RightHand = 1 };
    virtual void    getThumbstick(Hand hand, float& x, float& y) const = 0;
    /** steering like a real tank: each thumbstick's up/down drives the
        tread on its side (see VRJoystick in OpenXRSystem.cxx) */
    void            setTankDrive(bool on)
    {
        tankDrive = on;
    }
    bool            getTankDrive() const
    {
        return tankDrive;
    }
    /** turret steering: the left thumbstick drives and turns the tank,
        the right one only turns the turret (read by the game itself) */
    void            setTurretSteering(bool on)
    {
        turretSteering = on;
    }
    bool            getTurretSteering() const
    {
        return turretSteering;
    }
    /** bit set of buttons, reported to the game as joystick buttons:
        bit 0 = A, 1 = X, 2 = right grip, 3 = left grip,
        4 = right thumbstick click, 5 = both thumbrests touched (chat) */
    virtual unsigned long getButtons() const = 0;

    /** display refresh rate in Hz (the nearest one the headset supports;
        ignored if it can't be changed) */
    virtual void    setRefreshRate(float hz) = 0;

private:
    bool            tankDrive = false;
    bool            turretSteering = false;
    bool            chatInput = false;
};

#endif // BZF_VRSYSTEM_H

// Local Variables: ***
// mode: C++ ***
// tab-width: 4 ***
// c-basic-offset: 4 ***
// indent-tabs-mode: nil ***
// End: ***
// ex: shiftwidth=4 tabstop=4
