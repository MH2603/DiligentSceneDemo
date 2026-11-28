#include "App/FrameMetrics.h"

#include <algorithm>
#include <cstdio>
#include <numeric>

namespace
{

constexpr double kFpsWindowMs   = 1000.0;
constexpr size_t kHistoryLength = 120;
constexpr double kSmoothing     = 0.1; // exponential moving average weight
constexpr size_t kMaxBenchmark  = 100000;

double Percentile(std::vector<double> v, double p)
{
    if (v.empty())
        return 0;
    std::sort(v.begin(), v.end());
    const size_t i = static_cast<size_t>(p * static_cast<double>(v.size() - 1) + 0.5);
    return v[std::min(i, v.size() - 1)];
}

} // namespace

void FrameMetrics::Add(const FrameSample& s)
{
    m_Last = s;

    // Rolling FPS: frames in the last second / their total duration.
    if (s.IntervalMs > 0)
    {
        m_WindowIntervals.push_back(s.IntervalMs);
        m_WindowSum += s.IntervalMs;
        while (m_WindowSum > kFpsWindowMs && m_WindowIntervals.size() > 1)
        {
            m_WindowSum -= m_WindowIntervals.front();
            m_WindowIntervals.erase(m_WindowIntervals.begin());
        }
        m_Fps = m_WindowSum > 0 ? 1000.0 * static_cast<double>(m_WindowIntervals.size()) / m_WindowSum : 0;
    }

    // Smoothed timings (counters are shown as-is from the last frame).
    if (!m_HasSmoothed)
    {
        m_Smoothed    = s;
        m_HasSmoothed = true;
    }
    else
    {
        auto ema = [](double& acc, double v) { acc += (v - acc) * kSmoothing; };
        ema(m_Smoothed.IntervalMs, s.IntervalMs);
        ema(m_Smoothed.CpuFrameMs, s.CpuFrameMs);
        ema(m_Smoothed.CpuUpdateMs, s.CpuUpdateMs);
        ema(m_Smoothed.CpuRenderMs, s.CpuRenderMs);
        if (s.GpuMs >= 0)
        {
            if (m_Smoothed.GpuMs < 0)
                m_Smoothed.GpuMs = s.GpuMs;
            else
                ema(m_Smoothed.GpuMs, s.GpuMs);
        }
    }
    m_Smoothed.Stats = s.Stats;

    m_History.push_back(static_cast<float>(s.IntervalMs));
    if (m_History.size() > kHistoryLength)
        m_History.erase(m_History.begin());

    if (m_All.size() < kMaxBenchmark)
        m_All.push_back(s);
}

void FrameMetrics::ResetBenchmark()
{
    m_All.clear();
}

std::string FrameMetrics::SummaryJson(int warmupFrames, const std::string& extraFields) const
{
    const size_t first = std::min(m_All.size(), static_cast<size_t>(std::max(warmupFrames, 0)));
    std::vector<double> interval, cpuFrame, cpuUpdate, cpuRender, gpu;
    double              draws = 0, tris = 0, inst = 0;
    for (size_t i = first; i < m_All.size(); ++i)
    {
        const FrameSample& s = m_All[i];
        interval.push_back(s.IntervalMs);
        cpuFrame.push_back(s.CpuFrameMs);
        cpuUpdate.push_back(s.CpuUpdateMs);
        cpuRender.push_back(s.CpuRenderMs);
        if (s.GpuMs >= 0)
            gpu.push_back(s.GpuMs);
        draws += s.Stats.DrawCalls;
        tris += static_cast<double>(s.Stats.Triangles);
        inst += static_cast<double>(s.Stats.Instances);
    }
    const double n   = static_cast<double>(interval.size());
    auto         avg = [](const std::vector<double>& v) { return v.empty() ? 0.0 : std::accumulate(v.begin(), v.end(), 0.0) / static_cast<double>(v.size()); };

    char buf[1024];
    std::snprintf(buf, sizeof(buf),
                  "{%s\"frames\": %zu, \"warmup_frames\": %zu, "
                  "\"fps_avg\": %.2f, \"frame_ms\": {\"avg\": %.3f, \"p50\": %.3f, \"p95\": %.3f, \"p99\": %.3f}, "
                  "\"cpu_frame_ms_avg\": %.3f, \"cpu_update_ms_avg\": %.3f, \"cpu_render_ms_avg\": %.3f, "
                  "\"gpu_ms_avg\": %s, \"draw_calls_avg\": %.1f, \"triangles_avg\": %.0f, \"instances_avg\": %.0f",
                  extraFields.c_str(), interval.size(), first,
                  avg(interval) > 0 ? 1000.0 / avg(interval) : 0.0, avg(interval), Percentile(interval, 0.5),
                  Percentile(interval, 0.95), Percentile(interval, 0.99),
                  avg(cpuFrame), avg(cpuUpdate), avg(cpuRender),
                  gpu.empty() ? "null" : std::to_string(avg(gpu)).c_str(),
                  n > 0 ? draws / n : 0.0, n > 0 ? tris / n : 0.0, n > 0 ? inst / n : 0.0);
    std::string json = buf;

    // Scene counters of the last frame.
    if (!m_All.empty())
    {
        const FrameStats& st = m_All.back().Stats;
        json += ", \"counters\": {";
        for (uint32_t i = 0; i < st.CustomCount; ++i)
        {
            std::snprintf(buf, sizeof(buf), "%s\"%s\": %.3f", i ? ", " : "", st.Custom[i].Name, st.Custom[i].Value);
            json += buf;
        }
        json += "}";
    }
    json += "}";
    return json;
}
