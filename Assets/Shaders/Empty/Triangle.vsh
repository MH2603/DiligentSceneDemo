// Test triangle: no vertex buffer, positions generated from the vertex id.

cbuffer Constants
{
    float4 g_Transform; // xy = rotation (cos, sin), z = scale, w = aspect ratio (width / height)
    float4 g_Color;     // linear RGBA
};

struct PSInput
{
    float4 Pos   : SV_POSITION;
    float4 Color : COLOR0;
};

void main(in uint VertId : SV_VertexID, out PSInput PSIn)
{
    float2 corners[3];
    corners[0] = float2( 0.0,  0.6);
    corners[1] = float2( 0.6, -0.4);
    corners[2] = float2(-0.6, -0.4);

    float2 p = corners[VertId] * g_Transform.z;
    p = float2(p.x * g_Transform.x - p.y * g_Transform.y, p.x * g_Transform.y + p.y * g_Transform.x);
    // Keep the triangle undistorted and inside the screen on any aspect ratio.
    if (g_Transform.w >= 1.0)
        p.x /= g_Transform.w;
    else
        p.y *= g_Transform.w;

    PSIn.Pos   = float4(p, 0.5, 1.0);
    // Per-vertex tint so rotation and winding are visible.
    float3 tint = VertId == 0u ? float3(1.0, 0.35, 0.35) : (VertId == 1u ? float3(0.35, 1.0, 0.35) : float3(0.35, 0.35, 1.0));
    PSIn.Color = float4(g_Color.rgb * tint, g_Color.a);
}
