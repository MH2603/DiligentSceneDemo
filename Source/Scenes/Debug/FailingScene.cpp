// Test scene whose Initialize() fails after creating a GPU resource, to verify
// the manager releases partial state and the app keeps running.

#include "Graphics/GraphicsEngine/interface/RenderDevice.h"
#include "Graphics/GraphicsTools/interface/GraphicsUtilities.h"
#include "Common/interface/RefCntAutoPtr.hpp"
#include "Primitives/interface/Errors.hpp"
#include "Scenes/Common/DemoSceneContext.h"
#include "Scenes/Common/IDemoScene.h"
#include "Scenes/SceneFactories.h"

using namespace Diligent;

namespace
{

class FailingScene final : public IDemoScene
{
public:
    bool Initialize(DemoSceneContext& ctx) override
    {
        CreateUniformBuffer(ctx.Device, 256, "FailingScene partial buffer", &m_pPartial);
        LOG_ERROR_MESSAGE("FailingScene: failing on purpose (test)");
        return false;
    }
    void           Update(const FrameTime&) override {}
    void           Render(FrameStats&) override {}
    ParameterList& Parameters() override { return m_Params; }

private:
    RefCntAutoPtr<IBuffer> m_pPartial; // released by the destructor
    ParameterList          m_Params;
};

} // namespace

std::unique_ptr<IDemoScene> CreateFailingScene()
{
    return std::make_unique<FailingScene>();
}
