#pragma once

#include <functional>
#include <memory>
#include <span>
#include <string>
#include <string_view>
#include <vector>

class IDemoScene;

struct SceneInfo
{
    std::string Id;          // "grass" — used by --scene and the selector
    std::string DisplayName; // "Interactive Grass"
    std::string Description;
    std::string Category;
    bool        Interactive = false; // has Interact pointer mode (IDemoScene::OnPointer)
    bool        DebugOnly   = false; // hidden from the selector and from --cycle-scenes
    std::function<std::unique_ptr<IDemoScene>()> Factory;
};

class SceneRegistry
{
public:
    void Register(SceneInfo info);

    std::span<const SceneInfo> All() const { return m_Scenes; }
    const SceneInfo*           Find(std::string_view id) const;

private:
    std::vector<SceneInfo> m_Scenes;
};

// Defined in Source/Scenes/RegisterScenes.cpp: one Register call per scene.
// modelOverride: optional glTF path for the helmet scene (desktop positional argument).
void RegisterAllScenes(SceneRegistry& registry, const std::string& modelOverride);
