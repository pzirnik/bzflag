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

/* OpenXR implementation of VRSystem for Android (Meta Quest).
 *
 * The game renders through gl4es (desktop GL on top of GLES). OpenXR hands
 * out GLES textures, so the framebuffers wrapping them are created with the
 * real GLES functions (loaded from libGLESv3.so), and gl4es is told to use
 * such a framebuffer whenever the game binds framebuffer 0.
 */

#include "common.h"

#if defined(__ANDROID__) && defined(HAVE_OPENXR)

#include "VRSystem.h"
#include "BzfJoystick.h"

#include <dlfcn.h>
#include <stdio.h>
#include <unistd.h>
#include <jni.h>
#include <string.h>
#include <vector>
#include <algorithm>
#include <string>

#include <EGL/egl.h>
#include <EGL/eglext.h>
#include <GLES3/gl3.h>
#include <android/log.h>

#include <SDL2/SDL.h>
#include <SDL2/SDL_system.h>

#define XR_USE_PLATFORM_ANDROID
#define XR_USE_GRAPHICS_API_OPENGL_ES
#include <openxr/openxr.h>
#include <openxr/openxr_platform.h>

// gl4es additions (android/patches/gl4es-bzflag.patch)
extern "C" void gl4es_bzSetMainFBO(GLuint fbo);
extern "C" void gl4es_bzFlush(void);

#define LOG_TAG "BZFlag-XR"
#define LOGI(...) __android_log_print(ANDROID_LOG_INFO, LOG_TAG, __VA_ARGS__)
#define LOGE(...) __android_log_print(ANDROID_LOG_ERROR, LOG_TAG, __VA_ARGS__)

#define XR_CHECK(call)                                                  \
    do {                                                                \
        XrResult _r = (call);                                           \
        if (XR_FAILED(_r)) {                                            \
            LOGE("%s failed: %d (line %d)", #call, _r, __LINE__);       \
            return false;                                               \
        }                                                               \
    } while (0)

#ifndef GL_FRAMEBUFFER_SRGB_EXT
#define GL_FRAMEBUFFER_SRGB_EXT 0x8DB9
#endif

namespace
{

// GLES functions called directly, bypassing gl4es
struct RawGL
{
    void (*GenFramebuffers)(GLsizei, GLuint*);
    void (*BindFramebuffer)(GLenum, GLuint);
    void (*FramebufferTexture2D)(GLenum, GLenum, GLenum, GLuint, GLint);
    void (*FramebufferRenderbuffer)(GLenum, GLenum, GLenum, GLuint);
    GLenum (*CheckFramebufferStatus)(GLenum);
    void (*GenRenderbuffers)(GLsizei, GLuint*);
    void (*BindRenderbuffer)(GLenum, GLuint);
    void (*RenderbufferStorage)(GLenum, GLenum, GLsizei, GLsizei);
    void (*Disable)(GLenum);
    const GLubyte* (*GetString)(GLenum);
    void (*ReadPixels)(GLint, GLint, GLsizei, GLsizei, GLenum, GLenum, void*);
    void (*BindTexture)(GLenum, GLuint);
    void (*TexSubImage2D)(GLenum, GLint, GLint, GLint, GLsizei, GLsizei, GLenum, GLenum,
                          const void*);
    void (*GetIntegerv)(GLenum, GLint*);

    bool load()
    {
        void* lib = dlopen("libGLESv3.so", RTLD_NOW | RTLD_LOCAL);
        if (!lib)
            return false;
#define LOAD(name) if (!(*(void**)&name = dlsym(lib, "gl" #name))) return false
        LOAD(GenFramebuffers);
        LOAD(BindFramebuffer);
        LOAD(FramebufferTexture2D);
        LOAD(FramebufferRenderbuffer);
        LOAD(CheckFramebufferStatus);
        LOAD(GenRenderbuffers);
        LOAD(BindRenderbuffer);
        LOAD(RenderbufferStorage);
        LOAD(Disable);
        LOAD(GetString);
        LOAD(ReadPixels);
        LOAD(BindTexture);
        LOAD(TexSubImage2D);
        LOAD(GetIntegerv);
#undef LOAD
        return true;
    }
};

struct Swapchain
{
    XrSwapchain handle = XR_NULL_HANDLE;
    int width = 0, height = 0;
    std::vector<XrSwapchainImageOpenGLESKHR> images;
    std::vector<GLuint> fbos;
    GLuint depth = 0;
    int acquired = -1;  // acquired image index, -1 if none
};

enum { Left = 0, Right = 1 };

class OpenXRSystem : public VRSystem
{
public:
    OpenXRSystem() {}

    bool init();

    bool    beginFrame();
    void    setRefreshRate(float hz)
    {
        wantedRefreshRate = hz;
    }
    bool    shouldRender() const
    {
        return frameState.shouldRender && viewsValid;
    }
    void    endFrame();

    int     getEyeCount() const
    {
        return (int)eyes.size();
    }
    const Eye&  getEye(int i) const
    {
        return eyes[i];
    }
    void    bindEye(int i);
    void    bindUI();

    bool    getUIPointer(int& x, int& y) const
    {
        x = pointerX;
        y = pointerY;
        return pointerValid;
    }
    void    getKeyboardSize(int& w, int& h) const
    {
        w = kbChain.width;
        h = kbChain.height;
    }
    void    bindKeyboard();
    bool    getKeyboardPointer(int& x, int& y) const
    {
        x = kbPointerX;
        y = kbPointerY;
        return kbPointerValid;
    }
    void    setUIPointerEnabled(bool enabled)
    {
        pointerEnabled = enabled;
    }

    // the sticks and A belong to the UI (menus), not the game; while
    // chatting they still control the tank
    bool    uiInput() const
    {
        return pointerEnabled && !getChatInput();
    }

    void    getThumbstick(Hand hand, float& x, float& y) const
    {
        // in menus the sticks navigate (arrow keys) instead of driving
        x = uiInput() ? 0.0f : stick[hand][0];
        y = uiInput() ? 0.0f : stick[hand][1];
    }
    void    setUILayout(bool menu, const Rect& hud, float hudFovX, int viewCenterY,
                        float distance, const Rect& radar, const Rect& messages)
    {
        menuLayout = menu;
        hudRect = hud;
        hudFov = hudFovX;
        hudDistance = (distance > 0.3f) ? distance : 0.3f;
        hudViewCenterY = viewCenterY;
        radarRect = radar;
        messageRect = messages;
    }

    unsigned long getButtons() const
    {
        // in menus A is Enter (see updateInput()), not a game button
        return uiInput() ? (buttons & ~1ul) : buttons;
    }

private:
    bool    createInstance();
    bool    createSession();
    bool    createSwapchain(Swapchain& sc, int width, int height, bool withDepth);
    bool    createActions();
    void    pollEvents();
    void    updateInput();
    void    acquire(Swapchain& sc);
    void    bindFramebuffer(GLuint fbo);
    void    captureIfRequested();

    void    pushMouseMotion(int x, int y);
    void    pushMouseButton(bool pressed);
    void    pushEscape(bool pressed);
    void    pushKey(SDL_Keycode sym, SDL_Scancode code, bool pressed);
    void    updateMenuNavigation();

    RawGL gl;
    bool srgbWriteControl = false;
    int64_t colorFormat = 0;

    XrInstance instance = XR_NULL_HANDLE;
    XrSystemId systemId = XR_NULL_SYSTEM_ID;
    XrSession session = XR_NULL_HANDLE;
    XrSpace appSpace = XR_NULL_HANDLE;
    XrSessionState state = XR_SESSION_STATE_UNKNOWN;
    bool running = false;

    // display refresh rate (XR_FB_display_refresh_rate, if the runtime has it)
    bool hasRefreshRate = false;
    PFN_xrRequestDisplayRefreshRateFB requestRefreshRate = NULL;
    std::vector<float> refreshRates;    // supported, from the runtime
    float wantedRefreshRate = 0.0f;     // 0 = runtime default
    float appliedRefreshRate = 0.0f;
    void    applyRefreshRate();

    XrFrameState frameState = {XR_TYPE_FRAME_STATE};
    bool frameStarted = false;
    bool viewsValid = false;
    std::vector<XrView> views;
    std::vector<Eye> eyes;
    std::vector<Swapchain> eyeChains;
    Swapchain uiChain;
    bool uiRendered = false;    // drawn in this frame
    bool uiHasImage = false;    // an image was drawn before: shown again
    Swapchain kbChain;          // on-screen keyboard panel
    bool kbRendered = false;
    // pointer ray from the controller and a dot where it hits a panel (in
    // menus and while typing), like the Quest's own menus; drawn as layers
    // on top of the panels (in the 3D view the panels would cover it)
    Swapchain rayChain;         // ray texture below, dot above (see fillRayImage())
    bool rayImageDone = false;
    bool rayValid = false;
    bool rayHit = false;
    XrVector3f rayStart = {0.0f, 0.0f, 0.0f};
    float rayDir[3] = { 0.0f, 0.0f, -1.0f };
    float rayLength = 0.0f;
    XrQuaternionf rayHitOrientation = {0.0f, 0.0f, 0.0f, 1.0f};
    enum { RayTexWidth = 32, RayTexLength = 128, RayDotSize = 32 };
    void    fillRayImage();
    void    addRayQuads(std::vector<XrCompositionLayerQuad>& quads) const;

    // the panels the pointer can hit, from the last frame shown
    struct PointerTarget
    {
        XrPosef pose;
        XrExtent2Df size;
        Rect rect;              // part of the image (origin bottom-left)
        bool keyboard;          // kbChain instead of uiChain
    };
    std::vector<PointerTarget> pointerTargets;

    // UI panel in tracking space: centered in front of the start position
    float panelCenter[3] = { 0.0f, -0.1f, -1.4f };
    float panelWidth = 1.6f, panelHeight = 1.0f;

    // in-game layout (see VRSystem::setUILayout())
    bool menuLayout = true;
    Rect hudRect = { 0, 0, 0, 0 }, radarRect = { 0, 0, 0, 0 }, messageRect = { 0, 0, 0, 0 };
    float hudFov = 1.0f;
    float hudDistance = 2.0f;
    int hudViewCenterY = 0;
    void    addQuad(std::vector<XrCompositionLayerQuad>& quads, const Rect& rect,
                    const XrVector3f& position, float width, bool faceHead) const;

    // controller input
    XrActionSet actionSet = XR_NULL_HANDLE;
    XrAction aimAction = XR_NULL_HANDLE;
    XrAction selectAction = XR_NULL_HANDLE;
    XrAction backAction = XR_NULL_HANDLE;
    XrAction moveAction = XR_NULL_HANDLE;
    enum { ButtonCount = 6 };
    XrAction buttonAction[ButtonCount] = {};
    // button 6 (chat) is a gesture: both thumbs on the thumbrests for a moment
    // (a thumbstick click happened too often by accident)
    enum { ChatButton = 5 };
    XrAction thumbrestAction = XR_NULL_HANDLE;
    XrTime thumbrestSince = 0;      // both touched since, 0 = not both
    float stick[2][2] = { { 0.0f, 0.0f }, { 0.0f, 0.0f } };
    unsigned long buttons = 0;
    XrPath handPath[2] = { XR_NULL_PATH, XR_NULL_PATH };
    XrSpace aimSpace[2] = { XR_NULL_HANDLE, XR_NULL_HANDLE };
    int activeHand = Right;
    bool selectDown = false;
    bool backDown = false;
    bool pointerEnabled = true;
    bool pointerValid = false;
    int pointerX = 0, pointerY = 0;
    bool kbPointerValid = false;
    int kbPointerX = 0, kbPointerY = 0;
    int lastSentX = -1, lastSentY = -1;

    // thumbstick as arrow keys in menus (with auto repeat)
    enum { NavNone, NavUp, NavDown, NavLeft, NavRight };
    int navDirection = NavNone;
    bool menuAccept = false;        // A pressed in a menu
    bool selectIsEnter = false;     // current trigger press was sent as Enter
    XrTime navNextRepeat = 0;
};


bool OpenXRSystem::init()
{
    if (!gl.load())
    {
        LOGE("cannot load libGLESv3.so");
        return false;
    }
    const char* ext = (const char*)gl.GetString(GL_EXTENSIONS);
    srgbWriteControl = ext && strstr(ext, "GL_EXT_sRGB_write_control");

    if (!createInstance() || !createSession())
        return false;

    // eye images
    uint32_t count = 0;
    XR_CHECK(xrEnumerateViewConfigurationViews(instance, systemId,
             XR_VIEW_CONFIGURATION_TYPE_PRIMARY_STEREO, 0, &count, NULL));
    std::vector<XrViewConfigurationView> configs(count, {XR_TYPE_VIEW_CONFIGURATION_VIEW});
    XR_CHECK(xrEnumerateViewConfigurationViews(instance, systemId,
             XR_VIEW_CONFIGURATION_TYPE_PRIMARY_STEREO, count, &count, configs.data()));
    views.resize(count, {XR_TYPE_VIEW});
    eyes.resize(count);
    eyeChains.resize(count);
    for (uint32_t i = 0; i < count; i++)
    {
        eyes[i].width = (int)configs[i].recommendedImageRectWidth;
        eyes[i].height = (int)configs[i].recommendedImageRectHeight;
        if (!createSwapchain(eyeChains[i], eyes[i].width, eyes[i].height, true))
            return false;
        LOGI("eye %u: %dx%d", i, eyes[i].width, eyes[i].height);
    }

    // UI panel image: same size as the game window, so the 2D layout matches
    int w = 1280, h = 800;
    SDL_Window* window = SDL_GL_GetCurrentWindow();
    if (window)
        SDL_GL_GetDrawableSize(window, &w, &h);
    panelHeight = panelWidth * (float)h / (float)w;
    if (!createSwapchain(uiChain, w, h, true))
        return false;
    LOGI("UI panel: %dx%d", w, h);
    if (!createSwapchain(kbChain, w, (int)(0.36f * w), true))
        return false;
    if (!createSwapchain(rayChain, RayTexWidth, RayTexLength + RayDotSize, false))
        return false;

    gl4es_bzSetMainFBO(0);
    return createActions();
}


bool OpenXRSystem::createInstance()
{
    JNIEnv* env = (JNIEnv*)SDL_AndroidGetJNIEnv();
    jobject localActivity = (jobject)SDL_AndroidGetActivity();
    if (!env || !localActivity)
        return false;
    jobject activity = env->NewGlobalRef(localActivity);  // kept for the app's lifetime
    env->DeleteLocalRef(localActivity);
    JavaVM* vm = NULL;
    env->GetJavaVM(&vm);

    PFN_xrInitializeLoaderKHR initLoader = NULL;
    XR_CHECK(xrGetInstanceProcAddr(XR_NULL_HANDLE, "xrInitializeLoaderKHR",
                                   (PFN_xrVoidFunction*)&initLoader));
    XrLoaderInitInfoAndroidKHR loaderInfo = {XR_TYPE_LOADER_INIT_INFO_ANDROID_KHR};
    loaderInfo.applicationVM = vm;
    loaderInfo.applicationContext = activity;
    XR_CHECK(initLoader((const XrLoaderInitInfoBaseHeaderKHR*)&loaderInfo));

    std::vector<const char*> extensions;
    extensions.push_back(XR_KHR_ANDROID_CREATE_INSTANCE_EXTENSION_NAME);
    extensions.push_back(XR_KHR_OPENGL_ES_ENABLE_EXTENSION_NAME);
    {
        uint32_t count = 0;
        xrEnumerateInstanceExtensionProperties(NULL, 0, &count, NULL);
        std::vector<XrExtensionProperties> available(count, {XR_TYPE_EXTENSION_PROPERTIES});
        xrEnumerateInstanceExtensionProperties(NULL, count, &count, available.data());
        for (uint32_t i = 0; i < count; i++)
            if (strcmp(available[i].extensionName, XR_FB_DISPLAY_REFRESH_RATE_EXTENSION_NAME) == 0)
                hasRefreshRate = true;
        if (hasRefreshRate)
            extensions.push_back(XR_FB_DISPLAY_REFRESH_RATE_EXTENSION_NAME);
    }
    XrInstanceCreateInfoAndroidKHR androidInfo = {XR_TYPE_INSTANCE_CREATE_INFO_ANDROID_KHR};
    androidInfo.applicationVM = vm;
    androidInfo.applicationActivity = activity;

    XrInstanceCreateInfo ci = {XR_TYPE_INSTANCE_CREATE_INFO};
    ci.next = &androidInfo;
    strncpy(ci.applicationInfo.applicationName, "BZFlag", XR_MAX_APPLICATION_NAME_SIZE);
    ci.applicationInfo.applicationVersion = 1;
    strncpy(ci.applicationInfo.engineName, "BZFlag", XR_MAX_ENGINE_NAME_SIZE);
    ci.applicationInfo.apiVersion = XR_API_VERSION_1_0;
    ci.enabledExtensionCount = (uint32_t)extensions.size();
    ci.enabledExtensionNames = extensions.data();
    XR_CHECK(xrCreateInstance(&ci, &instance));

    XrInstanceProperties props = {XR_TYPE_INSTANCE_PROPERTIES};
    xrGetInstanceProperties(instance, &props);
    LOGI("OpenXR runtime: %s", props.runtimeName);

    XrSystemGetInfo sgi = {XR_TYPE_SYSTEM_GET_INFO};
    sgi.formFactor = XR_FORM_FACTOR_HEAD_MOUNTED_DISPLAY;
    XR_CHECK(xrGetSystem(instance, &sgi, &systemId));
    return true;
}


bool OpenXRSystem::createSession()
{
    PFN_xrGetOpenGLESGraphicsRequirementsKHR getReq = NULL;
    XR_CHECK(xrGetInstanceProcAddr(instance, "xrGetOpenGLESGraphicsRequirementsKHR",
                                   (PFN_xrVoidFunction*)&getReq));
    XrGraphicsRequirementsOpenGLESKHR req = {XR_TYPE_GRAPHICS_REQUIREMENTS_OPENGL_ES_KHR};
    XR_CHECK(getReq(instance, systemId, &req));

    // the GLES context SDL created for the game window
    XrGraphicsBindingOpenGLESAndroidKHR binding = {XR_TYPE_GRAPHICS_BINDING_OPENGL_ES_ANDROID_KHR};
    binding.display = eglGetCurrentDisplay();
    binding.context = eglGetCurrentContext();
    EGLint configId = 0, n = 0;
    eglQueryContext(binding.display, binding.context, EGL_CONFIG_ID, &configId);
    const EGLint attribs[] = { EGL_CONFIG_ID, configId, EGL_NONE };
    EGLConfig config = NULL;
    eglChooseConfig(binding.display, attribs, &config, 1, &n);
    binding.config = config;
    if (binding.context == EGL_NO_CONTEXT)
    {
        LOGE("no current EGL context");
        return false;
    }

    XrSessionCreateInfo sci = {XR_TYPE_SESSION_CREATE_INFO};
    sci.next = &binding;
    sci.systemId = systemId;
    XR_CHECK(xrCreateSession(instance, &sci, &session));

    if (hasRefreshRate)
    {
        PFN_xrEnumerateDisplayRefreshRatesFB enumRates = NULL;
        xrGetInstanceProcAddr(instance, "xrEnumerateDisplayRefreshRatesFB",
                              (PFN_xrVoidFunction*)&enumRates);
        xrGetInstanceProcAddr(instance, "xrRequestDisplayRefreshRateFB",
                              (PFN_xrVoidFunction*)&requestRefreshRate);
        uint32_t count = 0;
        if (enumRates && requestRefreshRate &&
                XR_SUCCEEDED(enumRates(session, 0, &count, NULL)) && count > 0)
        {
            refreshRates.resize(count);
            enumRates(session, count, &count, refreshRates.data());
            std::string list;
            for (uint32_t i = 0; i < count; i++)
                list += " " + std::to_string((int)(refreshRates[i] + 0.5f));
            LOGI("display refresh rates:%s", list.c_str());
        }
        else
            hasRefreshRate = false;
    }

    XrReferenceSpaceCreateInfo rsci = {XR_TYPE_REFERENCE_SPACE_CREATE_INFO};
    rsci.referenceSpaceType = XR_REFERENCE_SPACE_TYPE_LOCAL;
    rsci.poseInReferenceSpace.orientation.w = 1.0f;
    XR_CHECK(xrCreateReferenceSpace(session, &rsci, &appSpace));

    uint32_t count = 0;
    XR_CHECK(xrEnumerateSwapchainFormats(session, 0, &count, NULL));
    std::vector<int64_t> formats(count);
    XR_CHECK(xrEnumerateSwapchainFormats(session, count, &count, formats.data()));
    // The game writes gamma-space colors. With an sRGB image and sRGB
    // conversion switched off on write, the compositor reads them correctly.
    const int64_t wanted = srgbWriteControl ? GL_SRGB8_ALPHA8 : GL_RGBA8;
    colorFormat = formats[0];
    for (size_t i = 0; i < formats.size(); i++)
        if (formats[i] == wanted)
            colorFormat = wanted;
    LOGI("swapchain format 0x%llx, sRGB write control %s",
         (long long)colorFormat, srgbWriteControl ? "yes" : "no");
    return true;
}


bool OpenXRSystem::createSwapchain(Swapchain& sc, int width, int height, bool withDepth)
{
    XrSwapchainCreateInfo ci = {XR_TYPE_SWAPCHAIN_CREATE_INFO};
    ci.usageFlags = XR_SWAPCHAIN_USAGE_COLOR_ATTACHMENT_BIT | XR_SWAPCHAIN_USAGE_SAMPLED_BIT;
    ci.format = colorFormat;
    ci.sampleCount = 1;
    ci.width = width;
    ci.height = height;
    ci.faceCount = 1;
    ci.arraySize = 1;
    ci.mipCount = 1;
    XR_CHECK(xrCreateSwapchain(session, &ci, &sc.handle));
    sc.width = width;
    sc.height = height;

    uint32_t count = 0;
    XR_CHECK(xrEnumerateSwapchainImages(sc.handle, 0, &count, NULL));
    sc.images.resize(count, {XR_TYPE_SWAPCHAIN_IMAGE_OPENGL_ES_KHR});
    XR_CHECK(xrEnumerateSwapchainImages(sc.handle, count, &count,
                                        (XrSwapchainImageBaseHeader*)sc.images.data()));

    if (withDepth)
    {
        gl.GenRenderbuffers(1, &sc.depth);
        gl.BindRenderbuffer(GL_RENDERBUFFER, sc.depth);
        gl.RenderbufferStorage(GL_RENDERBUFFER, GL_DEPTH24_STENCIL8, width, height);
        gl.BindRenderbuffer(GL_RENDERBUFFER, 0);
    }

    sc.fbos.resize(count);
    gl.GenFramebuffers((GLsizei)count, sc.fbos.data());
    for (uint32_t i = 0; i < count; i++)
    {
        gl.BindFramebuffer(GL_FRAMEBUFFER, sc.fbos[i]);
        gl.FramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D,
                                sc.images[i].image, 0);
        if (sc.depth)
            gl.FramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_STENCIL_ATTACHMENT,
                                       GL_RENDERBUFFER, sc.depth);
        const GLenum status = gl.CheckFramebufferStatus(GL_FRAMEBUFFER);
        if (status != GL_FRAMEBUFFER_COMPLETE)
        {
            LOGE("framebuffer incomplete: 0x%x", status);
            return false;
        }
    }
    gl.BindFramebuffer(GL_FRAMEBUFFER, 0);
    return true;
}


bool OpenXRSystem::createActions()
{
    XrActionSetCreateInfo asci = {XR_TYPE_ACTION_SET_CREATE_INFO};
    strcpy(asci.actionSetName, "game");
    strcpy(asci.localizedActionSetName, "Game");
    XR_CHECK(xrCreateActionSet(instance, &asci, &actionSet));

    XR_CHECK(xrStringToPath(instance, "/user/hand/left", &handPath[Left]));
    XR_CHECK(xrStringToPath(instance, "/user/hand/right", &handPath[Right]));

    XrActionCreateInfo aci = {XR_TYPE_ACTION_CREATE_INFO};
    aci.countSubactionPaths = 2;
    aci.subactionPaths = handPath;

    aci.actionType = XR_ACTION_TYPE_POSE_INPUT;
    strcpy(aci.actionName, "aim");
    strcpy(aci.localizedActionName, "Aim");
    XR_CHECK(xrCreateAction(actionSet, &aci, &aimAction));

    aci.actionType = XR_ACTION_TYPE_BOOLEAN_INPUT;
    strcpy(aci.actionName, "select");
    strcpy(aci.localizedActionName, "Select / Fire");
    XR_CHECK(xrCreateAction(actionSet, &aci, &selectAction));

    strcpy(aci.actionName, "back");
    strcpy(aci.localizedActionName, "Back / Menu");
    XR_CHECK(xrCreateAction(actionSet, &aci, &backAction));

    // game buttons, reported as joystick buttons 1..6
    static const char* const buttonNames[ButtonCount][2] =
    {
        { "button_a", "Jump (A)" },
        { "button_x", "Drop flag (X)" },
        { "grip_right", "Right grip" },
        { "grip_left", "Left grip" },
        { "stick_right", "Right thumbstick click" },
        { "thumbrests", "Both thumbrests (chat)" },
    };
    aci.countSubactionPaths = 0;
    aci.subactionPaths = NULL;
    for (int b = 0; b < ButtonCount; b++)
    {
        strcpy(aci.actionName, buttonNames[b][0]);
        strcpy(aci.localizedActionName, buttonNames[b][1]);
        XR_CHECK(xrCreateAction(actionSet, &aci, &buttonAction[b]));
    }

    aci.countSubactionPaths = 2;
    aci.subactionPaths = handPath;
    strcpy(aci.actionName, "thumbrest");
    strcpy(aci.localizedActionName, "Thumbrest touch");
    XR_CHECK(xrCreateAction(actionSet, &aci, &thumbrestAction));

    aci.actionType = XR_ACTION_TYPE_VECTOR2F_INPUT;
    strcpy(aci.actionName, "move");
    strcpy(aci.localizedActionName, "Drive");
    XR_CHECK(xrCreateAction(actionSet, &aci, &moveAction));

    struct
    {
        XrAction action;
        const char* path;
    } bindings[] =
    {
        { aimAction,    "/user/hand/left/input/aim/pose" },
        { aimAction,    "/user/hand/right/input/aim/pose" },
        { selectAction, "/user/hand/left/input/trigger/value" },
        { selectAction, "/user/hand/right/input/trigger/value" },
        { backAction,   "/user/hand/left/input/y/click" },
        { backAction,   "/user/hand/left/input/menu/click" },
        { backAction,   "/user/hand/right/input/b/click" },
        { moveAction,   "/user/hand/left/input/thumbstick" },
        { moveAction,   "/user/hand/right/input/thumbstick" },
        { buttonAction[0], "/user/hand/right/input/a/click" },
        { buttonAction[1], "/user/hand/left/input/x/click" },
        { buttonAction[2], "/user/hand/right/input/squeeze/value" },
        { buttonAction[3], "/user/hand/left/input/squeeze/value" },
        { buttonAction[4], "/user/hand/right/input/thumbstick/click" },
        { thumbrestAction, "/user/hand/left/input/thumbrest/touch" },
        { thumbrestAction, "/user/hand/right/input/thumbrest/touch" },
    };
    const int n = sizeof(bindings) / sizeof(bindings[0]);
    std::vector<XrActionSuggestedBinding> suggested(n);
    for (int i = 0; i < n; i++)
    {
        suggested[i].action = bindings[i].action;
        XR_CHECK(xrStringToPath(instance, bindings[i].path, &suggested[i].binding));
    }
    XrInteractionProfileSuggestedBinding spb = {XR_TYPE_INTERACTION_PROFILE_SUGGESTED_BINDING};
    XR_CHECK(xrStringToPath(instance, "/interaction_profiles/oculus/touch_controller",
                            &spb.interactionProfile));
    spb.countSuggestedBindings = (uint32_t)n;
    spb.suggestedBindings = suggested.data();
    XR_CHECK(xrSuggestInteractionProfileBindings(instance, &spb));

    for (int h = 0; h < 2; h++)
    {
        XrActionSpaceCreateInfo sci = {XR_TYPE_ACTION_SPACE_CREATE_INFO};
        sci.action = aimAction;
        sci.subactionPath = handPath[h];
        sci.poseInActionSpace.orientation.w = 1.0f;
        XR_CHECK(xrCreateActionSpace(session, &sci, &aimSpace[h]));
    }

    XrSessionActionSetsAttachInfo attach = {XR_TYPE_SESSION_ACTION_SETS_ATTACH_INFO};
    attach.countActionSets = 1;
    attach.actionSets = &actionSet;
    XR_CHECK(xrAttachSessionActionSets(session, &attach));
    return true;
}


void OpenXRSystem::pollEvents()
{
    XrEventDataBuffer ev = {XR_TYPE_EVENT_DATA_BUFFER};
    while (xrPollEvent(instance, &ev) == XR_SUCCESS)
    {
        if (ev.type == XR_TYPE_EVENT_DATA_SESSION_STATE_CHANGED)
        {
            state = ((XrEventDataSessionStateChanged*)&ev)->state;
            LOGI("session state %d", state);
            if (state == XR_SESSION_STATE_READY)
            {
                XrSessionBeginInfo bi = {XR_TYPE_SESSION_BEGIN_INFO};
                bi.primaryViewConfigurationType = XR_VIEW_CONFIGURATION_TYPE_PRIMARY_STEREO;
                running = XR_SUCCEEDED(xrBeginSession(session, &bi));
            }
            else if (state == XR_SESSION_STATE_STOPPING)
            {
                xrEndSession(session);
                running = false;
            }
            else if (state == XR_SESSION_STATE_EXITING || state == XR_SESSION_STATE_LOSS_PENDING)
            {
                SDL_Event quit;
                memset(&quit, 0, sizeof(quit));
                quit.type = SDL_QUIT;
                SDL_PushEvent(&quit);
            }
        }
        else if (ev.type == XR_TYPE_EVENT_DATA_INSTANCE_LOSS_PENDING)
        {
            SDL_Event quit;
            memset(&quit, 0, sizeof(quit));
            quit.type = SDL_QUIT;
            SDL_PushEvent(&quit);
        }
        ev.type = XR_TYPE_EVENT_DATA_BUFFER;
    }
}


void OpenXRSystem::applyRefreshRate()
{
    if (!hasRefreshRate || wantedRefreshRate <= 0.0f || wantedRefreshRate == appliedRefreshRate)
        return;
    // the supported rate nearest to the wanted one
    float best = 0.0f;
    for (size_t i = 0; i < refreshRates.size(); i++)
        if (best == 0.0f || fabsf(refreshRates[i] - wantedRefreshRate) < fabsf(best - wantedRefreshRate))
            best = refreshRates[i];
    const XrResult r = requestRefreshRate(session, best);
    LOGI("refresh rate %.0f Hz requested (wanted %.0f): %d", best, wantedRefreshRate, (int)r);
    appliedRefreshRate = wantedRefreshRate;     // don't retry every frame
}


bool OpenXRSystem::beginFrame()
{
    pollEvents();
    if (!running)
        return false;
    applyRefreshRate();

    XrFrameWaitInfo wi = {XR_TYPE_FRAME_WAIT_INFO};
    frameState = XrFrameState{XR_TYPE_FRAME_STATE};
    if (XR_FAILED(xrWaitFrame(session, &wi, &frameState)))
        return false;
    XrFrameBeginInfo bi = {XR_TYPE_FRAME_BEGIN_INFO};
    if (XR_FAILED(xrBeginFrame(session, &bi)))
        return false;
    frameStarted = true;
    uiRendered = false;
    kbRendered = false;

    // eye poses at the time the frame will be displayed
    viewsValid = false;
    XrViewLocateInfo vli = {XR_TYPE_VIEW_LOCATE_INFO};
    vli.viewConfigurationType = XR_VIEW_CONFIGURATION_TYPE_PRIMARY_STEREO;
    vli.displayTime = frameState.predictedDisplayTime;
    vli.space = appSpace;
    XrViewState vs = {XR_TYPE_VIEW_STATE};
    uint32_t n = 0;
    if (XR_SUCCEEDED(xrLocateViews(session, &vli, &vs, (uint32_t)views.size(), &n, views.data()))
            && (vs.viewStateFlags & XR_VIEW_STATE_ORIENTATION_VALID_BIT))
    {
        viewsValid = true;
        for (uint32_t i = 0; i < n; i++)
        {
            Eye& e = eyes[i];
            const XrPosef& p = views[i].pose;
            e.position[0] = p.position.x;
            e.position[1] = p.position.y;
            e.position[2] = p.position.z;
            e.orientation[0] = p.orientation.x;
            e.orientation[1] = p.orientation.y;
            e.orientation[2] = p.orientation.z;
            e.orientation[3] = p.orientation.w;
            e.tanLeft = tanf(views[i].fov.angleLeft);
            e.tanRight = tanf(views[i].fov.angleRight);
            e.tanUp = tanf(views[i].fov.angleUp);
            e.tanDown = tanf(views[i].fov.angleDown);
        }
    }

    updateInput();
    return true;
}


// rotate v by quaternion q (x, y, z, w)
static void rotate(const XrQuaternionf& q, const float v[3], float out[3])
{
    // t = 2 * cross(q.xyz, v); out = v + w * t + cross(q.xyz, t)
    const float t[3] = { 2.0f * (q.y * v[2] - q.z * v[1]),
                         2.0f * (q.z * v[0] - q.x * v[2]),
                         2.0f * (q.x * v[1] - q.y * v[0])
                       };
    out[0] = v[0] + q.w * t[0] + (q.y * t[2] - q.z * t[1]);
    out[1] = v[1] + q.w * t[1] + (q.z * t[0] - q.x * t[2]);
    out[2] = v[2] + q.w * t[2] + (q.x * t[1] - q.y * t[0]);
}


void OpenXRSystem::updateInput()
{
    if (state != XR_SESSION_STATE_FOCUSED)
    {
        // e.g. the system menu is open: stop driving
        stick[0][0] = stick[0][1] = stick[1][0] = stick[1][1] = 0.0f;
        buttons = 0;
        return;
    }

    XrActiveActionSet active = { actionSet, XR_NULL_PATH };
    XrActionsSyncInfo sync = {XR_TYPE_ACTIONS_SYNC_INFO};
    sync.countActiveActionSets = 1;
    sync.activeActionSets = &active;
    if (XR_FAILED(xrSyncActions(session, &sync)))
        return;

    bool select[2] = { false, false }, back = false;
    bool newPull = false;           // a trigger was pulled since the last sync
    for (int h = 0; h < 2; h++)
    {
        XrActionStateGetInfo gi = {XR_TYPE_ACTION_STATE_GET_INFO};
        gi.subactionPath = handPath[h];
        XrActionStateBoolean st = {XR_TYPE_ACTION_STATE_BOOLEAN};
        gi.action = selectAction;
        if (XR_SUCCEEDED(xrGetActionStateBoolean(session, &gi, &st)) && st.isActive)
        {
            select[h] = st.currentState;
            // the hand that last pulled its trigger owns the pointer
            if (st.changedSinceLastSync && st.currentState)
            {
                activeHand = h;
                newPull = true;
            }
        }
        gi.action = backAction;
        st = XrActionStateBoolean{XR_TYPE_ACTION_STATE_BOOLEAN};
        if (XR_SUCCEEDED(xrGetActionStateBoolean(session, &gi, &st)) && st.isActive)
            back = back || st.currentState;
    }

    // thumbsticks and game buttons
    for (int h = 0; h < 2; h++)
    {
        XrActionStateGetInfo gi = {XR_TYPE_ACTION_STATE_GET_INFO};
        gi.action = moveAction;
        gi.subactionPath = handPath[h];
        XrActionStateVector2f st = {XR_TYPE_ACTION_STATE_VECTOR2F};
        stick[h][0] = stick[h][1] = 0.0f;
        if (XR_SUCCEEDED(xrGetActionStateVector2f(session, &gi, &st)) && st.isActive)
        {
            stick[h][0] = st.currentState.x;
            stick[h][1] = st.currentState.y;
        }
    }
    buttons = 0;
    for (int b = 0; b < ButtonCount; b++)
    {
        if (b == ChatButton)
            continue;
        XrActionStateGetInfo gi = {XR_TYPE_ACTION_STATE_GET_INFO};
        gi.action = buttonAction[b];
        XrActionStateBoolean st = {XR_TYPE_ACTION_STATE_BOOLEAN};
        if (XR_SUCCEEDED(xrGetActionStateBoolean(session, &gi, &st)) && st.isActive && st.currentState)
            buttons |= 1ul << b;
    }
    bool bothRests = true;
    for (int h = 0; h < 2; h++)
    {
        XrActionStateGetInfo gi = {XR_TYPE_ACTION_STATE_GET_INFO};
        gi.action = thumbrestAction;
        gi.subactionPath = handPath[h];
        XrActionStateBoolean st = {XR_TYPE_ACTION_STATE_BOOLEAN};
        if (!XR_SUCCEEDED(xrGetActionStateBoolean(session, &gi, &st)) || !st.isActive ||
                !st.currentState)
            bothRests = false;
    }
    // only while playing: in a menu (pointer on) the chat would open hidden
    // behind it and take the arrow keys; with the keyboard open it's not needed
    if (!bothRests || pointerEnabled)
        thumbrestSince = 0;
    else if (thumbrestSince == 0)
        thumbrestSince = frameState.predictedDisplayTime;
    else if (frameState.predictedDisplayTime - thumbrestSince > 300000000)   // 0.3 s
        buttons |= 1ul << ChatButton;

    // controller ray -> the nearest panel it hits
    pointerValid = false;
    kbPointerValid = false;
    rayValid = false;
    rayHit = false;
    XrSpaceLocation loc = {XR_TYPE_SPACE_LOCATION};
    if (XR_SUCCEEDED(xrLocateSpace(aimSpace[activeHand], appSpace,
                                   frameState.predictedDisplayTime, &loc)) &&
            (loc.locationFlags & XR_SPACE_LOCATION_POSITION_VALID_BIT) &&
            (loc.locationFlags & XR_SPACE_LOCATION_ORIENTATION_VALID_BIT))
    {
        const float forward[3] = { 0.0f, 0.0f, -1.0f };
        float dir[3];
        rotate(loc.pose.orientation, forward, dir);
        rayValid = true;
        rayStart = loc.pose.position;
        for (int k = 0; k < 3; k++)
            rayDir[k] = dir[k];
        rayLength = 1.5f;               // pointing at no panel
        float nearest = 1e9f;
        for (size_t i = 0; i < pointerTargets.size(); i++)
        {
            const PointerTarget& pt = pointerTargets[i];
            // ray in the panel's frame (the panel is its x/y plane)
            const XrQuaternionf inv = { -pt.pose.orientation.x, -pt.pose.orientation.y,
                                        -pt.pose.orientation.z, pt.pose.orientation.w
                                      };
            const float rel[3] = { loc.pose.position.x - pt.pose.position.x,
                                   loc.pose.position.y - pt.pose.position.y,
                                   loc.pose.position.z - pt.pose.position.z
                                 };
            float o[3], d[3];
            rotate(inv, rel, o);
            rotate(inv, dir, d);
            if (d[2] > -1e-4f)
                continue;                   // parallel or from behind
            const float t = -o[2] / d[2];
            if (t <= 0.0f || t >= nearest)
                continue;
            const float u = (o[0] + t * d[0]) / pt.size.width + 0.5f;
            const float v = (o[1] + t * d[1]) / pt.size.height + 0.5f;   // from the bottom
            if (u < 0.0f || u >= 1.0f || v < 0.0f || v >= 1.0f)
                continue;
            nearest = t;
            rayHit = true;
            rayLength = t;
            rayHitOrientation = pt.pose.orientation;
            const Swapchain& chain = pt.keyboard ? kbChain : uiChain;
            const int x = pt.rect.x + (int)(u * pt.rect.w);
            const int y = chain.height - 1 - (pt.rect.y + (int)(v * pt.rect.h));
            pointerValid = !pt.keyboard;
            kbPointerValid = pt.keyboard;
            if (pt.keyboard)
            {
                kbPointerX = x;
                kbPointerY = y;
            }
            else
            {
                pointerX = x;
                pointerY = y;
            }
        }
    }

    if (pointerEnabled && pointerValid && (pointerX != lastSentX || pointerY != lastSentY))
        pushMouseMotion(pointerX, pointerY);
    updateMenuNavigation();

    // trigger: a click where the controller points at the UI panel; in a
    // menu, pointing away from the panel it confirms the selected entry
    const bool selectNow = select[activeHand];
    if (newPull && selectDown)
    {
        // the other trigger while one is still held (left then right, fast):
        // its own click, so it fires a second shot right away
        if (!selectIsEnter)
        {
            pushMouseButton(false);
            pushMouseButton(true);
        }
    }
    else if (selectNow != selectDown)
    {
        selectDown = selectNow;
        if (selectNow)
            // (not while chatting: that would send the message)
            selectIsEnter = pointerEnabled && menuLayout && !pointerValid && !kbPointerValid;
        if (selectIsEnter)
            pushKey(SDLK_RETURN, SDL_SCANCODE_RETURN, selectNow);
        else
            pushMouseButton(selectNow);
    }

    // A in a menu: confirm the selected entry
    const bool acceptNow = uiInput() && (buttons & 1ul);
    if (acceptNow != menuAccept)
    {
        menuAccept = acceptNow;
        pushKey(SDLK_RETURN, SDL_SCANCODE_RETURN, acceptNow);
    }
    if (back != backDown)
    {
        backDown = back;
        pushEscape(back);
    }
}


void OpenXRSystem::pushMouseMotion(int x, int y)
{
    SDL_Event ev;
    memset(&ev, 0, sizeof(ev));
    ev.type = SDL_MOUSEMOTION;
    ev.motion.windowID = SDL_GetWindowID(SDL_GL_GetCurrentWindow());
    ev.motion.x = x;
    ev.motion.y = y;
    ev.motion.xrel = (lastSentX < 0) ? 0 : x - lastSentX;
    ev.motion.yrel = (lastSentY < 0) ? 0 : y - lastSentY;
    SDL_PushEvent(&ev);
    lastSentX = x;
    lastSentY = y;
}


void OpenXRSystem::pushMouseButton(bool pressed)
{
    SDL_Event ev;
    memset(&ev, 0, sizeof(ev));
    ev.type = pressed ? SDL_MOUSEBUTTONDOWN : SDL_MOUSEBUTTONUP;
    ev.button.windowID = SDL_GetWindowID(SDL_GL_GetCurrentWindow());
    ev.button.button = SDL_BUTTON_LEFT;
    ev.button.state = pressed ? SDL_PRESSED : SDL_RELEASED;
    ev.button.clicks = 1;
    ev.button.x = pointerX;
    ev.button.y = pointerY;
    SDL_PushEvent(&ev);
}


void OpenXRSystem::updateMenuNavigation()
{
    // the stick pushed furthest (either hand) gives the direction
    float x = 0.0f, y = 0.0f;
    for (int h = 0; h < 2; h++)
    {
        if (fabsf(stick[h][0]) > fabsf(x)) x = stick[h][0];
        if (fabsf(stick[h][1]) > fabsf(y)) y = stick[h][1];
    }
    int dir = navDirection;
    const float press = 0.6f, release = 0.3f;   // hysteresis
    if (!pointerEnabled)
        dir = NavNone;
    else if (navDirection == NavNone || fmaxf(fabsf(x), fabsf(y)) < release)
    {
        if (fabsf(y) >= press && fabsf(y) >= fabsf(x))
            dir = (y > 0.0f) ? NavUp : NavDown;
        else if (fabsf(x) >= press)
            dir = (x > 0.0f) ? NavRight : NavLeft;
        else
            dir = NavNone;
    }

    static const SDL_Keycode syms[] = { 0, SDLK_UP, SDLK_DOWN, SDLK_LEFT, SDLK_RIGHT };
    static const SDL_Scancode codes[] = { SDL_SCANCODE_UNKNOWN, SDL_SCANCODE_UP,
                                          SDL_SCANCODE_DOWN, SDL_SCANCODE_LEFT,
                                          SDL_SCANCODE_RIGHT
                                        };
    const XrTime now = frameState.predictedDisplayTime;
    const XrTime firstDelay = 400000000, repeatDelay = 120000000;  // ns
    if (dir != navDirection)
    {
        navDirection = dir;
        if (dir != NavNone)
        {
            pushKey(syms[dir], codes[dir], true);
            pushKey(syms[dir], codes[dir], false);
            navNextRepeat = now + firstDelay;
        }
    }
    else if (dir != NavNone && now >= navNextRepeat)
    {
        pushKey(syms[dir], codes[dir], true);
        pushKey(syms[dir], codes[dir], false);
        navNextRepeat = now + repeatDelay;
    }
}


void OpenXRSystem::pushKey(SDL_Keycode sym, SDL_Scancode code, bool pressed)
{
    SDL_Event ev;
    memset(&ev, 0, sizeof(ev));
    ev.type = pressed ? SDL_KEYDOWN : SDL_KEYUP;
    ev.key.windowID = SDL_GetWindowID(SDL_GL_GetCurrentWindow());
    ev.key.state = pressed ? SDL_PRESSED : SDL_RELEASED;
    ev.key.keysym.scancode = code;
    ev.key.keysym.sym = sym;
    SDL_PushEvent(&ev);
}


void OpenXRSystem::pushEscape(bool pressed)
{
    SDL_Event ev;
    memset(&ev, 0, sizeof(ev));
    ev.type = pressed ? SDL_KEYDOWN : SDL_KEYUP;
    ev.key.windowID = SDL_GetWindowID(SDL_GL_GetCurrentWindow());
    ev.key.state = pressed ? SDL_PRESSED : SDL_RELEASED;
    ev.key.keysym.scancode = SDL_SCANCODE_ESCAPE;
    ev.key.keysym.sym = SDLK_ESCAPE;
    SDL_PushEvent(&ev);
}


void OpenXRSystem::acquire(Swapchain& sc)
{
    if (sc.acquired >= 0)
        return;
    uint32_t index = 0;
    XrSwapchainImageAcquireInfo ai = {XR_TYPE_SWAPCHAIN_IMAGE_ACQUIRE_INFO};
    if (XR_FAILED(xrAcquireSwapchainImage(sc.handle, &ai, &index)))
        return;
    XrSwapchainImageWaitInfo wi = {XR_TYPE_SWAPCHAIN_IMAGE_WAIT_INFO};
    wi.timeout = XR_INFINITE_DURATION;
    xrWaitSwapchainImage(sc.handle, &wi);
    sc.acquired = (int)index;
}


void OpenXRSystem::bindFramebuffer(GLuint fbo)
{
    gl4es_bzFlush();
    gl4es_bzSetMainFBO(fbo);
    if (srgbWriteControl)
        gl.Disable(GL_FRAMEBUFFER_SRGB_EXT);
}


void OpenXRSystem::bindEye(int i)
{
    Swapchain& sc = eyeChains[i];
    acquire(sc);
    if (sc.acquired >= 0)
        bindFramebuffer(sc.fbos[sc.acquired]);
}


void OpenXRSystem::bindUI()
{
    acquire(uiChain);
    if (uiChain.acquired < 0)
        return;
    bindFramebuffer(uiChain.fbos[uiChain.acquired]);
    // transparent where the UI draws nothing (through gl4es, which tracks
    // the clear color and the viewport)
    glViewport(0, 0, uiChain.width, uiChain.height);
    // the scissor box is still the one of the (differently sized) eye pass
    glScissor(0, 0, uiChain.width, uiChain.height);
    glClearColor(0.0f, 0.0f, 0.0f, 0.0f);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT | GL_STENCIL_BUFFER_BIT);
    uiRendered = true;
}


void OpenXRSystem::bindKeyboard()
{
    acquire(kbChain);
    if (kbChain.acquired < 0)
        return;
    bindFramebuffer(kbChain.fbos[kbChain.acquired]);
    glViewport(0, 0, kbChain.width, kbChain.height);
    glScissor(0, 0, kbChain.width, kbChain.height);
    glClearColor(0.0f, 0.0f, 0.0f, 0.0f);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT | GL_STENCIL_BUFFER_BIT);
    kbRendered = true;
}


// Debugging aid: if $HOME/capture.request exists, save the left eye image
// and the UI image of this frame to $HOME/capture.ppm and capture-ui.ppm
// (fetch them with adb, see android/README.md).
static void writePPM(const std::string& path, const std::vector<unsigned char>& rgba,
                     int width, int height)
{
    FILE* f = fopen(path.c_str(), "wb");
    if (!f)
        return;
    fprintf(f, "P6\n%d %d\n255\n", width, height);
    for (int y = height - 1; y >= 0; y--)        // GL rows are bottom-up
        for (int x = 0; x < width; x++)
            fwrite(&rgba[((size_t)y * width + x) * 4], 1, 3, f);
    fclose(f);
}

void OpenXRSystem::captureIfRequested()
{
    const char* home = getenv("HOME");
    if (!home || eyeChains.empty() || eyeChains[0].acquired < 0)
        return;
    const std::string request = std::string(home) + "/capture.request";
    if (access(request.c_str(), F_OK) != 0)
        return;
    unlink(request.c_str());

    const Swapchain* chains[3] = { &eyeChains[0], &uiChain, &kbChain };
    const char* names[3] = { "/capture.ppm", "/capture-ui.ppm", "/capture-kb.ppm" };
    for (int i = 0; i < 3; i++)
    {
        const Swapchain& sc = *chains[i];
        if (sc.acquired < 0)
            continue;
        std::vector<unsigned char> pixels((size_t)sc.width * sc.height * 4);
        gl.BindFramebuffer(GL_FRAMEBUFFER, sc.fbos[sc.acquired]);
        gl.ReadPixels(0, 0, sc.width, sc.height, GL_RGBA, GL_UNSIGNED_BYTE, pixels.data());
        writePPM(std::string(home) + names[i], pixels, sc.width, sc.height);
    }
    LOGI("captured eye and UI images to %s", home);
}


void OpenXRSystem::addQuad(std::vector<XrCompositionLayerQuad>& quads, const Rect& rect,
                           const XrVector3f& position, float width, bool faceHead) const
{
    if (rect.w <= 0 || rect.h <= 0 || width <= 0.0f)
        return;
    XrCompositionLayerQuad quad = {XR_TYPE_COMPOSITION_LAYER_QUAD};
    quad.layerFlags = XR_COMPOSITION_LAYER_BLEND_TEXTURE_SOURCE_ALPHA_BIT |
                      XR_COMPOSITION_LAYER_UNPREMULTIPLIED_ALPHA_BIT;
    quad.space = appSpace;
    quad.eyeVisibility = XR_EYE_VISIBILITY_BOTH;
    quad.subImage.swapchain = uiChain.handle;
    // OpenGL images: the offset counts from the bottom-left, like the rect
    quad.subImage.imageRect.offset = {rect.x, rect.y};
    quad.subImage.imageRect.extent = {rect.w, rect.h};
    quad.pose.position = position;
    quad.pose.orientation = {0.0f, 0.0f, 0.0f, 1.0f};
    if (faceHead)
    {
        // turn the quad's normal (+z) towards the start position of the head
        float n[3] = { -position.x, -position.y, -position.z };
        const float len = sqrtf(n[0] * n[0] + n[1] * n[1] + n[2] * n[2]);
        for (int k = 0; k < 3; k++)
            n[k] /= len;
        // shortest rotation from (0,0,1) to n
        float q[4] = { -n[1], n[0], 0.0f, 1.0f + n[2] };
        const float ql = sqrtf(q[0] * q[0] + q[1] * q[1] + q[3] * q[3]);
        quad.pose.orientation = { q[0] / ql, q[1] / ql, 0.0f, q[3] / ql };
    }
    quad.size = { width, width * (float)rect.h / (float)rect.w };
    quads.push_back(quad);
}


// the ray image (once): the ray along y (the controller at the bottom,
// bright there and fading towards the tip, soft edges), above it the dot
void OpenXRSystem::fillRayImage()
{
    acquire(rayChain);
    if (rayChain.acquired < 0)
        return;
    const int w = RayTexWidth, h = RayTexLength + RayDotSize;
    std::vector<unsigned char> pixels((size_t)w * h * 4, 0);
    for (int y = 0; y < h; y++)
        for (int x = 0; x < w; x++)
        {
            unsigned char* p = &pixels[((size_t)y * w + x) * 4];
            float a;
            if (y < RayTexLength)
            {
                const float t = (y + 0.5f) / RayTexLength;
                const float across = fabsf((x + 0.5f) / w - 0.5f) * 2.0f;
                a = (1.0f - across * across) * 0.85f * (1.0f - 0.65f * t);
                a *= std::min(1.0f, t / 0.04f);    // fade in at the controller
            }
            else
            {
                const float dx = (x + 0.5f) - 0.5f * w;
                const float dy = (y - RayTexLength + 0.5f) - 0.5f * RayDotSize;
                const float r = sqrtf(dx * dx + dy * dy) / (0.5f * RayDotSize);
                a = std::min(1.0f, std::max(0.0f, (1.0f - r) * 6.0f));
            }
            p[0] = p[1] = p[2] = 255;
            p[3] = (unsigned char)(255.0f * a + 0.5f);
        }
    GLint old = 0;
    gl.GetIntegerv(GL_TEXTURE_BINDING_2D, &old);
    gl.BindTexture(GL_TEXTURE_2D, rayChain.images[rayChain.acquired].image);
    gl.TexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, w, h, GL_RGBA, GL_UNSIGNED_BYTE, pixels.data());
    gl.BindTexture(GL_TEXTURE_2D, (GLuint)old);
    rayImageDone = true;
}


// the rotation whose x, y and z axes are the given (orthonormal) vectors
static XrQuaternionf basisToQuat(const float x[3], const float y[3], const float z[3])
{
    XrQuaternionf q;
    const float tr = x[0] + y[1] + z[2];
    if (tr > 0.0f)
    {
        const float s = 2.0f * sqrtf(tr + 1.0f);
        q.w = 0.25f * s;
        q.x = (y[2] - z[1]) / s;
        q.y = (z[0] - x[2]) / s;
        q.z = (x[1] - y[0]) / s;
    }
    else if (x[0] > y[1] && x[0] > z[2])
    {
        const float s = 2.0f * sqrtf(1.0f + x[0] - y[1] - z[2]);
        q.w = (y[2] - z[1]) / s;
        q.x = 0.25f * s;
        q.y = (y[0] + x[1]) / s;
        q.z = (z[0] + x[2]) / s;
    }
    else if (y[1] > z[2])
    {
        const float s = 2.0f * sqrtf(1.0f + y[1] - x[0] - z[2]);
        q.w = (z[0] - x[2]) / s;
        q.x = (y[0] + x[1]) / s;
        q.y = 0.25f * s;
        q.z = (z[1] + y[2]) / s;
    }
    else
    {
        const float s = 2.0f * sqrtf(1.0f + z[2] - x[0] - y[1]);
        q.w = (x[1] - y[0]) / s;
        q.x = (z[0] + x[2]) / s;
        q.y = (z[1] + y[2]) / s;
        q.z = 0.25f * s;
    }
    return q;
}


void OpenXRSystem::addRayQuads(std::vector<XrCompositionLayerQuad>& quads) const
{
    if (!pointerEnabled || !rayValid || !rayImageDone || views.empty() || rayLength < 0.05f)
        return;
    XrCompositionLayerQuad quad = {XR_TYPE_COMPOSITION_LAYER_QUAD};
    quad.layerFlags = XR_COMPOSITION_LAYER_BLEND_TEXTURE_SOURCE_ALPHA_BIT |
                      XR_COMPOSITION_LAYER_UNPREMULTIPLIED_ALPHA_BIT;
    quad.space = appSpace;
    quad.eyeVisibility = XR_EYE_VISIBILITY_BOTH;
    quad.subImage.swapchain = rayChain.handle;

    // the ray: a thin strip along it, turned around it to face the head
    float head[3] = { 0.0f, 0.0f, 0.0f };
    for (size_t i = 0; i < views.size(); i++)
    {
        head[0] += views[i].pose.position.x / views.size();
        head[1] += views[i].pose.position.y / views.size();
        head[2] += views[i].pose.position.z / views.size();
    }
    const float c[3] = { rayStart.x + 0.5f * rayLength * rayDir[0],
                         rayStart.y + 0.5f * rayLength * rayDir[1],
                         rayStart.z + 0.5f * rayLength * rayDir[2]
                       };
    float z[3] = { head[0] - c[0], head[1] - c[1], head[2] - c[2] };
    const float along = z[0] * rayDir[0] + z[1] * rayDir[1] + z[2] * rayDir[2];
    for (int k = 0; k < 3; k++)
        z[k] -= along * rayDir[k];
    const float zl = sqrtf(z[0] * z[0] + z[1] * z[1] + z[2] * z[2]);
    if (zl < 1e-4f)
        return;                         // looking straight along the ray
    for (int k = 0; k < 3; k++)
        z[k] /= zl;
    const float* y = rayDir;
    const float x[3] = { y[1] * z[2] - y[2] * z[1],
                         y[2] * z[0] - y[0] * z[2],
                         y[0] * z[1] - y[1] * z[0]
                       };
    quad.pose.orientation = basisToQuat(x, y, z);
    quad.pose.position = { c[0], c[1], c[2] };
    quad.size = { 0.006f, rayLength };
    quad.subImage.imageRect.offset = {0, 0};
    quad.subImage.imageRect.extent = {RayTexWidth, RayTexLength};
    quads.push_back(quad);

    // the dot on the panel
    if (rayHit)
    {
        const float d = 0.012f + 0.006f * rayLength;
        quad.pose.orientation = rayHitOrientation;
        quad.pose.position = { rayStart.x + rayLength * rayDir[0],
                               rayStart.y + rayLength * rayDir[1],
                               rayStart.z + rayLength * rayDir[2]
                             };
        quad.size = { d, d };
        quad.subImage.imageRect.offset = {0, RayTexLength};
        quad.subImage.imageRect.extent = {RayTexWidth, RayDotSize};
        quads.push_back(quad);
    }
}


void OpenXRSystem::endFrame()
{
    if (!frameStarted)
        return;
    frameStarted = false;

    gl4es_bzFlush();
    captureIfRequested();
    gl4es_bzSetMainFBO(0);

    bool eyesRendered = true;
    for (size_t i = 0; i < eyeChains.size(); i++)
        if (eyeChains[i].acquired < 0)
            eyesRendered = false;

    std::vector<Swapchain*> chains;
    for (size_t i = 0; i < eyeChains.size(); i++)
        chains.push_back(&eyeChains[i]);
    if (uiRendered && uiChain.acquired >= 0)
        uiHasImage = true;
    chains.push_back(&uiChain);
    chains.push_back(&kbChain);
    if (!rayImageDone)
        fillRayImage();
    chains.push_back(&rayChain);
    for (size_t i = 0; i < chains.size(); i++)
    {
        if (chains[i]->acquired >= 0)
        {
            XrSwapchainImageReleaseInfo ri = {XR_TYPE_SWAPCHAIN_IMAGE_RELEASE_INFO};
            xrReleaseSwapchainImage(chains[i]->handle, &ri);
            chains[i]->acquired = -1;
        }
    }

    std::vector<XrCompositionLayerProjectionView> projViews(eyes.size(),
            {XR_TYPE_COMPOSITION_LAYER_PROJECTION_VIEW});
    XrCompositionLayerProjection proj = {XR_TYPE_COMPOSITION_LAYER_PROJECTION};
    std::vector<XrCompositionLayerQuad> quads;
    quads.reserve(6);
    std::vector<PointerTarget> targets;
    std::vector<XrCompositionLayerBaseHeader*> layers;

    if (shouldRender() && eyesRendered)
    {
        for (size_t i = 0; i < eyes.size(); i++)
        {
            projViews[i].pose = views[i].pose;
            projViews[i].fov = views[i].fov;
            projViews[i].subImage.swapchain = eyeChains[i].handle;
            projViews[i].subImage.imageRect.offset = {0, 0};
            projViews[i].subImage.imageRect.extent = {eyeChains[i].width, eyeChains[i].height};
        }
        proj.space = appSpace;
        proj.viewCount = (uint32_t)projViews.size();
        proj.views = projViews.data();
        layers.push_back((XrCompositionLayerBaseHeader*)&proj);

        // the UI need not be drawn in every frame: the last image stays
        const bool uiShown = uiRendered || uiHasImage;
        if (uiShown && menuLayout)
        {
            // the whole UI as one panel (menus, pointer)
            const Rect all = { 0, 0, uiChain.width, uiChain.height };
            addQuad(quads, all, {panelCenter[0], panelCenter[1], panelCenter[2]},
                    panelWidth, false);
            targets.push_back({quads.back().pose, quads.back().size, all, false});
        }
        else if (uiShown)
        {
            // HUD: far away, scaled so its pixels line up with the 3D view
            // (the window width spans the game's horizontal field of view)
            const float metersPerPixel = 2.0f * hudDistance * tanf(0.5f * hudFov) /
                                         (float)uiChain.width;
            const float cx = (float)hudRect.x + 0.5f * hudRect.w - 0.5f * uiChain.width;
            const float cy = (float)hudRect.y + 0.5f * hudRect.h - (float)hudViewCenterY;
            addQuad(quads, hudRect, {cx * metersPerPixel, cy * metersPerPixel, -hudDistance},
                    hudRect.w * metersPerPixel, false);
            // radar and messages: instruments low in front, facing the head.
            // Their size follows their size in pixels (the GUI options radar
            // size, panel height): at the defaults (radar 438 pixels, messages
            // 1478 pixels wide) the radar is 0.26 m and the messages 0.60 m
            // wide. They stand on a fixed bottom line and grow up and outward
            // from the middle; the radar is on the side the options put it.
            const float radarScale = 0.26f / 438.0f;
            const float messageScale = 0.60f / 1478.0f;
            const bool radarRight = radarRect.w > 0 && messageRect.w > 0 &&
                                    radarRect.x > messageRect.x;
            const float side = radarRight ? -1.0f : 1.0f;   // messages side
            if (radarRect.w > 0)
            {
                const float rw = radarRect.w * radarScale, rh = radarRect.h * radarScale;
                const float rx = -side * (0.17f + 0.5f * rw);
                addQuad(quads, radarRect, {rx, -0.49f + 0.5f * rh, -0.62f}, rw, true);
                targets.push_back({quads.back().pose, quads.back().size, radarRect, false});
            }
            if (messageRect.w > 0)
            {
                const float mw = messageRect.w * messageScale, mh = messageRect.h * messageScale;
                // without a radar the messages are centered
                const float mx = radarRect.w > 0 ? side * (0.10f + 0.5f * mw) : 0.0f;
                addQuad(quads, messageRect, {mx, -0.47f + 0.5f * mh, -0.66f}, mw, true);
                targets.push_back({quads.back().pose, quads.back().size, messageRect, false});
            }
            // keyboard: below them, straight ahead
            if (kbRendered)
            {
                const Rect all = { 0, 0, kbChain.width, kbChain.height };
                const float kw = 0.80f, kh = kw * kbChain.height / kbChain.width;
                const size_t n = quads.size();
                addQuad(quads, all, {0.0f, -0.52f - 0.5f * kh, -0.58f}, kw, true);
                if (quads.size() > n)
                {
                    quads.back().subImage.swapchain = kbChain.handle;
                    targets.push_back({quads.back().pose, quads.back().size, all, true});
                }
            }
        }
        addRayQuads(quads);             // last: on top of the panels
        for (size_t i = 0; i < quads.size(); i++)
            layers.push_back((XrCompositionLayerBaseHeader*)&quads[i]);
        pointerTargets = targets;
    }

    XrFrameEndInfo ei = {XR_TYPE_FRAME_END_INFO};
    ei.displayTime = frameState.predictedDisplayTime;
    ei.environmentBlendMode = XR_ENVIRONMENT_BLEND_MODE_OPAQUE;
    ei.layerCount = (uint32_t)layers.size();
    ei.layers = layers.data();
    xrEndFrame(session, &ei);
}

} // anonymous namespace


static OpenXRSystem* theSystem = NULL;

VRSystem* VRSystem::current()
{
    return theSystem;
}

VRSystem* VRSystem::get()
{
    static bool tried = false;
    OpenXRSystem*& system = theSystem;
    if (!tried)
    {
        tried = true;
        system = new OpenXRSystem;
        if (!system->init())
        {
            LOGE("OpenXR initialization failed, using the flat window");
            // the partially initialized object is kept: tearing down
            // OpenXR objects here is not worth the risk
            gl4es_bzSetMainFBO(0);
            system = NULL;
        }
    }
    return system;
}


/* The Quest controllers as a joystick for the game:
 *  x = turn (left or right thumbstick, whichever is pushed further),
 *  y = speed (left thumbstick), buttons as in VRSystem::getButtons().
 * Tank drive (VRSystem::setTankDrive()): the left thumbstick's up/down
 *  drives the left tread, the right one's the right tread: speed = their
 *  average, turn = their difference (one tread: a curve; both opposite:
 *  turning on the spot, fastest).
 * Turret steering (VRSystem::setTurretSteering()): only the left thumbstick
 *  drives and turns, the right one turns the turret (see playing.cxx).
 * Axes follow the SDL convention: x right positive, y down positive. */
class VRJoystick : public BzfJoystick
{
public:
    bool    joystick() const
    {
        return VRSystem::current() != NULL;
    }
    void    getJoy(float& x, float& y)
    {
        x = y = 0.0f;
        VRSystem* vr = VRSystem::current();
        if (!vr)
            return;
        float lx, ly, rx, ry;
        vr->getThumbstick(VRSystem::LeftHand, lx, ly);
        vr->getThumbstick(VRSystem::RightHand, rx, ry);
        if (vr->getTankDrive())
        {
            // left tread forward, right one back: turn right
            x = 0.5f * (ly - ry);
            y = -0.5f * (ly + ry);
            return;
        }
        if (vr->getTurretSteering())
        {
            x = lx;
            y = -ly;
            return;
        }
        x = (fabsf(rx) > fabsf(lx)) ? rx : lx;
        y = -ly;
    }
    unsigned long getJoyButtons()
    {
        VRSystem* vr = VRSystem::current();
        return vr ? vr->getButtons() : 0;
    }
    void    getJoyDevices(std::vector<std::string> &list) const
    {
        list.clear();
        list.push_back("Quest controllers");
    }
};

BzfJoystick* createVRJoystick()
{
    return new VRJoystick;
}

#endif // __ANDROID__ && HAVE_OPENXR

// Local Variables: ***
// mode: C++ ***
// tab-width: 4 ***
// c-basic-offset: 4 ***
// indent-tabs-mode: nil ***
// End: ***
// ex: shiftwidth=4 tabstop=4
