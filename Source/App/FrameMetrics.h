#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include "Scenes/Common/SceneTypes.h"

// Per-frame performance numbers (spec §8.5, §10.1).
//
// Two consumers:
//  - the overlay: rolling-window averages (FPS over the last second, smoothed timings)
//  - --metrics: a benchmark summary over all frames after a warm-up (average and percentiles)
//
// CPU and GPU time are kept separate on purpose: CPU numbers are measured around our
// own code, GPU time comes from duration/timestamp queries and is "n/a" (< 0) when
// the backend can't provide it.
struct FrameSample
{
    double IntervalMs  = 0;  // wall time since the previous frame (what FPS is based on)
    double CpuFrameMs  = 0;  // CPU work inside Application::Frame
    double CpuUpdateMs = 0;  // scene simulation (IDemoScene::Update)
    double CpuRenderMs = 0;  // render submission (IDemoScene::Render)
    double GpuMs       = -1; // GPU time of the frame, < 0 if unavailable (results arrive a few frames late)
    FrameStats Stats;
};

class FrameMetrics
{
public:
    void Add(const FrameSample& s);
    void ResetBenchmark(); // restart the --metrics accumulation (e.g. after a scene switch)

    // Rolling values for the overlay.
    double Fps() const { return m_Fps; }
    const FrameSample& Smoothed() const { return m_Smoothed; }
    const FrameSample& Last() const { return m_Last; }
    const std::vector<float>& IntervalHistory() const { return m_History; } // ms, oldest first

    // Benchmark summary as JSON. warmupFrames are skipped.
    std::string SummaryJson(int warmupFrames, const std::string& extraFields) const;

private:
    // Rolling FPS over a 1 s window.
    std::vector<double> m_WindowIntervals;
    double              m_WindowSum = 0;
    double              m_Fps       = 0;

    FrameSample m_Smoothed;
    FrameSample m_Last;
    bool        m_HasSmoothed = false;

    std::vector<float> m_History; // last 120 intervals for the graph

    std::vector<FrameSample> m_All; // benchmark samples since ResetBenchmark()
};
