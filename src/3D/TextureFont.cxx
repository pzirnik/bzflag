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

// BZFlag common header
#include "common.h"

// Interface headers
#include "ImageFont.h"
#include "TextureFont.h"

// System headers
#include <string>
#include <string.h>
#include <vector>

// Common implementation headers
#include "bzfgl.h"
#include "bzfio.h"
#include "OpenGLGState.h"

// Local implementation headers
#include "TextureManager.h"

TextureFont::TextureFont()
{
    for (int i = 0; i < MAX_TEXTURE_FONT_CHARS; i++)
        listIDs[i] = INVALID_GL_LIST_ID;

    textureID = -1;
}

TextureFont::~TextureFont()
{
    for (int i = 0; i < MAX_TEXTURE_FONT_CHARS; i++)
    {
        if (listIDs[i] != INVALID_GL_LIST_ID)
        {
            glDeleteLists(listIDs[i], 1);
            listIDs[i] = INVALID_GL_LIST_ID;
        }
    }
}

void TextureFont::build(void)
{
    preLoadLists();
}

void TextureFont::preLoadLists()
{
    if (texture.size() < 1)
    {
        logDebugMessage(2,"Font %s does not have an associated texture name, not loading\n", texture.c_str());
        return;
    }

    // load up the texture
    TextureManager &tm = TextureManager::instance();
    std::string textureAndDir = "fonts/" + texture;
    textureID = tm.getTextureID(textureAndDir.c_str());

    if (textureID == -1)
    {
        logDebugMessage(2,"Font texture %s has invalid ID\n", texture.c_str());
        return;
    }
    logDebugMessage(4,"Font %s (face %s) has texture ID %d\n", texture.c_str(), faceName.c_str(), textureID);

    // fonts are usually pixel aligned
    tm.setTextureFilter(textureID, OpenGLTexture::Nearest);

    // create GState
    OpenGLGStateBuilder builder(gstate);
    builder.setTexture(textureID);
    builder.setBlending();
    builder.setAlphaFunc();
    gstate = builder.getState();
}


void TextureFont::free(void)
{
    textureID = -1;
}

void TextureFont::filter(bool dofilter)
{
    TextureManager &tm = TextureManager::instance();
    if (textureID >= 0)
    {
        const OpenGLTexture::Filter type = dofilter ? OpenGLTexture::Max
                                           : OpenGLTexture::Nearest;
        tm.setTextureFilter(textureID, type);
    }
}

void TextureFont::drawString(float scale, GLfloat color[4], const char *str,
                             int len)
{
    if (!str)
        return;

    if (textureID == -1)
        preLoadLists();

    if (textureID == -1)
        return;

    gstate.setState();

    TextureManager &tm = TextureManager::instance();
    if (!tm.bind(textureID))
        return;

    if (color[0] >= 0)
        glColor4fv(color);

    // All characters of the string are drawn with one glDrawArrays() call
    // (two triangles per character) instead of a display list call and a
    // glTranslatef() per character. Text was a large part of the frame time
    // on the Quest (gl4es), with many players on the scoreboard and labels.
    static std::vector<GLfloat> verts;
    static std::vector<GLfloat> texcoords;
    if (verts.size() < (size_t)len * 12)
    {
        verts.resize((size_t)len * 12);
        texcoords.resize((size_t)len * 12);
    }
    // plain pointers: std::vector calls are slow in unoptimized builds
    GLfloat* v = verts.data();
    GLfloat* t = texcoords.data();
    const float texXSize = (float)textureXSize;
    const float texYSize = (float)textureYSize;
    float penX = 0.0f;

    int charToUse = 0;
    for (int i = 0; i < len; i++)
    {
        const char space = ' '; // decimal 32
        if (str[i] < space)
            charToUse = space;
        else if (str[i] > (numberOfCharacters + space))
            charToUse = space;
        else
            charToUse = str[i];

        charToUse -= space;

        const FontMetrics& fm = fontMetrics[charToUse];
        if (charToUse != 0)
        {
            const float x0 = scale * (penX + (float)fm.initialDist);
            const float x1 = x0 + scale * (float)(fm.endX - fm.startX);
            const float y1 = scale * (float)(fm.endY - fm.startY);
            const float u0 = (float)fm.startX / texXSize;
            const float u1 = (float)fm.endX / texXSize;
            const float vTop = 1.0f - (float)fm.startY / texYSize;
            const float vBottom = 1.0f - (float)fm.endY / texYSize;

            v[0] = x0;  v[1] = y1;    t[0] = u0;  t[1] = vTop;
            v[2] = x0;  v[3] = 0.0f;  t[2] = u0;  t[3] = vBottom;
            v[4] = x1;  v[5] = y1;    t[4] = u1;  t[5] = vTop;
            v[6] = x1;  v[7] = y1;    t[6] = u1;  t[7] = vTop;
            v[8] = x0;  v[9] = 0.0f;  t[8] = u0;  t[9] = vBottom;
            v[10] = x1; v[11] = 0.0f; t[10] = u1; t[11] = vBottom;
            v += 12;
            t += 12;
        }
        penX += (float)fm.fullWidth;
    }

    const GLsizei count = (GLsizei)((v - verts.data()) / 2);
    if (count > 0)
    {
        glNormal3f(0.0f, 0.0f, 1.0f);
        glDisableClientState(GL_NORMAL_ARRAY);
        glVertexPointer(2, GL_FLOAT, 0, verts.data());
        glTexCoordPointer(2, GL_FLOAT, 0, texcoords.data());
        glDrawArrays(GL_TRIANGLES, 0, count);
        glEnableClientState(GL_NORMAL_ARRAY);
    }
    if (color[0] >= 0)
        glColor4f(1, 1, 1, 1);
}

// Local Variables: ***
// mode: C++ ***
// tab-width: 4 ***
// c-basic-offset: 4 ***
// indent-tabs-mode: nil ***
// End: ***
// ex: shiftwidth=4 tabstop=4
