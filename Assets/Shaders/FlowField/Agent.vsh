// Instanced GPU skinning: one draw call for all agents.
// Joint matrices for every baked frame live in g_JointTex: texel (joint*3 + k, frame)
// holds column k of the joint's final (skin * node * normalize) matrix.
#include "FlowField/Common.fxh"

#ifndef SKINNING
#    define SKINNING 1
#endif

Texture2D<float4> g_JointTex;
SamplerState g_JointTex_sampler; // unused (Load only); keeps combined-sampler naming happy on GL

struct VSInput
{
    float3 Pos     : ATTRIB0;
    float3 Normal  : ATTRIB1;
    float2 UV      : ATTRIB2;
    float4 Joints  : ATTRIB3;
    float4 Weights : ATTRIB4;
    float4 Inst0   : ATTRIB5; // world x, world z, yaw, animation time (s)
    float4 Inst1   : ATTRIB6; // scale multiplier, tint, -, -
};

struct PSInput
{
    float4 Pos    : SV_POSITION;
    float3 Normal : NORMAL;
    float2 UV     : TEX_COORD;
    float  Tint   : TINT;
};

void BlendColumns(float4 joints, float4 weights, int frame, out float4 c0, out float4 c1, out float4 c2)
{
    c0 = float4(0.0, 0.0, 0.0, 0.0);
    c1 = float4(0.0, 0.0, 0.0, 0.0);
    c2 = float4(0.0, 0.0, 0.0, 0.0);
    for (int i = 0; i < 4; ++i)
    {
        int   j = int(joints[i]);
        float w = weights[i];
        c0 += w * g_JointTex.Load(int3(j * 3 + 0, frame, 0));
        c1 += w * g_JointTex.Load(int3(j * 3 + 1, frame, 0));
        c2 += w * g_JointTex.Load(int3(j * 3 + 2, frame, 0));
    }
}

void main(in VSInput VSIn, out PSInput PSIn)
{
    float4 c0, c1, c2;
#if SKINNING
    float frameCount = g_Anim.y;
    float frameF     = fmod(max(VSIn.Inst0.w, 0.0) * g_Anim.x, frameCount);
    int   f0         = int(floor(frameF));
    int   f1         = f0 + 1 >= int(frameCount) ? 0 : f0 + 1;
    float a          = frameF - float(f0);

    // Animation LOD: near agents blend two baked frames; far ones take the nearest
    // frame only (half the texture fetches). The branch is per instance (coherent).
    float3 toCam = g_CameraPos.xyz - float3(VSIn.Inst0.x, 0.0, VSIn.Inst0.y);
    if (dot(toCam, toCam) < g_Agent.y * g_Agent.y)
    {
        float4 a0, a1, a2, b0, b1, b2;
        BlendColumns(VSIn.Joints, VSIn.Weights, f0, a0, a1, a2);
        BlendColumns(VSIn.Joints, VSIn.Weights, f1, b0, b1, b2);
        c0 = lerp(a0, b0, a);
        c1 = lerp(a1, b1, a);
        c2 = lerp(a2, b2, a);
    }
    else
    {
        BlendColumns(VSIn.Joints, VSIn.Weights, a < 0.5 ? f0 : f1, c0, c1, c2);
    }
#else
    c0 = g_Static0;
    c1 = g_Static1;
    c2 = g_Static2;
#endif

    float4 p      = float4(VSIn.Pos, 1.0);
    float3 local  = float3(dot(p, c0), dot(p, c1), dot(p, c2));
    float4 n4     = float4(VSIn.Normal, 0.0);
    float3 normal = float3(dot(n4, c0), dot(n4, c1), dot(n4, c2));

    float yaw   = VSIn.Inst0.z + g_Anim.w;
    float scale = g_Agent.x * VSIn.Inst1.x;
    float3 world = RotateY(local * scale, yaw) + float3(VSIn.Inst0.x, 0.0, VSIn.Inst0.y);

    PSIn.Pos    = mul(float4(world, 1.0), g_ViewProj);
    PSIn.Normal = RotateY(normal, yaw);
    PSIn.UV     = VSIn.UV;
    PSIn.Tint   = VSIn.Inst1.y;
}
