// Full-screen triangle for the heightmap update pass (no vertex buffer).
struct VSOutput
{
    float4 Pos : SV_POSITION;
};

void main(in uint VertId : SV_VertexID, out VSOutput VSOut)
{
    float2 p = float2(VertId == 1u ? 3.0 : -1.0, VertId == 2u ? 3.0 : -1.0);
    VSOut.Pos = float4(p, 0.0, 1.0);
}
