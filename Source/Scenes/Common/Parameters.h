#pragma once

#include <functional>
#include <span>
#include <string>
#include <string_view>
#include <variant>
#include <vector>

#include "Common/interface/BasicMath.hpp"

// Scene parameters (spec §8.4). The scene owns the values; the list holds typed
// pointers to them plus metadata. The UI and --set write through the list, which
// validates (clamps / checks enum range) and then calls OnChange.
//
// Rule for scenes: OnChange only records intent (e.g. m_CountDirty = true).
// Buffers are recreated in the next Update(), never inside UI code, and plain
// uniform values never cause PSO or buffer recreation.

enum class ParamType
{
    Float,
    Int,
    Bool,
    Vec2,
    Vec3,
    Color, // float4, linear RGBA
    Enum,  // int index into EnumNames
    Action // button; OnChange is the action
};

struct ParamDesc
{
    using ValuePtr = std::variant<std::monostate, float*, int*, bool*, Diligent::float2*, Diligent::float3*, Diligent::float4*>;

    std::string              Id;    // "count" — --set accepts "count=…" or "<scene>.count=…"
    std::string              Label; // shown in the UI
    ParamType                Type = ParamType::Float;
    ValuePtr                 Value;
    float                    Min = 0, Max = 1; // Float/Int/Vec2/Vec3 component range
    std::vector<std::string> EnumNames;
    std::function<void()>    OnChange;
};

class ParameterList
{
public:
    using Callback = std::function<void()>;

    ParameterList& Float(std::string id, std::string label, float& v, float min, float max, Callback onChange = {});
    ParameterList& Int(std::string id, std::string label, int& v, int min, int max, Callback onChange = {});
    ParameterList& Bool(std::string id, std::string label, bool& v, Callback onChange = {});
    ParameterList& Vec2(std::string id, std::string label, Diligent::float2& v, float min, float max, Callback onChange = {});
    ParameterList& Vec3(std::string id, std::string label, Diligent::float3& v, float min, float max, Callback onChange = {});
    ParameterList& Color(std::string id, std::string label, Diligent::float4& v, Callback onChange = {});
    ParameterList& Enum(std::string id, std::string label, int& v, std::vector<std::string> names, Callback onChange = {});
    ParameterList& Action(std::string id, std::string label, Callback action);

    std::span<ParamDesc>       All() { return m_Params; }
    std::span<const ParamDesc> All() const { return m_Params; }
    ParamDesc*                 Find(std::string_view id);

    // Clamps the current value into range and fires OnChange (used by the UI after editing).
    void Commit(ParamDesc& p);

    // Parses and applies a value: "0.5", "12", "true|false|1|0", "x,y[,z[,w]]", enum name or index,
    // anything for an action. Returns false (and logs) on unknown id / bad value.
    bool SetFromString(std::string_view id, std::string_view value);

private:
    ParamDesc& Add(ParamDesc&& p);

    std::vector<ParamDesc> m_Params;
};
