#pragma once

#include <cstdint>
#include <vector>

#include "Scenes/FlowField/FlowFieldCommon.h"

struct DemoSceneContext;
struct FrameStats;

namespace Diligent
{
struct ITexture;
}

// Ground plane textured with one texel per navigation cell (base color,
// obstacles, optional integration-field heat map) and instanced boxes for
// obstacles, direction arrows, the target and agent bounds.
//
// Static boxes and the ground texture are uploaded only when the navigation
// data changes; dynamic boxes (agent bounds) are streamed per frame.
class DebugRenderer
{
public:
    bool Initialize(DemoSceneContext& ctx, Diligent::IBuffer* pConstants);

    // rgba: width*height packed RGBA8 (linear), row = cell z.
    void SetGroundTexture(int width, int height, const std::vector<uint32_t>& rgba);
    void SetStaticBoxes(const std::vector<FlowFieldDraw::BoxInstance>& boxes);

    void DrawGround(FrameStats& stats);
    void DrawStaticBoxes(FrameStats& stats);
    void DrawDynamicBoxes(const std::vector<FlowFieldDraw::BoxInstance>& boxes, FrameStats& stats);

private:
    void DrawBoxes(Diligent::IBuffer* pInstances, size_t count, FrameStats& stats);

    DemoSceneContext* m_Ctx = nullptr;

    Diligent::RefCntAutoPtr<Diligent::IPipelineState>         m_pGroundPSO;
    Diligent::RefCntAutoPtr<Diligent::IShaderResourceBinding> m_pGroundSRB;
    Diligent::RefCntAutoPtr<Diligent::ITexture>               m_pGroundTex;
    int                                                       m_TexW = 0, m_TexH = 0;

    Diligent::RefCntAutoPtr<Diligent::IPipelineState>         m_pBoxPSO;
    Diligent::RefCntAutoPtr<Diligent::IShaderResourceBinding> m_pBoxSRB;
    Diligent::RefCntAutoPtr<Diligent::IBuffer>                m_pBoxVB, m_pBoxIB;
    Diligent::RefCntAutoPtr<Diligent::IBuffer>                m_pStaticBoxes, m_pDynamicBoxes;
    size_t m_StaticCount = 0, m_StaticCapacity = 0, m_DynamicCapacity = 0;
};
