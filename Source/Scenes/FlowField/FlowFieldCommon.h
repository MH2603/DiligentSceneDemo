#pragma once

#include "Common/interface/BasicMath.hpp"
#include "Common/interface/RefCntAutoPtr.hpp"
#include "Graphics/GraphicsEngine/interface/Buffer.h"
#include "Graphics/GraphicsEngine/interface/PipelineState.h"

class OrbitCamera;

namespace FlowFieldDraw
{

// Mirrors the FFConstants cbuffer in Assets/Shaders/FlowField/Common.fxh.
struct Constants
{
    Diligent::float4x4 ViewProj; // transposed
    Diligent::float4   LightDir;
    Diligent::float4   LightColor;
    Diligent::float4   Ambient;
    Diligent::float4   Anim;  // bake fps, frame count, joint count, yaw offset
    Diligent::float4   Agent; // scale, animation LOD distance
    Diligent::float4   CameraPos;
    Diligent::float4   Grid;  // minX, minZ, maxX, maxZ
    Diligent::float4   Static0, Static1, Static2;
};
static_assert(sizeof(Constants) % 16 == 0, "cbuffer layout");

// Per-instance data of a debug box (Box.vsh).
struct BoxInstance
{
    Diligent::float4 PosYaw;  // center x, base y, center z, yaw
    Diligent::float4 Size;    // x, y, z, -
    Diligent::float4 Color;   // linear RGBA
};

// Per-instance data of an agent (Agent.vsh).
struct AgentInstance
{
    Diligent::float4 Inst0; // world x, world z, yaw, animation time
    Diligent::float4 Inst1; // scale multiplier, tint, -, -
};

} // namespace FlowFieldDraw
