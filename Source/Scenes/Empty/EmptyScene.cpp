// Reference scene: the minimum a scene with its own pipeline needs.
// Copy this when starting a new scene. It shows:
//   - shaders loaded from Assets/Shaders through Renderer::CreateShader()
//   - a PSO matching the swap chain formats
//   - a dynamic constant buffer updated every frame (no PSO/buffer recreation
//     when parameters change)
//   - parameters of several types, and explicit FrameStats counting

#include <cmath>

#include "Common/interface/RefCntAutoPtr.hpp"
#include "Graphics/GraphicsEngine/interface/DeviceContext.h"
#include "Graphics/GraphicsEngine/interface/RenderDevice.h"
#include "Graphics/GraphicsTools/interface/GraphicsUtilities.h"
#include "Graphics/GraphicsTools/interface/MapHelper.hpp"
#include "Render/Renderer.h"
#include "Scenes/Common/DemoSceneContext.h"
#include "Scenes/Common/IDemoScene.h"
#include "Scenes/SceneFactories.h"

using namespace Diligent;

namespace
{

struct Constants
{
    float4 Transform; // cos, sin, scale, aspect
    float4 Color;
};

class EmptyScene final : public IDemoScene
{
public:
    EmptyScene()
    {
        m_Params.Color("color", "Color", m_Color)
            .Float("speed", "Rotation speed (rad/s)", m_Speed, -3.0f, 3.0f)
            .Float("scale", "Scale", m_Scale, 0.1f, 1.5f)
            .Bool("visible", "Visible", m_Visible)
            .Action("reset", "Reset rotation", [this] { m_Angle = 0; });
    }

    bool Initialize(DemoSceneContext& ctx) override
    {
        m_Ctx = &ctx;
        Renderer& r = *ctx.Renderer;

        RefCntAutoPtr<IShader> pVS = r.CreateShader("Triangle VS", "Empty/Triangle.vsh", SHADER_TYPE_VERTEX);
        RefCntAutoPtr<IShader> pPS = r.CreateShader("Triangle PS", "Empty/Triangle.psh", SHADER_TYPE_PIXEL);
        if (!pVS || !pPS)
            return false;

        GraphicsPipelineStateCreateInfo psoCI;
        psoCI.PSODesc.Name         = "Test triangle PSO";
        psoCI.PSODesc.PipelineType = PIPELINE_TYPE_GRAPHICS;

        const SwapChainDesc& sc                          = r.SwapChainDescription();
        psoCI.GraphicsPipeline.NumRenderTargets          = 1;
        psoCI.GraphicsPipeline.RTVFormats[0]             = sc.ColorBufferFormat;
        psoCI.GraphicsPipeline.DSVFormat                 = sc.DepthBufferFormat;
        psoCI.GraphicsPipeline.PrimitiveTopology         = PRIMITIVE_TOPOLOGY_TRIANGLE_LIST;
        psoCI.GraphicsPipeline.RasterizerDesc.CullMode   = CULL_MODE_NONE;
        psoCI.GraphicsPipeline.DepthStencilDesc.DepthEnable = False;
        psoCI.pVS = pVS;
        psoCI.pPS = pPS;
        // Constants change every frame but the binding never does: STATIC variable.
        psoCI.PSODesc.ResourceLayout.DefaultVariableType = SHADER_RESOURCE_VARIABLE_TYPE_STATIC;

        ctx.Device->CreateGraphicsPipelineState(psoCI, &m_pPSO);
        if (!m_pPSO)
            return false;

        CreateUniformBuffer(ctx.Device, sizeof(Constants), "Triangle constants", &m_pConstants);
        if (!m_pConstants)
            return false;
        m_pPSO->GetStaticVariableByName(SHADER_TYPE_VERTEX, "Constants")->Set(m_pConstants);
        m_pPSO->CreateShaderResourceBinding(&m_pSRB, true);
        return m_pSRB != nullptr;
    }

    void Update(const FrameTime& t) override
    {
        m_Angle += m_Speed * t.Delta;
    }

    void Render(FrameStats& stats) override
    {
        if (!m_Visible)
            return;

        IDeviceContext*      ctx = m_Ctx->Context;
        const SwapChainDesc& sc  = m_Ctx->Renderer->SwapChainDescription();
        {
            MapHelper<Constants> c{ctx, m_pConstants, MAP_WRITE, MAP_FLAG_DISCARD};
            c->Transform = float4{std::cos(m_Angle), std::sin(m_Angle), m_Scale,
                                  sc.Height > 0 ? static_cast<float>(sc.Width) / sc.Height : 1.0f};
            c->Color     = m_Color;
        }
        ctx->SetPipelineState(m_pPSO);
        ctx->CommitShaderResources(m_pSRB, RESOURCE_STATE_TRANSITION_MODE_TRANSITION);
        ctx->Draw(DrawAttribs{3, DRAW_FLAG_VERIFY_ALL});

        stats.DrawCalls += 1;
        stats.Triangles += 1;
        stats.Instances += 1;
    }

    ParameterList&   Parameters() override { return m_Params; }
    Diligent::float4 ClearColor() const override { return float4{0.02f, 0.03f, 0.05f, 1.0f}; }

private:
    DemoSceneContext* m_Ctx = nullptr;
    ParameterList     m_Params;

    RefCntAutoPtr<IPipelineState>         m_pPSO;
    RefCntAutoPtr<IShaderResourceBinding> m_pSRB;
    RefCntAutoPtr<IBuffer>                m_pConstants;

    float4 m_Color   = float4{1.0f, 0.8f, 0.3f, 1.0f};
    float  m_Speed   = 0.5f;
    float  m_Scale   = 1.0f;
    bool   m_Visible = true;
    float  m_Angle   = 0.0f;
};

} // namespace

std::unique_ptr<IDemoScene> CreateEmptyScene()
{
    return std::make_unique<EmptyScene>();
}
