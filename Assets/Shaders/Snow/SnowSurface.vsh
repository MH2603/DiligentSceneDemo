// Snow surface: a (N+1)^2 grid generated from the vertex id, displaced by the heightmap.
#include "Snow/SnowCommon.fxh"

Texture2D    g_Height;
SamplerState g_Height_sampler;

struct PSInput
{
    float4 Pos      : SV_POSITION;
    float3 WorldPos : WORLD_POS;
    float2 UV       : TEX_COORD;
};

void main(in uint VertId : SV_VertexID, out PSInput PSIn)
{
    uint   n1 = uint(g_Snow.w) + 1u;
    float2 g  = float2(float(VertId % n1), float(VertId / n1)) / g_Snow.w;

    float  c  = g_Height.SampleLevel(g_Height_sampler, g, 0.0).r;
    float3 wp = float3(g_Field.x + g.x * g_Field.z, g_Snow.x * (1.0 - c), g_Field.y + g.y * g_Field.z);

    PSIn.Pos      = mul(float4(wp, 1.0), g_ViewProj);
    PSIn.WorldPos = wp;
    PSIn.UV       = g;
}
