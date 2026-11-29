#pragma once
#include "TestSignal.h"
#include <array>

namespace pc
{
// What one plugin did to the test signal
struct Analysis
{
    bool hasEQ = false, hasSteps = false, hasBursts = false, hasImd = false, hasPink = false;
    std::vector<float> freq, magLow, phaseLow, magHot;     // 1/24-octave bands, dB (gain) and degrees
    std::vector<float> levels;                             // step input levels, dBFS
    std::vector<float> gain1k, gain100, gain5k;            // fundamental gain at each level, dB
    std::vector<float> thd1k;                              // %
    std::vector<std::array<float, 10>> harm1k;             // H1..H10, dB re fundamental
    std::vector<float> burstGain;                          // dB, one value every 5 ms
    float imdPct = 0;
    std::vector<float> pinkOut;                            // aligned output of the pink noise, for the null test
    int latency = 0;
};

struct Scores
{
    float eq = -1, compression = -1, dynamics = -1, distortion = -1, harmonics = -1, null = -1;   // 0..100, -1 = not measured
    float nullDb = 0, overall = 0;
    juce::String summary;
};

struct SettingResult
{
    juce::String label;
    Analysis a, b;
    Scores scores;
};

int findLatency (const TestSignal&, const float* out, int outLen);
Analysis analyse (const TestSignal&, const float* alignedOut, int len);
Scores compare (const Analysis& a, const Analysis& b);
float nullResidualDb (const float* a, const float* b, int n, float* gainUsed = nullptr);
} // namespace pc
