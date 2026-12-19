
#include "WritableConfig.hpp"

#include <osgDB/FileNameUtils>
#include <osgDB/FileUtils>
#include <cassert>

#ifdef WIN32
    #include <windows.h>
    #include <shlobj.h>
#elif defined(OPENSIEGE_USE_XDG_ENV_FALLBACK)
    #include <stdlib.h>
#else
    #include <basedir.h>
#endif

namespace ehb
{
    // TODO: make an IConfigSrc class
    // TODO: convert this into an implementation of the IConfigSrc class
    void userConfig(WritableConfig & config)
    {
#ifdef WIN32
        { // grab the win32 specific folders to use for cache, config, and user data
            CHAR path[MAX_PATH];

            if (SHGetFolderPath(NULL, CSIDL_APPDATA, NULL, SHGFP_TYPE_CURRENT, path) == S_OK)
            {
                const std::string value = osgDB::concatPaths(path, "OpenSiege");

                if (osgDB::makeDirectory(value)) config.setString("cache-dir", value);
            }

            if (SHGetFolderPath(NULL, CSIDL_PERSONAL, NULL, SHGFP_TYPE_CURRENT, path) == S_OK)
            {
                const std::string value = osgDB::concatPaths(path, "OpenSiege");

                if (osgDB::makeDirectory(value)) config.setString("config-dir", value);
                if (osgDB::makeDirectory(value)) config.setString("data-dir", value);
            }
        }
#else
        { // grab the freedesktop.org specific folders to use for cache, config, and user data
            #ifdef OPENSIEGE_USE_XDG_ENV_FALLBACK
                // libxdg-basedir is not available, resolve the xdg base directories from the
                // environment variables directly following the freedesktop.org spec
                const char * home = getenv("HOME");

                auto resolveXdgPath = [](const char * envVar, const char * defaultSuffix) -> std::string
                {
                    if (const char * path = getenv(envVar))
                    {
                        if (path[0] != '\0')
                        {
                            return path;
                        }
                    }

                    if (home != nullptr && home[0] != '\0')
                    {
                        return osgDB::concatPaths(home, defaultSuffix);
                    }

                    return std::string();
                };

                const std::string cachePath = resolveXdgPath("XDG_CACHE_HOME", ".cache");
                const std::string configPath = resolveXdgPath("XDG_CONFIG_HOME", ".config");
                const std::string dataPath = resolveXdgPath("XDG_DATA_HOME", ".local/share");

                if (!cachePath.empty())
                {
                    const std::string value = osgDB::concatPaths(cachePath, "OpenSiege");

                    if (osgDB::makeDirectory(value)) config.setString("cache-dir", value);
                }

                if (!configPath.empty())
                {
                    const std::string value = osgDB::concatPaths(configPath, "OpenSiege");

                    if (osgDB::makeDirectory(value)) config.setString("config-dir", value);
                }

                if (!dataPath.empty())
                {
                    const std::string value = osgDB::concatPaths(dataPath, "OpenSiege");

                    if (osgDB::makeDirectory(value)) config.setString("data-dir", value);
                }
            #else
                xdgHandle xdg;

                xdgInitHandle(&xdg);

                if (const char * path = xdgCacheHome(&xdg))
                {
                    const std::string value = osgDB::concatPaths(path, "OpenSiege");

                    if (osgDB::makeDirectory(value)) config.setString("cache-dir", value);
                }

                if (const char * path = xdgConfigHome(&xdg))
                {
                    const std::string value = osgDB::concatPaths(path, "OpenSiege");

                    if (osgDB::makeDirectory(value)) config.setString("config-dir", value);
                }

                if (const char * path = xdgDataHome(&xdg))
                {
                    const std::string value = osgDB::concatPaths(path, "OpenSiege");

                    if (osgDB::makeDirectory(value)) config.setString("data-dir", value);
                }

                xdgWipeHandle(&xdg);
            #endif
        }
#endif

        // platform independent folders and setup

        assert(!config.getString("data-dir", "").empty());
        assert(!config.getString("config-dir", "").empty());
        assert(!config.getString("cache-dir", "").empty());

        auto data = config.getString("data-dir", "");

        auto logs = osgDB::concatPaths(data, "Logs");
        auto shots = osgDB::concatPaths(data, "Screen Shots");
        auto mods = osgDB::concatPaths(data, "Mods");

        if (osgDB::makeDirectory(logs)) config.setString("logs_path", logs);
        if (osgDB::makeDirectory(shots)) config.setString("shots_path", shots);
        if (osgDB::makeDirectory(mods)) config.setString("mods_path", mods);
    }
}
