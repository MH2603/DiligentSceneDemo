// Instanced boxes for debug geometry: obstacles, direction arrows, target, agent bounds.
#include "FlowField/Common.fxh"

struct VSInput
{
    float3 Pos    : ATTRIB0; // unit box: x,z in [-0.5, 0.5], y in [0, 1]
    float3 Normal : ATTRIB1;
    float4 Inst0  : ATTRIB2; // center x, base y, center z, yaw
    float4 Inst1  : ATTRIB3; // size x, size y, size z, -
    float4 Inst2  : ATTRIB4; // linear color
};

struct PSInput
{
    float4 Pos    : SV_POSITION;
    float3 Normal : NORMAL;
    float4 Color  : COLOR;
};

void main(in VSInput VSIn, out PSInput PSIn)
{
    float3 world = RotateY(VSIn.Pos * VSIn.Inst1.xyz, VSIn.Inst0.w) + VSIn.Inst0.xyz;
    PSIn.Pos     = mul(float4(world, 1.0), g_ViewProj);
    PSIn.Normal  = RotateY(VSIn.Normal, VSIn.Inst0.w);
    PSIn.Color   = VSIn.Inst2;
}
