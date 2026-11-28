#include "Scenes/Common/Parameters.h"

#include <algorithm>
#include <charconv>
#include <cstdlib>

#include "Primitives/interface/Errors.hpp"

using namespace Diligent;

ParamDesc& ParameterList::Add(ParamDesc&& p)
{
    m_Params.push_back(std::move(p));
    return m_Params.back();
}

ParameterList& ParameterList::Float(std::string id, std::string label, float& v, float min, float max, Callback onChange)
{
    Add({std::move(id), std::move(label), ParamType::Float, &v, min, max, {}, std::move(onChange)});
    return *this;
}

ParameterList& ParameterList::Int(std::string id, std::string label, int& v, int min, int max, Callback onChange)
{
    Add({std::move(id), std::move(label), ParamType::Int, &v, static_cast<float>(min), static_cast<float>(max), {}, std::move(onChange)});
    return *this;
}

ParameterList& ParameterList::Bool(std::string id, std::string label, bool& v, Callback onChange)
{
    Add({std::move(id), std::move(label), ParamType::Bool, &v, 0, 1, {}, std::move(onChange)});
    return *this;
}

ParameterList& ParameterList::Vec2(std::string id, std::string label, float2& v, float min, float max, Callback onChange)
{
    Add({std::move(id), std::move(label), ParamType::Vec2, &v, min, max, {}, std::move(onChange)});
    return *this;
}

ParameterList& ParameterList::Vec3(std::string id, std::string label, float3& v, float min, float max, Callback onChange)
{
    Add({std::move(id), std::move(label), ParamType::Vec3, &v, min, max, {}, std::move(onChange)});
    return *this;
}

ParameterList& ParameterList::Color(std::string id, std::string label, float4& v, Callback onChange)
{
    Add({std::move(id), std::move(label), ParamType::Color, &v, 0, 1, {}, std::move(onChange)});
    return *this;
}

ParameterList& ParameterList::Enum(std::string id, std::string label, int& v, std::vector<std::string> names, Callback onChange)
{
    const float maxIndex = static_cast<float>(names.empty() ? 0 : names.size() - 1);
    Add({std::move(id), std::move(label), ParamType::Enum, &v, 0, maxIndex, std::move(names), std::move(onChange)});
    return *this;
}

ParameterList& ParameterList::Action(std::string id, std::string label, Callback action)
{
    Add({std::move(id), std::move(label), ParamType::Action, std::monostate{}, 0, 0, {}, std::move(action)});
    return *this;
}

ParamDesc* ParameterList::Find(std::string_view id)
{
    auto it = std::find_if(m_Params.begin(), m_Params.end(), [&](const ParamDesc& p) { return p.Id == id; });
    return it != m_Params.end() ? &*it : nullptr;
}

void ParameterList::Commit(ParamDesc& p)
{
    const float lo = p.Min, hi = p.Max;
    switch (p.Type)
    {
        case ParamType::Float: *std::get<float*>(p.Value) = std::clamp(*std::get<float*>(p.Value), lo, hi); break;
        case ParamType::Int:
        case ParamType::Enum:
            *std::get<int*>(p.Value) = std::clamp(*std::get<int*>(p.Value), static_cast<int>(lo), static_cast<int>(hi));
            break;
        case ParamType::Vec2:
        {
            float2& v = *std::get<float2*>(p.Value);
            v         = float2{std::clamp(v.x, lo, hi), std::clamp(v.y, lo, hi)};
            break;
        }
        case ParamType::Vec3:
        {
            float3& v = *std::get<float3*>(p.Value);
            v         = float3{std::clamp(v.x, lo, hi), std::clamp(v.y, lo, hi), std::clamp(v.z, lo, hi)};
            break;
        }
        case ParamType::Color:
        {
            float4& v = *std::get<float4*>(p.Value);
            for (int i = 0; i < 4; ++i)
                v[i] = std::clamp(v[i], 0.0f, 1.0f);
            break;
        }
        case ParamType::Bool:
        case ParamType::Action:
            break;
    }
    if (p.OnChange)
        p.OnChange();
}

namespace
{

bool ParseFloats(std::string_view s, float* out, int count)
{
    for (int i = 0; i < count; ++i)
    {
        const size_t comma = s.find(',');
        const std::string part{s.substr(0, comma)};
        char*             end = nullptr;
        out[i]                = std::strtof(part.c_str(), &end);
        if (part.empty() || end != part.c_str() + part.size())
            return false;
        if (i + 1 < count)
        {
            if (comma == std::string_view::npos)
                return false;
            s = s.substr(comma + 1);
        }
        else if (comma != std::string_view::npos)
            return false;
    }
    return true;
}

} // namespace

bool ParameterList::SetFromString(std::string_view id, std::string_view value)
{
    ParamDesc* p = Find(id);
    if (p == nullptr)
    {
        LOG_ERROR_MESSAGE("Unknown parameter '", std::string{id}, "'");
        return false;
    }

    bool ok = true;
    switch (p->Type)
    {
        case ParamType::Float: ok = ParseFloats(value, std::get<float*>(p->Value), 1); break;
        case ParamType::Vec2: ok = ParseFloats(value, &std::get<float2*>(p->Value)->x, 2); break;
        case ParamType::Vec3: ok = ParseFloats(value, &std::get<float3*>(p->Value)->x, 3); break;
        case ParamType::Color:
        {
            float4& c = *std::get<float4*>(p->Value);
            ok        = ParseFloats(value, &c.x, 4);
            if (!ok)
            {
                c.w = 1.0f;
                ok  = ParseFloats(value, &c.x, 3);
            }
            break;
        }
        case ParamType::Int:
        {
            int v = 0;
            auto [ptr, ec] = std::from_chars(value.data(), value.data() + value.size(), v);
            ok             = ec == std::errc{} && ptr == value.data() + value.size();
            if (ok)
                *std::get<int*>(p->Value) = v;
            break;
        }
        case ParamType::Bool:
            if (value == "1" || value == "true" || value == "on")
                *std::get<bool*>(p->Value) = true;
            else if (value == "0" || value == "false" || value == "off")
                *std::get<bool*>(p->Value) = false;
            else
                ok = false;
            break;
        case ParamType::Enum:
        {
            auto it = std::find(p->EnumNames.begin(), p->EnumNames.end(), value);
            if (it != p->EnumNames.end())
                *std::get<int*>(p->Value) = static_cast<int>(it - p->EnumNames.begin());
            else
            {
                int v = 0;
                auto [ptr, ec] = std::from_chars(value.data(), value.data() + value.size(), v);
                ok             = ec == std::errc{} && ptr == value.data() + value.size() && v >= 0 &&
                    v < static_cast<int>(p->EnumNames.size());
                if (ok)
                    *std::get<int*>(p->Value) = v;
            }
            break;
        }
        case ParamType::Action: break;
    }

    if (!ok)
    {
        LOG_ERROR_MESSAGE("Bad value '", std::string{value}, "' for parameter '", p->Id, "'");
        return false;
    }
    Commit(*p);
    return true;
}
