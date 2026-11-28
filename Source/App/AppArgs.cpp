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
        else if (arg == "--quality" && hasNext)
        {
            const std::string& q = args[++i];
            if (q == "low")
                config.Quality = QualityPreset::Low;
            else if (q == "medium")
                config.Quality = QualityPreset::Medium;
            else if (q == "high")
                config.Quality = QualityPreset::High;
            else
                LOG_ERROR_MESSAGE("--quality expects low|medium|high, got '", q, "'");
        }
        else if (arg == "--interact")
            config.StartInteract = true;
        else if (arg == "--metrics" && hasNext)
            config.MetricsPath = args[++i];
        else if (arg == "--metrics-warmup" && hasNext)
            config.MetricsWarmup = std::atoi(args[++i].c_str());
        else if (arg == "--pointer" && hasNext)
        {
            // kind:x,y@frame   e.g. down:0.5,0.5@10
            const std::string& spec  = args[++i];
            const size_t       colon = spec.find(':');
            const size_t       comma = spec.find(',', colon);
            const size_t       at    = spec.find('@', comma);
            ScriptedPointer    p;
            const std::string  kind = colon != std::string::npos ? spec.substr(0, colon) : "";
            bool               ok   = colon != std::string::npos && comma != std::string::npos && at != std::string::npos;
            if (kind == "down" || kind == "rdown")
                p.Action = ScriptedPointer::Kind::Down;
            else if (kind == "up" || kind == "rup")
                p.Action = ScriptedPointer::Kind::Up;
            else if (kind == "move")
                p.Action = ScriptedPointer::Kind::Move;
            else
                ok = false;
            p.Button = (!kind.empty() && kind[0] == 'r') ? 1 : 0;
            if (ok)
            {
                p.X     = std::strtof(spec.substr(colon + 1, comma - colon - 1).c_str(), nullptr);
                p.Y     = std::strtof(spec.substr(comma + 1, at - comma - 1).c_str(), nullptr);
                p.Frame = std::atoi(spec.substr(at + 1).c_str());
                config.PointerScript.push_back(p);
            }
            else
                LOG_ERROR_MESSAGE("--pointer expects down|move|up|rdown|rup:x,y@frame, got '", spec, "'");
        }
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
