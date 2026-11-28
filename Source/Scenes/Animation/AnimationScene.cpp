// Placeholder until the Animation scene is implemented (see Docs/DEVELOPMENT_ROADMAP.md).
// Replace this file's contents; keep the factory signature from Scenes/SceneFactories.h.

#include "Scenes/Common/PlaceholderScene.h"
#include "Scenes/SceneFactories.h"

std::unique_ptr<IDemoScene> CreateAnimationScene()
{
    return std::make_unique<PlaceholderScene>();
}
