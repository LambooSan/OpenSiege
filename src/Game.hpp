
#pragma once

#include "state/IGameStateProvider.hpp"
#include "state/GameStateMgr.hpp"
#include "filesystem/LocalFileSys.hpp"
#include "filesystem/TankFileSys.hpp"
#include "ContentDb.hpp"
#include "ui/Shell.hpp"

// temp
#include "GodDI.hpp"

#include "console/Console.hpp"
#include "render/BgfxBackend.hpp"

#include <osgGA/GUIActionAdapter>
#include <osgGA/GUIEventHandler>
#include <osgViewer/Viewer>

#include <vector>

namespace osgGA
{
    class GUIEventAdapter;
}

namespace ehb
{
    //! Adapts a manually pumped osg event to the GUIActionAdapter the osg viewer would normally pass.
    class BgfxEventAdapter final : public osg::Referenced, public osgGA::GUIActionAdapter
    {
    public:

        BgfxEventAdapter(osgViewer::Viewer& viewer) : mViewer(viewer) { }

        virtual ~BgfxEventAdapter() = default;

        virtual osg::View* asView() override { return mViewer.asView(); }

        virtual void requestRedraw() override { }

        virtual void requestContinuousUpdate(bool /*needed*/ = true) override { }

        virtual void requestWarpPointer(float /*x*/, float /*y*/) override { }

    private:

        osgViewer::Viewer& mViewer;
    };

    // TODO: do not inherit from osgGA::GUIEventHandler but instead create a separate class just for this
    class IConfig;
    class Game final : public IGameStateProvider, public osgGA::GUIEventHandler
    {
    public:

        Game(IConfig & config);

        int exec();

    private:

        virtual ~Game() = default;

        virtual IGameState* createGameState(const std::string& gameStateType, IGameStateMgr& gameStateMgr) override;

        virtual bool handle(const osgGA::GUIEventAdapter& event, osgGA::GUIActionAdapter& action, osg::Object*, osg::NodeVisitor*) override;

    private:

        void setupScene();

        /* could some of the below could better be served as pointers?
         * we have to call init on a lot the below subsystem but that also gets a bit finer control
         * for intialization
         * */

        IConfig& config;
        GameStateMgr gameStateMgr;
        // LocalFileSys fileSys; // TODO: remove local file system in favor of tank file system
        TankFileSys fileSys;
        ContentDb contentDb;
        Shell shell;

        osgViewer::Viewer viewer;

        BgfxBackend bgfxBackend;

        bool mBgfxEnabled = false;
        bool mBgfxQuit = false;

        //! pbuffer graphics context osg renders into while bgfx owns the window
        osg::ref_ptr<osg::GraphicsContext> mBgfxGraphicsContext;

        std::vector<uint8_t> mFrameBuffer;
        int mOffscreenWidth = 0;
        int mOffscreenHeight = 0;

        osg::ref_ptr<osgGA::GUIEventAdapter> mEventAdapter;

        osg::ref_ptr<BgfxEventAdapter> mEventAdapterProxy;

        osg::ref_ptr<osg::Group> scene3d;
        osg::ref_ptr<osg::Group> scene2d;

        // console needs to be last to ensure all systems are booted
        osg::ref_ptr<Console> console;

        GodDI godDI;
    };
}
