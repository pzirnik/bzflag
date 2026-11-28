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

/*
 * RadarRenderer:
 *  Encapsulates drawing a radar
 */

#ifndef BZF_RADAR_RENDERER_H
#define BZF_RADAR_RENDERER_H

#include "common.h"
#include "bzfgl.h"
#include "Obstacle.h"

#include <vector>


class SceneRenderer;
class World;
class ShotPath;

class RadarRenderer
{
public:
    RadarRenderer(const SceneRenderer&, World* _world);
    void        setWorld(World* _world);

    void        setControlColor(const GLfloat *color = NULL);

    int         getX() const;
    int         getY() const;
    int         getWidth() const;
    int         getHeight() const;

    void        setShape(int x, int y, int w, int h);
    void        setJammed(bool = true);

    void        setDimming(float newDimming);

    void        render(SceneRenderer&, bool blank, bool observer);

    int         getFrameTriangleCount() const;

private:
    // no copying
    RadarRenderer(const RadarRenderer&);
    RadarRenderer&  operator=(const RadarRenderer&);

    void        setTankColor(const class Player* player);
    void        drawTank(const float pos[3],
                         const class Player* player,
                         bool useSquares);
    void        drawFancyTank(const class Player* player);
    void        drawFlag(const float pos[3]);
    void        drawFlagOnTank();

    static float    colorScale(const float z, const float h);
    static float    transScale(const float z, const float h);

    void        renderFrame(SceneRenderer&);

    void        renderObstacles(bool fastRadar, float range);
    void        renderWalls();
    void        renderBoxPyrMesh();
    void        renderBoxPyrMeshFast(float range);
    void        renderBasesAndTeles();


private:
    World*      world;
    int         x, y;
    int         w, h;
    float       dimming;
    float       ps;
    float       range;
    double      decay;
    GLfloat     teamColor[3];
    bool        smooth;
    bool        jammed;
    bool        useTankModels;
    bool        useTankDimensions;
    int         triangleCount;
    static const float  colorFactor;

    // the filled boxes, pyramids and mesh faces as one triangle array,
    // built once per world (drawing them one by one with glBegin()/glEnd()
    // was a large part of the frame time on OpenGL ES through gl4es)
    struct RadarShape
    {
        int     first, count;   // vertices in shapeVerts
        float   z, h;           // for colorScale() / transScale()
        bool    death;          // drawn reddish
    };
    void        buildShapes(bool enhanced);
    void        updateShapeColors(float tankZ);
    std::vector<RadarShape> shapes;
    std::vector<GLfloat> shapeVerts;    // x, y
    std::vector<GLfloat> shapeColors;   // r, g, b, a
    const World* shapesWorld;
    size_t      shapesObstacleCount;
    bool        shapesEnhanced;
    bool        shapesUseMesh;
    int         shapesRadarStyle;
    float       shapesTankZ;
    bool        shapeColorsValid;
};

//
// RadarRenderer
//

inline int      RadarRenderer::getX() const
{
    return x;
}

inline int      RadarRenderer::getY() const
{
    return y;
}

inline int      RadarRenderer::getWidth() const
{
    return w;
}

inline int      RadarRenderer::getHeight() const
{
    return h;
}

#endif // BZF_RADAR_RENDERER_H

// Local Variables: ***
// mode: C++ ***
// tab-width: 4 ***
// c-basic-offset: 4 ***
// indent-tabs-mode: nil ***
// End: ***
// ex: shiftwidth=4 tabstop=4
