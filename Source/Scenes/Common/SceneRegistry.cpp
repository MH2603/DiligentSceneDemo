#include "Scenes/Common/SceneRegistry.h"

#include <algorithm>

#include "Primitives/interface/Errors.hpp"

void SceneRegistry::Register(SceneInfo info)
{
    if (Find(info.Id) != nullptr)
    {
        LOG_ERROR_MESSAGE("Scene id '", info.Id, "' registered twice; ignoring the second one");
        return;
    }
    m_Scenes.push_back(std::move(info));
}

const SceneInfo* SceneRegistry::Find(std::string_view id) const
{
    auto it = std::find_if(m_Scenes.begin(), m_Scenes.end(), [&](const SceneInfo& s) { return s.Id == id; });
    return it != m_Scenes.end() ? &*it : nullptr;
}
