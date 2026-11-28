#include "Scenes/Common/SceneManager.h"

#include "Camera/OrbitCamera.h"
#include "Graphics/GraphicsEngine/interface/DeviceContext.h"
#include "Primitives/interface/Errors.hpp"

SceneManager::SceneManager(const SceneRegistry& registry, DemoSceneContext& context) :
    m_Registry{registry},
    m_Context{context}
{
}

SceneManager::~SceneManager()
{
    Shutdown();
}

void SceneManager::RequestSwitch(std::string id)
{
    m_PendingId  = std::move(id);
    m_HasPending = true;
}

void SceneManager::DestroyActive()
{
    if (!m_Active)
        return;
    m_Active->OnExit();
    m_Active->Shutdown();
    // The GPU may still reference the scene's buffers/textures from frames in
    // flight. Switching is rare, so a full stall is the simple, safe choice.
    m_Context.Context->Flush();
    m_Context.Context->WaitForIdle();
    m_Active.reset();
    m_ActiveInfo = nullptr;
    m_ActiveId.clear();
}

bool SceneManager::ApplyPendingSwitch()
{
    if (!m_HasPending)
        return false;
    m_HasPending = false;

    const SceneInfo* info = m_Registry.Find(m_PendingId);
    if (info == nullptr)
    {
        m_LastError = "Unknown scene '" + m_PendingId + "'";
        LOG_ERROR_MESSAGE(m_LastError);
        return false; // keep the current scene
    }

    DestroyActive();
    ++m_SwitchCount;
    m_LastError.clear();

    std::unique_ptr<IDemoScene> scene = info->Factory();
    if (!scene || !scene->Initialize(m_Context))
    {
        m_LastError = "Scene '" + info->DisplayName + "' failed to initialize (see log)";
        LOG_ERROR_MESSAGE(m_LastError);
        if (scene)
        {
            scene->Shutdown();
            m_Context.Context->Flush();
            m_Context.Context->WaitForIdle();
        }
        return true; // no active scene; the app keeps running and shows the error
    }

    m_Active     = std::move(scene);
    m_ActiveInfo = info;
    m_ActiveId   = info->Id;
    m_Time       = FrameTime{};
    ApplyOverrides(*info);
    if (m_Context.Camera != nullptr)
        m_Context.Camera->RestoreDefaultOrientation(); // a scene may set its own in OnEnter
    m_Active->OnEnter();
    LOG_INFO_MESSAGE("Scene '", info->Id, "' active (switch #", m_SwitchCount, ", device ", static_cast<const void*>(m_Context.Device), ")");
    return true;
}

void SceneManager::ApplyOverrides(const SceneInfo& info)
{
    ParameterList& params = m_Active->Parameters();
    for (const auto& [key, value] : m_Overrides)
    {
        std::string_view id{key};
        const size_t     dot = id.find('.');
        if (dot != std::string_view::npos)
        {
            if (id.substr(0, dot) != info.Id)
                continue; // meant for another scene
            id = id.substr(dot + 1);
        }
        else if (params.Find(id) == nullptr)
            continue; // unprefixed and not ours: silently skip
        params.SetFromString(id, value);
    }
}

void SceneManager::Update(float deltaSeconds)
{
    if (!m_Active)
        return;
    m_Time.Delta = deltaSeconds;
    m_Time.Total += deltaSeconds;
    m_Active->Update(m_Time);
    ++m_Time.Index;
}

void SceneManager::Render(FrameStats& stats)
{
    if (m_Active)
        m_Active->Render(stats);
}

void SceneManager::OnResize(uint32_t width, uint32_t height)
{
    if (m_Active)
        m_Active->OnResize(width, height);
}

bool SceneManager::OnPointer(const PointerEvent& e)
{
    return m_Active && m_ActiveInfo && m_ActiveInfo->Interactive && m_Active->OnPointer(e);
}

void SceneManager::Shutdown()
{
    if (m_Context.Context != nullptr)
        DestroyActive();
}
