// Instanced camera-facing snowflake billboards (4-vertex strip per instance).
// Instance attribute: xyz = position, w = floor(alpha * 255) + size fraction (packed into 16 bytes).
#include "Snow/SnowCommon.fxh"

struct VSInput
{
    float4 PosPacked : ATTRIB0;
};

struct PSInput
{
    float4 Pos    : SV_POSITION;
    float2 Corner : TEX_COORD;
    float  Alpha  : ALPHA;
    float  Fog    : FOG;
};

void main(in uint VertId : SV_VertexID, in VSInput VSIn, out PSInput PSIn)
{
    float2 corner = float2((VertId & 1u) != 0u ? 1.0 : -1.0, (VertId & 2u) != 0u ? 1.0 : -1.0);
    float  aq     = floor(VSIn.PosPacked.w);
    float  sizeF  = VSIn.PosPacked.w - aq;
    float  size   = g_CameraRight.w * (0.6 + 0.8 * sizeF);
    float3 wp     = VSIn.PosPacked.xyz + (g_CameraRight.xyz * corner.x + g_CameraUp.xyz * corner.y) * size;

    PSIn.Pos    = mul(float4(wp, 1.0), g_ViewProj);
    PSIn.Corner = corner;
    float dist  = length(VSIn.PosPacked.xyz - g_CameraPos.xyz);
    // Fade flakes right in front of the camera (they would cover large blurry screen areas).
    PSIn.Alpha  = aq / 255.0 * g_CameraUp.w * saturate((dist - 0.5) / 2.5);
    PSIn.Fog    = 1.0 - exp(-dist * g_FogColor.w);
}
