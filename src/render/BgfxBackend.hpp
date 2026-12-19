#pragma once

#include <bgfx/bgfx.h>

#include <cstdint>
#include <functional>
#include <string>

namespace ehb
{
    enum class RendererBackend
    {
        OpenGL,
        Vulkan,
    };

    //! X11-level input event forwarded from the bgfx window to the osg event system.
    struct X11Event
    {
        enum class Kind
        {
            KeyDown,
            KeyUp,
            MouseButtonPress,
            MouseButtonRelease,
            MouseMove,
            Resize,
        };

        Kind kind = Kind::MouseMove;

        int key = 0;       //!< ASCII for printable keys, otherwise an X11 keysym (matches the osg key map)
        int button = 0;    //!< X11 button (1..3)
        int x = 0;
        int y = 0;
        int width = 0;
        int height = 0;
    };

    //! bgfx backend owning the single application window (X11) and driving bgfx frames.
    class BgfxBackend
    {
    public:

        using EventCallback = std::function<void(const X11Event&)>;

        bool init(RendererBackend backend, int x, int y, int width, int height, const std::string& title);

        void shutdown();

        void resize(int width, int height);

        //! Pump X11 events and forward them through the callback. Returns false when the window has been closed.
        bool pumpEvents();

        void beginFrame(float r, float g, float b, float a);

        //! Upload a tightly packed RGBA frame and present it fullscreen in the bgfx window.
        bool present(const uint8_t* pixels, int width, int height);

        void endFrame();

        void setEventCallback(EventCallback callback) { mEventCallback = std::move(callback); }

        bool isInitialized() const { return mInitialized; }

        void* display() const { return mDisplay; }

        void* window() const { return mWindow; }

        int width() const { return mWidth; }

        int height() const { return mHeight; }

    private:

        bool createPresentationResources();

        void destroyPresentationResources();

        void* mDisplay = nullptr;
        void* mWindow = nullptr;

        int mWidth = 0;
        int mHeight = 0;

        bool mQuit = false;
        bool mInitialized = false;

        EventCallback mEventCallback;

        //! fullscreen quad presentation resources
        bgfx::ProgramHandle mProgram = BGFX_INVALID_HANDLE;
        bgfx::VertexBufferHandle mVertexBuffer = BGFX_INVALID_HANDLE;
        bgfx::IndexBufferHandle mIndexBuffer = BGFX_INVALID_HANDLE;
        bgfx::UniformHandle mTextureUniform = BGFX_INVALID_HANDLE;
        bgfx::TextureHandle mFrameTexture = BGFX_INVALID_HANDLE;

        int mFrameTextureWidth = 0;
        int mFrameTextureHeight = 0;
    };
}