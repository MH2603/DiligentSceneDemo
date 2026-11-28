#include "App/AppArgs.h"

#include <cstdlib>
#include <sstream>

#include "Primitives/interface/Errors.hpp"

std::vector<std::string> ParseAppArgs(const std::vector<std::string>& args, AppConfig& config)
{
    std::vector<std::string> rest;
    for (size_t i = 0; i < args.size(); ++i)
    {
        const std::string& arg     = args[i];
        const bool         hasNext = i + 1 < args.size();
        if (arg == "--no-ui")
            config.ShowUI = false;
        else if (arg == "--scene" && hasNext)
            config.InitialScene = args[++i];
        else if (arg == "--set" && hasNext)
        {
            const std::string& kv = args[++i];
            const size_t       eq = kv.find('=');
            if (eq == std::string::npos || eq == 0)
                LOG_ERROR_MESSAGE("--set expects <id>=<value>, got '", kv, "'");
            else
                config.ParamOverrides.emplace_back(kv.substr(0, eq), kv.substr(eq + 1));
        }
        else if (arg == "--fixed-dt" && hasNext)
            config.FixedDt = std::strtof(args[++i].c_str(), nullptr);
        else if (arg == "--cycle-scenes" && hasNext)
            config.CycleScenes = std::atoi(args[++i].c_str());
        else
            rest.push_back(arg);
    }
    return rest;
}

std::vector<std::string> SplitArgs(const std::string& line)
{
    std::vector<std::string> out;
    std::istringstream       in{line};
    std::string              word;
    while (in >> word)
        out.push_back(word);
    return out;
}
