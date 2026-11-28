#pragma once

#include <cstdint>
#include <functional>
#include <string>
#include <utility>
#include <vector>

#include "Scenes/Common/SceneTypes.h"

// One scripted pointer event (--pointer), for automated interaction tests.
struct ScriptedPointer
{
    enum class Kind
    {
        Down,
        Move,
        Up
    };
    Kind  Action = Kind::Move;
    int   Button = 0;  // 0 primary, 1 right
    float X = 0, Y = 0; // normalized [0,1] surface coordinates, origin top-left
    int   Frame = 0;   // applied at the start of this frame (0 = first frame)
};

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
    QualityPreset                                    Quality      = QualityPreset::Medium; // --quality low|medium|high
    bool                                             StartInteract = false; // --interact: pointer starts in Interact mode
    std::vector<ScriptedPointer>                     PointerScript; // --pointer down|move|up|rdown|rup:x,y@frame (repeatable)
    std::string                                      MetricsPath;   // --metrics <out.json>: benchmark summary written at exit
    int                                              MetricsWarmup = 60; // --metrics-warmup <frames>

    // Platform hook for the overlay's memory line (optional).
    std::function<uint64_t()> QueryMemoryBytes;
    std::string               MemoryLabel = "Memory";
};

// Consumes the shared flags (see AppConfig) and returns the remaining arguments
// for the platform (e.g. --mode, --frames, positional paths). Bad values are logged
// and ignored.
std::vector<std::string> ParseAppArgs(const std::vector<std::string>& args, AppConfig& config);

// Splits "a b  c" into {"a","b","c"} (Web query / Android intent extra).
std::vector<std::string> SplitArgs(const std::string& line);
