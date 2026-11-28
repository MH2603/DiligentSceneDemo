#pragma once

#include "Common/interface/BasicMath.hpp"

// Orbit camera around a target point. Platform-independent: it is driven by
// abstract deltas (pixels / wheel steps) and knows nothing about input devices.
//
// Diligent conventions: row-vector matrices (v * M), left-handed view space
// with the camera looking down +Z.
class OrbitCamera
{
public:
    void Orbit(float dxPixels, float dyPixels);
    void Zoom(float wheelSteps);
    void Reset();

    void SetTarget(const Diligent::float3& target) { m_Target = target; }
    void SetDistance(float distance);
    void SetDefaultDistance(float distance); // also applies it; used by Reset()
    // Yaw/pitch that Reset() returns to (radians). SceneManager restores the
    // built-in defaults before each scene's OnEnter.
    void SetDefaultOrientation(float yaw, float pitch);
    void RestoreDefaultOrientation() { SetDefaultOrientation(kDefaultYaw, kDefaultPitch); }
    void SetDistanceRange(float minDist, float maxDist);

    // Valid after Update().
    void Update(float aspectRatio, bool negativeOneToOneZ);

    const Diligent::float4x4& View() const { return m_View; }
    const Diligent::float4x4& Proj() const { return m_Proj; }
    Diligent::float3          Position() const { return m_Position; }
    float                     NearZ() const { return m_NearZ; }
    float                     FarZ() const { return m_FarZ; }

private:
    Diligent::float3 m_Target{0, 0, 0};

    static constexpr float kDefaultYaw   = 0.6f; // radians, around world +Y
    static constexpr float kDefaultPitch = 0.3f; // radians, clamped to avoid flipping over the pole

    float m_ResetYaw        = kDefaultYaw;
    float m_ResetPitch      = kDefaultPitch;
    float m_Yaw             = kDefaultYaw;
    float m_Pitch           = kDefaultPitch;
    float m_Distance        = 2.0f;
    float m_DefaultDistance = 2.0f;
    float m_MinDist  = 0.1f;
    float m_MaxDist  = 100.0f;

    float m_FovY  = Diligent::PI_F / 4.0f;
    float m_NearZ = 0.01f;
    float m_FarZ  = 100.0f;

    float m_OrbitSpeed = 0.005f; // radians per pixel
    float m_ZoomSpeed  = 0.1f;   // fraction of distance per wheel step

    Diligent::float4x4 m_View = Diligent::float4x4::Identity();
    Diligent::float4x4 m_Proj = Diligent::float4x4::Identity();
    Diligent::float3   m_Position{0, 0, 0};
};
