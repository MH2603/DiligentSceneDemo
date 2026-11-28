// Shared output encoding for custom scene shaders.
//
// Shaders compute linear color. With an sRGB back buffer the hardware encodes
// on write; with a non-sRGB one (WebGL, some GL contexts) the shader must, or
// colors differ between backends. Renderer::CreateShader() defines
// CONVERT_OUTPUT_TO_SRGB accordingly — always return through EncodeOutput().

#ifndef CONVERT_OUTPUT_TO_SRGB
#    define CONVERT_OUTPUT_TO_SRGB 0
#endif

float3 LinearToSRGBExact(float3 c)
{
    float3 lo = c * 12.92;
    float3 hi = 1.055 * pow(max(c, float3(0.0, 0.0, 0.0)), float3(1.0 / 2.4, 1.0 / 2.4, 1.0 / 2.4)) - 0.055;
    return float3(c.r <= 0.0031308 ? lo.r : hi.r,
                  c.g <= 0.0031308 ? lo.g : hi.g,
                  c.b <= 0.0031308 ? lo.b : hi.b);
}

float4 EncodeOutput(float4 linearColor)
{
#if CONVERT_OUTPUT_TO_SRGB
    return float4(LinearToSRGBExact(linearColor.rgb), linearColor.a);
#else
    return linearColor;
#endif
}
