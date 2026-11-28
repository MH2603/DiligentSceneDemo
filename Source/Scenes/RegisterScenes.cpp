#include "Scenes/Common/IDemoScene.h"
#include "Scenes/Common/SceneRegistry.h"
#include "Scenes/SceneFactories.h"

// The only list of scenes. Order = order in the selector and in --cycle-scenes.
void RegisterAllScenes(SceneRegistry& r, const std::string& modelOverride)
{
    r.Register({"helmet", "Helmet (PBR)",
                "glTF DamagedHelmet: metallic/roughness PBR, image-based + directional lighting.",
                "Materials", false, false, [modelOverride] { return CreateHelmetScene(modelOverride); }});
    r.Register({"animation", "Animated Character",
                "Khronos CesiumMan: skeletal animation with the shared PBR renderer.",
                "Animation", false, false, CreateAnimationScene});
    r.Register({"grass", "Interactive Grass",
                "GPU-instanced grass blades with wind and pointer-driven bending.",
                "Instancing", true, false, CreateGrassScene});
    r.Register({"water", "Flowing Water",
                "Flow-map water: two-phase normal animation, Fresnel, transparency.",
                "Shading", false, false, CreateWaterScene});
    r.Register({"snow", "Interactive Snow",
                "Heightmap snow deformation with recovery, instanced snow particles.",
                "Simulation", true, false, CreateSnowScene});
    r.Register({"flow_field", "Flow Field Crowd",
                "Grid flow-field navigation driving thousands of instanced, skinned agents.",
                "Simulation", true, false, CreateFlowFieldScene});
    r.Register({"empty", "Test Triangle",
                "Minimal scene: one custom PSO and shader from Assets/Shaders. Reference for new scenes.",
                "Debug", false, false, CreateEmptyScene});
    r.Register({"failing", "Failing Scene (test)",
                "Initialize() returns false: verifies the app survives a broken scene.",
                "Debug", false, true, CreateFailingScene});
}
