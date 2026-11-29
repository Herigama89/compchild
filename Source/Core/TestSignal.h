#pragma once
#include <juce_audio_basics/juce_audio_basics.h>
#include <vector>

// Test signals played through both plugins. Every segment is preceded by silence so
// compressors fully recover; an alignment chirp at the start measures the plugin latency.
namespace pc
{
enum Test : int
{
    testEQ = 1, testHarmonics = 2, testDistortion = 4, testCompression = 8, testDynamics = 16, testNull = 32
};

struct Segment
{
    juce::String name;   // chirp, sweep_-30, sweep_-10, steps_1k, steps_100, steps_5k, bursts, imd, pink
    int start = 0, length = 0;
};

struct TestSignal
{
    static constexpr double fs = 48000.0;
    static constexpr int stepLevels = 21;            // -40 .. 0 dBFS in 2 dB steps
    static constexpr float stepSeconds = 1.5f;
    juce::AudioBuffer<float> audio;                  // mono
    std::vector<Segment> segments;

    const Segment* find (const juce::String& n) const
    {
        for (auto& s : segments) if (s.name == n) return &s;
        return nullptr;
    }
    static float stepLevelDb (int k) { return -40.0f + 2.0f * (float) k; }
    double seconds() const { return audio.getNumSamples() / fs; }

    static TestSignal build (int tests)
    {
        TestSignal t;
        std::vector<float> x;
        auto silence = [&] (double s) { x.insert (x.end(), (size_t) (s * fs), 0.0f); };
        auto db = [] (double d) { return (float) std::pow (10.0, d / 20.0); };
        auto add = [&] (const juce::String& name, std::vector<float> seg, double gap)
        {
            t.segments.push_back ({ name, (int) x.size(), (int) seg.size() });
            x.insert (x.end(), seg.begin(), seg.end());
            silence (gap);
        };
        auto fades = [] (std::vector<float>& s, int n)
        {
            n = juce::jmin (n, (int) s.size() / 2);
            for (int i = 0; i < n; ++i) { const float g = (float) i / (float) n; s[(size_t) i] *= g; s[s.size() - 1 - (size_t) i] *= g; }
        };
        auto sweep = [&] (double amp, double secs, double f1, double f2)
        {
            const int n = (int) (secs * fs); std::vector<float> s ((size_t) n);
            const double K = secs / std::log (f2 / f1);
            for (int i = 0; i < n; ++i) { const double tt = i / fs; s[(size_t) i] = (float) (amp * std::sin (2.0 * juce::MathConstants<double>::pi * f1 * K * (std::exp (tt / K) - 1.0))); }
            fades (s, (int) (0.02 * fs));
            return s;
        };
        auto tone = [&] (double f, const std::vector<std::pair<double, double>>& envSecDb)   // phase-continuous level changes
        {
            std::vector<float> s; double ph = 0; float sm = 0;
            for (auto& [secs, d] : envSecDb)
            {
                const int n = (int) (secs * fs); const float a = db (d);
                for (int i = 0; i < n; ++i)
                {
                    sm += (a - sm) * (1.0f / 48.0f);            // ~1 ms level ramp
                    s.push_back (sm * (float) std::sin (ph));
                    ph += 2.0 * juce::MathConstants<double>::pi * f / fs;
                }
            }
            fades (s, 480);
            return s;
        };

        silence (0.5);
        add ("chirp", sweep (db (-20), 0.5, 100.0, 12000.0), 1.0);
        if (tests & testEQ)
        {
            add ("sweep_-30", sweep (db (-30), 12.0, 20.0, 22000.0), 1.5);
            add ("sweep_-10", sweep (db (-10), 12.0, 20.0, 22000.0), 2.5);
        }
        if (tests & (testHarmonics | testDistortion | testCompression))
            for (auto f : { 1000.0, 100.0, 5000.0 })
            {
                std::vector<std::pair<double, double>> env;
                for (int k = 0; k < stepLevels; ++k) env.push_back ({ stepSeconds, stepLevelDb (k) });
                add (f > 999.0 && f < 1001.0 ? "steps_1k" : f < 101.0 ? "steps_100" : "steps_5k", tone (f, env), 3.0);
            }
        if (tests & testDynamics)
            add ("bursts", tone (1000.0, { { 2.0, -30 }, { 3.0, -6 }, { 12.0, -30 }, { 0.3, -6 }, { 12.0, -30 } }), 2.0);
        if (tests & testDistortion)
        {
            const int n = (int) (8.0 * fs); std::vector<float> s ((size_t) n);
            for (int i = 0; i < n; ++i)
            {
                const double tt = i / fs;
                s[(size_t) i] = (float) (db (-12) * (0.8 * std::sin (2 * juce::MathConstants<double>::pi * 60 * tt) + 0.2 * std::sin (2 * juce::MathConstants<double>::pi * 7000 * tt)));
            }
            fades (s, 2400);
            add ("imd", s, 2.0);
        }
        if (tests & testNull)
        {
            // pink noise (Voss-McCartney), -18 dBFS RMS
            const int n = (int) (15.0 * fs); std::vector<float> s ((size_t) n);
            juce::Random r (1234); float rows[16] {}; float sum = 0; int counter = 0;
            for (int i = 0; i < n; ++i)
            {
                ++counter; int k = 0; int c = counter;
                while ((c & 1) == 0 && k < 15) { c >>= 1; ++k; }
                sum -= rows[k]; rows[k] = r.nextFloat() * 2.0f - 1.0f; sum += rows[k];
                s[(size_t) i] = sum + (r.nextFloat() * 2.0f - 1.0f);
            }
            double e = 0; for (auto v : s) e += (double) v * v;
            const float g = db (-18) / (float) std::sqrt (e / n);
            for (auto& v : s) v *= g;
            fades (s, 2400);
            add ("pink", s, 2.0);
        }
        t.audio.setSize (1, (int) x.size());
        std::copy (x.begin(), x.end(), t.audio.getWritePointer (0));
        return t;
    }
};
} // namespace pc
