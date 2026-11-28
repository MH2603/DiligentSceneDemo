#pragma once

#include "Scenes/Common/IDemoScene.h"

// Stand-in for a scene that isn't implemented yet: draws nothing, so the
// selector already lists every planned scene. Replaced inside the scene's own
// directory when the scene lands.
class PlaceholderScene final : public IDemoScene
{
public:
    bool             Initialize(DemoSceneContext&) override { return true; }
    void             Update(const FrameTime&) override {}
    void             Render(FrameStats&) override {}
    ParameterList&   Parameters() override { return m_Params; }
    Diligent::float4 ClearColor() const override { return Diligent::float4{0.10f, 0.04f, 0.10f, 1.0f}; }

private:
    ParameterList m_Params;
};
