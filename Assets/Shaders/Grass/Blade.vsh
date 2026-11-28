// Instanced grass blade: one mesh (3 segments, 7 vertices), per-instance attributes,
// bent in the vertex shader by static lean + wind + the interaction point.

#include "Grass/GrassCommon.fxh"

struct VSInput
{
    float2 Blade : ATTRIB0; // x = side (-1, 0 = tip, +1), y = height fraction v (0 root .. 1 tip)
    float4 Inst0 : ATTRIB1; // per instance: world x, world z, rotation (rad), height scale
    float4 Inst1 : ATTRIB2; // per instance: phase (rad), lean, color variation (0..1), width scale
};

struct PSInput
{
    float4 Pos      : SV_POSITION;
    float3 Normal   : NORMAL;
    float3 WorldPos : WORLD_POS;
    float2 BladeUV  : TEXCOORD0; // x = side, y = v
    float  ColorVar : TEXCOORD1;
};

void main(in VSInput VSIn, out PSInput PSIn)
{
    float2 root   = VSIn.Inst0.xy;
    float  height = g_Blade.x * VSIn.Inst0.w;
    float  side   = VSIn.Blade.x;
    float  v      = VSIn.Blade.y;
    float  phase  = VSIn.Inst1.x;

    float2 widthDir = float2(cos(VSIn.Inst0.z), sin(VSIn.Inst0.z));
    float2 faceDir  = float2(-widthDir.y, widthDir.x);

    // Tip displacement, in units of blade height.
    float2 bend = faceDir * VSIn.Inst1.y; // static lean

    // Wind: travelling waves along the wind direction (sum of sines over position + time),
    // a cross wave so the field doesn't move as one sheet, and per-blade flutter.
    float  t     = g_CameraPos.w;
    float2 wd    = g_Wind.xy;
    float2 wdx   = float2(-wd.y, wd.x);
    float  along = dot(root, wd);
    float  wave  = 0.60 * sin(along * 0.45 - t * 1.8 + phase * 0.3)
                 + 0.30 * sin(dot(root, wdx) * 0.80 + along * 0.9 - t * 2.9)
                 + 0.10 * sin(t * 6.1 + phase);
    bend += wd * (g_Wind.z * (0.45 + 0.55 * wave));
    bend += wdx * (g_Wind.z * 0.12 * sin(t * 3.7 + phase)); // small sideways sway

    // Interaction: push away from the point, smooth falloff to 0 at the radius.
    float2 away = root - g_Interact.xy;
    float  dist = length(away);
    float  push = g_Interact.z * (1.0 - smoothstep(0.0, g_Blade.z, dist));
    away = dist > 1e-4 ? away / dist : faceDir;
    bend += away * (1.6 * push);

    bend *= g_Blade.y;
    float bendLen = length(bend);
    if (bendLen > 1.6)
    {
        bend *= 1.6 / bendLen;
        bendLen = 1.6;
    }

    // Quadratic bend along the blade; the height shrinks as it bends (keeps the length plausible).
    float  bv       = bendLen * v;
    float  shrink   = rsqrt(1.0 + bv * bv);
    float2 offsetXZ = bend * (height * v * v);
    float  y        = v * height * shrink;

    float  halfWidth = 0.5 * g_Blade.w * VSIn.Inst1.w * (1.0 - 0.85 * v);
    float2 xz        = root + widthDir * (side * halfWidth) + offsetXZ;
    float3 worldPos  = float3(xz.x, y, xz.y);

    // Normal from the bent tangent (d/dv) and the width axis, slightly rounded across the blade.
    float3 tangent = float3(2.0 * bend.x * v, shrink, 2.0 * bend.y * v);
    float3 wAxis   = float3(widthDir.x, 0.0, widthDir.y);
    float3 n       = normalize(cross(wAxis, tangent));
    if (dot(n, g_CameraPos.xyz - worldPos) < 0.0)
        n = -n; // two-sided
    n = normalize(n + wAxis * (side * 0.35));

    PSIn.Pos      = mul(float4(worldPos, 1.0), g_ViewProj);
    PSIn.Normal   = n;
    PSIn.WorldPos = worldPos;
    PSIn.BladeUV  = float2(side, v);
    PSIn.ColorVar = VSIn.Inst1.z;
}
