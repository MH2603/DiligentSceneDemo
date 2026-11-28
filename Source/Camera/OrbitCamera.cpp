#include "Camera/OrbitCamera.h"

#include <algorithm>
#include <cmath>

using namespace Diligent;

void OrbitCamera::Orbit(float dxPixels, float dyPixels)
{
    m_Yaw += dxPixels * m_OrbitSpeed;
    m_Pitch += dyPixels * m_OrbitSpeed;

    const float maxPitch = PI_F * 0.5f - 0.01f;
    m_Pitch              = std::clamp(m_Pitch, -maxPitch, maxPitch);
}

void OrbitCamera::Zoom(float wheelSteps)
{
    SetDistance(m_Distance * std::pow(1.0f - m_ZoomSpeed, wheelSteps));
}

void OrbitCamera::Reset()
{
    m_Yaw   = m_ResetYaw;
    m_Pitch = m_ResetPitch;
    SetDistance(m_DefaultDistance);
}

void OrbitCamera::SetDefaultOrientation(float yaw, float pitch)
{
    const float maxPitch = PI_F * 0.5f - 0.01f;
    m_ResetYaw           = yaw;
    m_ResetPitch         = std::clamp(pitch, -maxPitch, maxPitch);
}

void OrbitCamera::SetDefaultDistance(float distance)
{
    m_DefaultDistance = distance;
    SetDistance(distance);
}

void OrbitCamera::SetDistance(float distance)
{
    m_Distance = std::clamp(distance, m_MinDist, m_MaxDist);
}

void OrbitCamera::SetDistanceRange(float minDist, float maxDist)
{
    m_MinDist = minDist;
    m_MaxDist = maxDist;
    SetDistance(m_Distance);
}

void OrbitCamera::Update(float aspectRatio, bool negativeOneToOneZ)
{
    // Camera position on a sphere around the target.
    const float cp = std::cos(m_Pitch);
    const float3 offset{
        cp * std::sin(m_Yaw),
        std::sin(m_Pitch),
        -cp * std::cos(m_Yaw),
    };
    m_Position = m_Target + offset * m_Distance;

    // Left-handed look-at: rows of the rotation are the camera basis vectors.
    const float3 forward = normalize(m_Target - m_Position);
    const float3 right   = normalize(cross(float3{0, 1, 0}, forward));
    const float3 up      = cross(forward, right);

    // clang-format off
    m_View = float4x4{
        right.x, up.x, forward.x, 0,
        right.y, up.y, forward.y, 0,
        right.z, up.z, forward.z, 0,
        -dot(right, m_Position), -dot(up, m_Position), -dot(forward, m_Position), 1,
    };
    // clang-format on

    // Keep near/far proportional to distance for good depth precision.
    m_NearZ = std::max(m_Distance * 0.01f, 0.001f);
    m_FarZ  = m_Distance * 100.0f;
    // Portrait screens (phones): keep the *horizontal* FOV at least m_FovY,
    // otherwise the framed model gets cropped at the sides.
    float fovY = m_FovY;
    if (aspectRatio > 0 && aspectRatio < 1)
        fovY = 2.0f * std::atan(std::tan(m_FovY * 0.5f) / aspectRatio);
    m_Proj = float4x4::Projection(fovY, aspectRatio, m_NearZ, m_FarZ, negativeOneToOneZ);
}
