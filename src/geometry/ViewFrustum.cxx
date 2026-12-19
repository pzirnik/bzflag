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

// interface headers
#include "ViewFrustum.h"

// common implementation headers
#include "bzfgl.h"

ViewFrustum::ViewFrustum()
{
}

ViewFrustum::~ViewFrustum()
{
    // do nothing
}

void            ViewFrustum::executeProjection() const
{
    glMatrixMode(GL_PROJECTION);
    glLoadMatrixf(projectionMatrix);
    glMatrixMode(GL_MODELVIEW);
}

void            ViewFrustum::executeDeepProjection() const
{
    glMatrixMode(GL_PROJECTION);
    glLoadMatrixf(deepProjectionMatrix);
    glMatrixMode(GL_MODELVIEW);
}

void            ViewFrustum::executeView() const
{
    glMultMatrixf(viewMatrix);
}

void            ViewFrustum::executeOrientation() const
{
    glMultMatrixf(viewMatrix);
    glTranslatef(eye[0], eye[1], eye[2]);
}

void            ViewFrustum::executeBillboard() const
{
    glMultMatrixf(billboardMatrix);
}

void            ViewFrustum::executeUprightBillboard(const float* pos) const
{
    if (!vrView)
    {
        executeBillboard();
        return;
    }
    // level direction to the eye (right above it: against the view)
    float x = eye[0] - pos[0], y = eye[1] - pos[1];
    float len = hypotf(x, y);
    if (len < 0.1f)
    {
        x = -plane[0][0];
        y = -plane[0][1];
        len = hypotf(x, y);
        if (len < 1.0e-3f)
        {
            x = len = 1.0f;
            y = 0.0f;
        }
    }
    x /= len;
    y /= len;
    const GLfloat m[16] = {   -y,    x, 0.0f, 0.0f,
                            0.0f, 0.0f, 1.0f, 0.0f,
                               x,    y, 0.0f, 0.0f,
                            0.0f, 0.0f, 0.0f, 1.0f
                          };
    glMultMatrixf(m);
}

// Local Variables: ***
// mode: C++ ***
// tab-width: 4 ***
// c-basic-offset: 4 ***
// indent-tabs-mode: nil ***
// End: ***
// ex: shiftwidth=4 tabstop=4
