#pragma once

#include <memory>
#include <string>
#include <utility>
#include <vector>

#include "Scenes/Common/DemoSceneContext.h"
#include "Scenes/Common/IDemoScene.h"
#include "Scenes/Common/SceneRegistry.h"

// Owns the single active scene (spec §5.3, §6.4 "unload previous scene").
// Switching is deferred to the start of the next frame — the safe boundary
// where no commands for the old scene are being recorded.
class SceneManager
{
public:
    SceneManager(const SceneRegistry& registry, DemoSceneContext& context);
    ~SceneManager();
    SceneManager(const SceneManager&)            = delete;
    SceneManager& operator=(const SceneManager&) = delete;

    void RequestSwitch(std::string id);
    // Applies a pending switch. Call at the start of a frame. Returns true if a switch happened.
    bool ApplyPendingSwitch();

    // Parameter overrides ("id=value" or "scene.id=value") applied every time a
    // matching scene is initialized (--set).
    void SetParameterOverrides(std::vector<std::pair<std::string, std::string>> overrides) { m_Overrides = std::move(overrides); }

    void Update(float deltaSeconds);
    void Render(FrameStats& stats);
    void OnResize(uint32_t width, uint32_t height);
    bool OnPointer(const PointerEvent& e);

    void Shutdown(); // destroys the active scene (after waiting for the GPU)

    IDemoScene*        ActiveScene() const { return m_Active.get(); }
    const SceneInfo*   ActiveInfo() const { return m_ActiveInfo; }
    const std::string& ActiveId() const { return m_ActiveId; }
    const std::string& LastError() const { return m_LastError; }
    const FrameTime&   Time() const { return m_Time; }
    uint64_t           SwitchCount() const { return m_SwitchCount; }

private:
    void DestroyActive();
    void ApplyOverrides(const SceneInfo& info);

    const SceneRegistry&        m_Registry;
    DemoSceneContext&           m_Context;
    std::unique_ptr<IDemoScene> m_Active;
    const SceneInfo*            m_ActiveInfo = nullptr;
    std::string                 m_ActiveId;
    std::string                 m_PendingId;
    bool                        m_HasPending = false;
    std::string                 m_LastError;
    FrameTime                   m_Time;
    uint64_t                    m_SwitchCount = 0;

    std::vector<std::pair<std::string, std::string>> m_Overrides;
};
