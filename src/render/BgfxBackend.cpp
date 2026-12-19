#include "render/BgfxBackend.hpp"

#include <spdlog/spdlog.h>

#if defined(__linux__)

#include <X11/Xlib.h>
#include <X11/Xutil.h>
#include <X11/keysym.h>
#include <X11/XKBlib.h>
#include <X11/Xatom.h>

namespace ehb
{
    namespace
    {
        // Classic GLSL syntax: bgfx prepends its own #version directive and rewrites
        // attribute/varying/texture2D/gl_FragColor for the active GL version at compile time.
        const char s_presentVertexShader[] =
            "attribute vec4 a_position;\n"
            "attribute vec2 a_texcoord0;\n"
            "varying vec2 var_texcoord0;\n"
            "\n"
            "void main()\n"
            "{\n"
            "    var_texcoord0 = a_texcoord0;\n"
            "    gl_Position = a_position;\n"
            "}\n";

        const char s_presentFragmentShader[] =
            "uniform sampler2D tex0;\n"
            "varying vec2 var_texcoord0;\n"
            "\n"
            "void main()\n"
            "{\n"
            "    gl_FragColor = texture2D(tex0, var_texcoord0);\n"
            "}\n";

        // Fullscreen quad in clip space. glReadPixels returns the bottom row first,
        // so texture v=0 corresponds to the bottom of the frame.
        const float s_quadVertices[] = {
            -1.0f, -1.0f, 0.0f, 1.0f, 0.0f, 0.0f,
             1.0f, -1.0f, 0.0f, 1.0f, 1.0f, 0.0f,
             1.0f,  1.0f, 0.0f, 1.0f, 1.0f, 1.0f,
            -1.0f,  1.0f, 0.0f, 1.0f, 0.0f, 1.0f,
        };

        const uint16_t s_quadIndices[] = { 0, 1, 2, 0, 2, 3 };
    }

    bool BgfxBackend::init(RendererBackend backend, int x, int y, int width, int height, const std::string& title)
    {
        mWidth = width;
        mHeight = height;

        auto* display = XOpenDisplay(nullptr);

        if (display == nullptr)
        {
            spdlog::get("log")->error("BgfxBackend: XOpenDisplay failed");
            return false;
        }

        mDisplay = display;

        int screen = DefaultScreen(display);
        Window window = XCreateSimpleWindow(display, RootWindow(display, screen), x, y, width, height, 1,
                                            BlackPixel(display, screen), BlackPixel(display, screen));
        mWindow = reinterpret_cast<void*>(static_cast<uintptr_t>(window));

        XStoreName(display, window, title.c_str());

        XSelectInput(display, window, ExposureMask | KeyPressMask | KeyReleaseMask |
                             ButtonPressMask | ButtonReleaseMask | PointerMotionMask | StructureNotifyMask);

        const Atom wmDeleteWindow = XInternAtom(display, "WM_DELETE_WINDOW", False);
        XSetWMProtocols(display, window, &wmDeleteWindow, 1);

        XMapWindow(display, window);
        XFlush(display);

        bgfx::PlatformData platformData;
        platformData.ndt = display;
        platformData.nwh = reinterpret_cast<void*>(static_cast<uintptr_t>(window));

        bgfx::Init init;
        init.type = backend == RendererBackend::Vulkan ? bgfx::RendererType::Vulkan : bgfx::RendererType::OpenGL;
        init.platformData = platformData;
        init.resolution.width = static_cast<uint32_t>(width);
        init.resolution.height = static_cast<uint32_t>(height);
        init.resolution.reset = BGFX_RESET_VSYNC;

        if (!bgfx::init(init))
        {
            spdlog::get("log")->error("BgfxBackend: bgfx::init failed (renderer {})",
                                       static_cast<int>(init.type));
            return false;
        }

        bgfx::setDebug(BGFX_DEBUG_TEXT);

        if (!createPresentationResources())
        {
            bgfx::shutdown();

            XDestroyWindow(display, window);
            XCloseDisplay(display);

            mDisplay = nullptr;
            mWindow = nullptr;

            return false;
        }

        spdlog::get("log")->info("BgfxBackend: initialized with {} renderer, {}x{}",
                                  bgfx::getRendererName(bgfx::getRendererType()), width, height);

        mInitialized = true;

        return true;
    }

    bool BgfxBackend::createPresentationResources()
    {
        bgfx::ShaderHandle vsh = bgfx::createShader(
            bgfx::makeRef(s_presentVertexShader, static_cast<uint32_t>(sizeof(s_presentVertexShader) - 1)));
        bgfx::ShaderHandle fsh = bgfx::createShader(
            bgfx::makeRef(s_presentFragmentShader, static_cast<uint32_t>(sizeof(s_presentFragmentShader) - 1)));

        if (!bgfx::isValid(vsh) || !bgfx::isValid(fsh))
        {
            spdlog::get("log")->error("BgfxBackend: failed to compile presentation shaders");

            if (bgfx::isValid(vsh))
            {
                bgfx::destroy(vsh);
            }

            if (bgfx::isValid(fsh))
            {
                bgfx::destroy(fsh);
            }

            return false;
        }

        mProgram = bgfx::createProgram(vsh, fsh, true);
        mTextureUniform = bgfx::createUniform("tex0", bgfx::UniformType::Sampler);

        bgfx::VertexLayout layout;
        layout.begin()
              .add(bgfx::Attrib::Position, 4, bgfx::AttribType::Float)
              .add(bgfx::Attrib::TexCoord0, 2, bgfx::AttribType::Float)
              .end();

        mVertexBuffer = bgfx::createVertexBuffer(
            bgfx::makeRef(s_quadVertices, static_cast<uint32_t>(sizeof(s_quadVertices))), layout);
        mIndexBuffer = bgfx::createIndexBuffer(
            bgfx::makeRef(s_quadIndices, static_cast<uint32_t>(sizeof(s_quadIndices))));

        const bool ok = bgfx::isValid(mProgram)
                     && bgfx::isValid(mTextureUniform)
                     && bgfx::isValid(mVertexBuffer)
                     && bgfx::isValid(mIndexBuffer);

        if (!ok)
        {
            spdlog::get("log")->error("BgfxBackend: failed to create presentation resources");
            destroyPresentationResources();
        }

        return ok;
    }

    void BgfxBackend::destroyPresentationResources()
    {
        if (bgfx::isValid(mFrameTexture))
        {
            bgfx::destroy(mFrameTexture);
            mFrameTexture = BGFX_INVALID_HANDLE;
        }

        if (bgfx::isValid(mVertexBuffer))
        {
            bgfx::destroy(mVertexBuffer);
            mVertexBuffer = BGFX_INVALID_HANDLE;
        }

        if (bgfx::isValid(mIndexBuffer))
        {
            bgfx::destroy(mIndexBuffer);
            mIndexBuffer = BGFX_INVALID_HANDLE;
        }

        if (bgfx::isValid(mTextureUniform))
        {
            bgfx::destroy(mTextureUniform);
            mTextureUniform = BGFX_INVALID_HANDLE;
        }

        if (bgfx::isValid(mProgram))
        {
            bgfx::destroy(mProgram);
            mProgram = BGFX_INVALID_HANDLE;
        }

        mFrameTextureWidth = 0;
        mFrameTextureHeight = 0;
    }

    void BgfxBackend::shutdown()
    {
        if (!mInitialized)
        {
            return;
        }

        destroyPresentationResources();

        bgfx::shutdown();

        if (mDisplay != nullptr)
        {
            if (mWindow != nullptr)
            {
                XDestroyWindow(static_cast<Display*>(mDisplay),
                               static_cast<Window>(static_cast<uintptr_t>(reinterpret_cast<uintptr_t>(mWindow))));
            }

            XCloseDisplay(static_cast<Display*>(mDisplay));

            mDisplay = nullptr;
            mWindow = nullptr;
        }

        mInitialized = false;
    }

    void BgfxBackend::resize(int width, int height)
    {
        mWidth = width;
        mHeight = height;

        if (mDisplay != nullptr && mWindow != nullptr)
        {
            XResizeWindow(static_cast<Display*>(mDisplay),
                          static_cast<Window>(static_cast<uintptr_t>(reinterpret_cast<uintptr_t>(mWindow))),
                          static_cast<unsigned>(width), static_cast<unsigned>(height));
        }

        if (mInitialized)
        {
            bgfx::reset(static_cast<uint32_t>(width), static_cast<uint32_t>(height), BGFX_RESET_VSYNC);
        }
    }

    namespace
    {
        // Map an X11 key event the same way the osg x11 backend does: a single printable character
        // becomes its ascii code, anything else (function and navigation keys) stays a keysym.
        int adaptKey(Display* display, XKeyEvent& keyEvent)
        {
            char buffer[32];
            KeySym keysym = NoSymbol;
            const int numChars = XLookupString(&keyEvent, buffer, sizeof(buffer), &keysym, nullptr);

            const KeySym unmodifiedKeysym = XkbKeycodeToKeysym(display, keyEvent.keycode, 0, 0);

            if (numChars == 1 && (unmodifiedKeysym == NoSymbol || unmodifiedKeysym < 0x80))
            {
                return static_cast<unsigned char>(buffer[0]);
            }

            return static_cast<int>(unmodifiedKeysym != NoSymbol ? unmodifiedKeysym : keysym);
        }
    }

    bool BgfxBackend::pumpEvents()
    {
        if (mDisplay == nullptr)
        {
            return true;
        }

        auto* display = static_cast<Display*>(mDisplay);

        while (XPending(display) > 0)
        {
            XEvent event;
            XNextEvent(display, &event);

            X11Event forwarded;

            switch (event.type)
            {
                case ClientMessage:
                {
                    // WM_DELETE_WINDOW
                    if (static_cast<Atom>(event.xclient.data.l[0]) == XInternAtom(display, "WM_DELETE_WINDOW", False))
                    {
                        mQuit = true;
                    }
                    break;
                }
                case ConfigureNotify:
                {
                    if (event.xconfigure.width != mWidth || event.xconfigure.height != mHeight)
                    {
                        mWidth = event.xconfigure.width;
                        mHeight = event.xconfigure.height;

                        forwarded.kind = X11Event::Kind::Resize;
                        forwarded.width = mWidth;
                        forwarded.height = mHeight;

                        if (mEventCallback)
                        {
                            mEventCallback(forwarded);
                        }

                        if (mInitialized)
                        {
                            bgfx::reset(static_cast<uint32_t>(mWidth), static_cast<uint32_t>(mHeight), BGFX_RESET_VSYNC);
                        }
                    }
                    break;
                }
                case KeyPress:
                {
                    forwarded.kind = X11Event::Kind::KeyDown;
                    forwarded.key = adaptKey(display, event.xkey);
                    break;
                }
                case KeyRelease:
                {
                    forwarded.kind = X11Event::Kind::KeyUp;
                    forwarded.key = adaptKey(display, event.xkey);
                    break;
                }
                case ButtonPress:
                {
                    forwarded.kind = X11Event::Kind::MouseButtonPress;
                    forwarded.button = static_cast<int>(event.xbutton.button);
                    forwarded.x = event.xbutton.x;
                    forwarded.y = event.xbutton.y;
                    break;
                }
                case ButtonRelease:
                {
                    forwarded.kind = X11Event::Kind::MouseButtonRelease;
                    forwarded.button = static_cast<int>(event.xbutton.button);
                    forwarded.x = event.xbutton.x;
                    forwarded.y = event.xbutton.y;
                    break;
                }
                case MotionNotify:
                {
                    forwarded.kind = X11Event::Kind::MouseMove;
                    forwarded.x = event.xmotion.x;
                    forwarded.y = event.xmotion.y;
                    break;
                }
                default:
                    break;
            }

            if (mEventCallback && event.type != ConfigureNotify)
            {
                mEventCallback(forwarded);
            }
        }

        return !mQuit;
    }

    void BgfxBackend::beginFrame(float r, float g, float b, float a)
    {
        bgfx::setViewClear(0, BGFX_CLEAR_COLOR | BGFX_CLEAR_DEPTH,
                            static_cast<uint32_t>(r * 255.f) | (static_cast<uint32_t>(g * 255.f) << 8) |
                            (static_cast<uint32_t>(b * 255.f) << 16) | (static_cast<uint32_t>(a * 255.f) << 24),
                            1.0f, 0);

        bgfx::setViewRect(0, 0, 0, static_cast<uint16_t>(mWidth), static_cast<uint16_t>(mHeight));

        bgfx::touch(0);
    }

    bool BgfxBackend::present(const uint8_t* pixels, int width, int height)
    {
        if (!mInitialized || pixels == nullptr || width <= 0 || height <= 0)
        {
            return false;
        }

        if (!bgfx::isValid(mProgram) || !bgfx::isValid(mTextureUniform)
            || !bgfx::isValid(mVertexBuffer) || !bgfx::isValid(mIndexBuffer))
        {
            return false;
        }

        if (!bgfx::isValid(mFrameTexture) || mFrameTextureWidth != width || mFrameTextureHeight != height)
        {
            if (bgfx::isValid(mFrameTexture))
            {
                bgfx::destroy(mFrameTexture);
            }

            mFrameTexture = bgfx::createTexture2D(
                static_cast<uint16_t>(width), static_cast<uint16_t>(height),
                false, 1, bgfx::TextureFormat::RGBA8,
                BGFX_SAMPLER_U_CLAMP | BGFX_SAMPLER_V_CLAMP);

            if (!bgfx::isValid(mFrameTexture))
            {
                spdlog::get("log")->error("BgfxBackend: failed to create {}x{} frame texture", width, height);
                return false;
            }

            mFrameTextureWidth = width;
            mFrameTextureHeight = height;
        }

        bgfx::updateTexture2D(mFrameTexture, 0, 0, 0, 0,
                              static_cast<uint16_t>(width), static_cast<uint16_t>(height),
                              bgfx::makeRef(pixels, static_cast<uint32_t>(width) * 4u * static_cast<uint32_t>(height)));

        bgfx::setTexture(0, mTextureUniform, mFrameTexture);
        bgfx::setState(BGFX_STATE_WRITE_MASK);
        bgfx::setVertexBuffer(0, mVertexBuffer);
        bgfx::setIndexBuffer(mIndexBuffer);
        bgfx::submit(0, mProgram, 0, BGFX_DISCARD_ALL);

        return true;
    }

    void BgfxBackend::endFrame()
    {
        bgfx::frame();
    }
}

#else

    namespace ehb
    {
        bool BgfxBackend::init(RendererBackend, int, int, int, int, const std::string&)
        {
            spdlog::get("log")->error("BgfxBackend: the bgfx window backend is only supported on Linux/X11");
            return false;
        }

        void BgfxBackend::shutdown()
        {
        }

        void BgfxBackend::resize(int, int)
        {
        }

        bool BgfxBackend::pumpEvents()
        {
            return true;
        }

        void BgfxBackend::beginFrame(float, float, float, float)
        {
        }

        bool BgfxBackend::present(const uint8_t*, int, int)
        {
            return false;
        }

        void BgfxBackend::endFrame()
        {
        }
    }

#endif