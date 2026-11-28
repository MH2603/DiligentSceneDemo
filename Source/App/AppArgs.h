#pragma once

#include <string>
#include <utility>
#include <vector>

// Application configuration shared by all platforms. The platform fills the
// platform-specific fields (AssetRoot, UIScale) and passes its command-line
// arguments (desktop argv, Web ?args=, Android intent extra "args") through
// ParseAppArgs for the shared flags.
struct AppConfig
{
    std::string AssetRoot;     // directory containing Models/, Textures/, Shaders/ (with trailing '/', or empty)
    std::string ModelOverride; // optional glTF for the helmet scene (desktop positional argument)
    float       UIScale = 1.0f; // physical pixels per UI unit (content scale / devicePixelRatio / density)

    // Shared flags
    bool                                             ShowUI       = true; // --no-ui
    std::string                                      InitialScene = "helmet"; // --scene <id>
    std::vector<std::pair<std::string, std::string>> ParamOverrides; // --set <id>=<value> (repeatable)
    float                                            FixedDt      = 0;  // --fixed-dt <seconds>; 0 = real time
    int                                              CycleScenes  = 0;  // --cycle-scenes <N>: switch through all scenes N times, then quit
};

// Consumes the shared flags (see AppConfig) and returns the remaining arguments
// for the platform (e.g. --mode, --frames, positional paths). Bad values are logged
// and ignored.
std::vector<std::string> ParseAppArgs(const std::vector<std::string>& args, AppConfig& config);

// Splits "a b  c" into {"a","b","c"} (Web query / Android intent extra).
std::vector<std::string> SplitArgs(const std::string& line);
