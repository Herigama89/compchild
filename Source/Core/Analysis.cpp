#include "Analysis.h"
#include <juce_dsp/juce_dsp.h>
#include <complex>
#include <numeric>

namespace pc
{
namespace
{
    constexpr double fs = TestSignal::fs;
    float toDb (double v) { return (float) (20.0 * std::log10 (std::max (v, 1e-12))); }

    // forward real FFT of x (zero padded) -> complex bins 0..N/2
    std::vector<std::complex<float>> rfft (const float* x, int n, int& N)
    {
        int order = 1; while ((1 << order) < n) ++order;
        N = 1 << order;
        juce::dsp::FFT fft (order);
        std::vector<float> buf ((size_t) N * 2, 0.0f);
        std::copy (x, x + n, buf.begin());
        fft.performRealOnlyForwardTransform (buf.data(), true);
        std::vector<std::complex<float>> c ((size_t) N / 2 + 1);
        for (int i = 0; i <= N / 2; ++i) c[(size_t) i] = { buf[(size_t) (2 * i)], buf[(size_t) (2 * i + 1)] };
        return c;
    }

    // amplitude of a sine at frequency f in a Hann-windowed block
    double toneAmp (const float* x, int n, double f)
    {
        double re = 0, im = 0, ws = 0;
        const double w0 = 2.0 * juce::MathConstants<double>::pi * f / fs;
        double c = 1, s = 0; const double cw = std::cos (w0), sw = std::sin (w0);
        for (int i = 0; i < n; ++i)
        {
            const double w = 0.5 - 0.5 * std::cos (2.0 * juce::MathConstants<double>::pi * i / (n - 1));
            re += x[i] * w * c; im -= x[i] * w * s; ws += w;
            const double c2 = c * cw - s * sw; s = s * cw + c * sw; c = c2;
            if ((i & 1023) == 0) { const double m = std::sqrt (c * c + s * s); c /= m; s /= m; }
        }
        return 2.0 * std::sqrt (re * re + im * im) / ws;
    }

    double rms (const float* x, int n) { double e = 0; for (int i = 0; i < n; ++i) e += (double) x[i] * x[i]; return std::sqrt (e / std::max (1, n)); }
}

int findLatency (const TestSignal& t, const float* out, int outLen)
{
    const auto* c = t.find ("chirp");
    if (c == nullptr) return 0;
    const int maxLag = (int) (1.0 * fs);
    const int n = c->length;
    if (c->start + n + maxLag > outLen) return 0;
    // cross-correlate via FFT
    std::vector<float> a ((size_t) (n + maxLag), 0.0f), b ((size_t) (n + maxLag), 0.0f);
    std::copy (t.audio.getReadPointer (0) + c->start, t.audio.getReadPointer (0) + c->start + n, a.begin());
    std::copy (out + c->start, out + c->start + n + maxLag, b.begin());
    int N = 0;
    auto A = rfft (a.data(), (int) a.size(), N); int N2 = 0;
    auto B = rfft (b.data(), (int) b.size(), N2);
    int order = 1; while ((1 << order) < N) ++order;
    juce::dsp::FFT fft (order);
    std::vector<float> buf ((size_t) N * 2, 0.0f);
    for (int i = 0; i <= N / 2; ++i)
    {
        const auto p = B[(size_t) i] * std::conj (A[(size_t) i]);
        buf[(size_t) (2 * i)] = p.real(); buf[(size_t) (2 * i + 1)] = p.imag();
    }
    fft.performRealOnlyInverseTransform (buf.data());
    int best = 0; float bv = 0;
    for (int lag = 0; lag < maxLag; ++lag) if (std::abs (buf[(size_t) lag]) > bv) { bv = std::abs (buf[(size_t) lag]); best = lag; }
    return best;
}

Analysis analyse (const TestSignal& t, const float* y, int len)
{
    Analysis r;
    const float* x = t.audio.getReadPointer (0);
    auto seg = [&] (const char* n) { auto* s = t.find (n); return (s != nullptr && s->start + s->length <= len) ? s : nullptr; };

    // ---- frequency response from the log sweeps
    auto response = [&] (const Segment* s, std::vector<float>& mag, std::vector<float>* phase)
    {
        const int n = s->length + (int) (0.5 * fs);
        int N = 0, N2 = 0;
        auto X = rfft (x + s->start, std::min (n, t.audio.getNumSamples() - s->start), N);
        auto Y = rfft (y + s->start, std::min (n, len - s->start), N2);
        const double df = fs / N;
        r.freq.clear();
        float prevPh = 0, ref = 0; bool first = true;
        std::vector<float> ph;
        for (int k = 0; k <= 240; ++k)
        {
            const double fc = 20.0 * std::pow (1000.0, k / 240.0);   // 20 Hz .. 20 kHz, 1/24 octave
            const int i0 = std::max (1, (int) (fc / std::pow (2.0, 1.0 / 48.0) / df)), i1 = std::max (i0 + 1, (int) (fc * std::pow (2.0, 1.0 / 48.0) / df));
            std::complex<double> num = 0; double den = 0;
            for (int i = i0; i <= i1 && i < (int) X.size(); ++i)
            {
                num += std::complex<double> (Y[(size_t) i]) * std::conj (std::complex<double> (X[(size_t) i]));
                den += std::norm (std::complex<double> (X[(size_t) i]));
            }
            const auto H = den > 0 ? num / den : std::complex<double> (0);
            r.freq.push_back ((float) fc);
            mag.push_back (toDb (std::abs (H)));
            float p = (float) juce::radiansToDegrees (std::arg (H));
            if (! first) { while (p - prevPh > 180.0f) p -= 360.0f; while (p - prevPh < -180.0f) p += 360.0f; }
            first = false; prevPh = p; ph.push_back (p);
            if (std::abs (fc - 1000.0) < 15.0) ref = p;
        }
        if (phase != nullptr)
        {
            phase->clear();
            for (auto p : ph) { float q = p - ref; while (q > 180.0f) q -= 360.0f; while (q < -180.0f) q += 360.0f; phase->push_back (q); }
        }
    };
    if (auto* s = seg ("sweep_-30")) { response (s, r.magLow, &r.phaseLow); r.hasEQ = true; }
    if (auto* s = seg ("sweep_-10")) response (s, r.magHot, nullptr);

    // ---- level steps: compression curve, THD and harmonics
    auto steps = [&] (const Segment* s, double f0, std::vector<float>& gain, bool full)
    {
        for (int k = 0; k < TestSignal::stepLevels; ++k)
        {
            const int a = s->start + (int) ((k * TestSignal::stepSeconds + 0.9) * fs), n = (int) (0.5 * fs);
            const double h1 = toneAmp (y + a, n, f0);
            gain.push_back (toDb (h1) - TestSignal::stepLevelDb (k));
            if (! full) continue;
            std::array<float, 10> hs {}; double e = 0;
            for (int h = 1; h <= 10; ++h)
            {
                if (h * f0 > fs / 2 - 200) { hs[(size_t) (h - 1)] = -120.0f; continue; }
                const double ah = h == 1 ? h1 : toneAmp (y + a, n, h * f0);
                hs[(size_t) (h - 1)] = h == 1 ? 0.0f : std::max (-120.0f, toDb (ah / std::max (h1, 1e-12)));
                if (h > 1) e += ah * ah;
            }
            r.harm1k.push_back (hs);
            r.thd1k.push_back ((float) (100.0 * std::sqrt (e) / std::max (h1, 1e-12)));
        }
    };
    if (auto* s = seg ("steps_1k"))
    {
        r.hasSteps = true;
        for (int k = 0; k < TestSignal::stepLevels; ++k) r.levels.push_back (TestSignal::stepLevelDb (k));
        steps (s, 1000.0, r.gain1k, true);
    }
    if (auto* s = seg ("steps_100")) steps (s, 100.0, r.gain100, false);
    if (auto* s = seg ("steps_5k"))  steps (s, 5000.0, r.gain5k, false);

    // ---- bursts: gain over time (attack & release)
    if (auto* s = seg ("bursts"))
    {
        r.hasBursts = true;
        const int blk = 240;   // 5 ms
        for (int i = 0; i + blk <= s->length; i += blk)
        {
            const double ri = rms (x + s->start + i, blk), ro = rms (y + s->start + i, blk);
            r.burstGain.push_back (ri > 1e-6 ? toDb (ro / ri) : (r.burstGain.empty() ? 0.0f : r.burstGain.back()));
        }
    }
    // ---- SMPTE IMD (60 Hz + 7 kHz)
    if (auto* s = seg ("imd"))
    {
        r.hasImd = true;
        const int a = s->start + (int) (3.0 * fs), n = (int) (2.0 * fs);
        const double c = toneAmp (y + a, n, 7000.0); double e = 0;
        for (int k = 1; k <= 3; ++k) { const double lo = toneAmp (y + a, n, 7000.0 - 60.0 * k), hi = toneAmp (y + a, n, 7000.0 + 60.0 * k); e += lo * lo + hi * hi; }
        r.imdPct = (float) (100.0 * std::sqrt (e) / std::max (c, 1e-12));
    }
    if (auto* s = seg ("pink")) { r.hasPink = true; r.pinkOut.assign (y + s->start, y + s->start + s->length); }
    return r;
}

float nullResidualDb (const float* a, const float* b, int n, float* gainUsed)
{
    double ab = 0, bb = 0, aa = 0;
    for (int i = 0; i < n; ++i) { ab += (double) a[i] * b[i]; bb += (double) b[i] * b[i]; aa += (double) a[i] * a[i]; }
    const double g = bb > 0 ? ab / bb : 1.0;          // least-squares level match
    double e = 0;
    for (int i = 0; i < n; ++i) { const double d = a[i] - g * b[i]; e += d * d; }
    if (gainUsed != nullptr) *gainUsed = (float) g;
    return aa > 0 ? (float) (10.0 * std::log10 (std::max (e / aa, 1e-14))) : 0.0f;
}

Scores compare (const Analysis& a, const Analysis& b)
{
    Scores s;
    auto rmsDiff = [] (const std::vector<float>& p, const std::vector<float>& q, size_t from = 0, size_t to = SIZE_MAX)
    {
        double e = 0; size_t n = 0;
        for (size_t i = from; i < std::min ({ p.size(), q.size(), to }); ++i) { e += (p[i] - q[i]) * (p[i] - q[i]); ++n; }
        return n ? std::sqrt (e / n) : 0.0;
    };
    auto clampScore = [] (double v) { return (float) juce::jlimit (0.0, 100.0, v); };

    if (a.hasEQ && b.hasEQ)
    {
        size_t i0 = 0, i1 = a.freq.size();
        for (size_t i = 0; i < a.freq.size(); ++i) { if (a.freq[i] < 30) i0 = i + 1; if (a.freq[i] <= 18000) i1 = i + 1; }
        s.eq = clampScore (100.0 - 25.0 * rmsDiff (a.magLow, b.magLow, i0, i1));
    }
    if (a.hasSteps && b.hasSteps)
    {
        const double d = (rmsDiff (a.gain1k, b.gain1k) * 2 + rmsDiff (a.gain100, b.gain100) + rmsDiff (a.gain5k, b.gain5k)) / 4.0;
        s.compression = clampScore (100.0 - 12.0 * d);
        double e = 0; int n = 0;
        for (size_t i = 0; i < std::min (a.thd1k.size(), b.thd1k.size()); ++i)
            if (a.thd1k[i] > 0.01f || b.thd1k[i] > 0.01f)
            { const double r = 20.0 * std::log10 (std::max (a.thd1k[i], 0.001f) / std::max (b.thd1k[i], 0.001f)); e += r * r; ++n; }
        double dist = n ? std::sqrt (e / n) : 0.0;
        if (a.hasImd && b.hasImd && (a.imdPct > 0.01f || b.imdPct > 0.01f))
            dist = 0.75 * dist + 0.25 * std::abs (20.0 * std::log10 (std::max (a.imdPct, 0.001f) / std::max (b.imdPct, 0.001f)));
        s.distortion = clampScore (100.0 - 3.0 * dist);
        e = 0; n = 0;
        for (size_t k = 10; k < std::min (a.harm1k.size(), b.harm1k.size()); k += 2)
            for (int h = 1; h < 5; ++h)
            { const double d2 = std::max (a.harm1k[k][(size_t) h], -100.0f) - std::max (b.harm1k[k][(size_t) h], -100.0f); e += d2 * d2; ++n; }
        s.harmonics = clampScore (100.0 - 1.2 * (n ? std::sqrt (e / n) : 0.0));
    }
    if (a.hasBursts && b.hasBursts) s.dynamics = clampScore (100.0 - 12.0 * rmsDiff (a.burstGain, b.burstGain));
    if (a.hasPink && b.hasPink)
    {
        s.nullDb = nullResidualDb (a.pinkOut.data(), b.pinkOut.data(), (int) std::min (a.pinkOut.size(), b.pinkOut.size()));
        s.null = clampScore ((-s.nullDb - 10.0) * 2.0);
    }
    struct C { const char* name; float v; };
    std::vector<C> cs;
    for (auto c : { C { "EQ curve", s.eq }, C { "compression curve", s.compression }, C { "attack & release", s.dynamics },
                    C { "distortion", s.distortion }, C { "harmonics", s.harmonics }, C { "null test", s.null } })
        if (c.v >= 0) cs.push_back (c);
    if (cs.empty()) { s.summary = "Nothing measured."; return s; }
    float sum = 0; for (auto& c : cs) sum += c.v;
    s.overall = sum / (float) cs.size();
    std::sort (cs.begin(), cs.end(), [] (auto& p, auto& q) { return p.v < q.v; });
    const juce::String verdict = s.overall >= 92 ? "Very close." : s.overall >= 80 ? "Close." : s.overall >= 60 ? "Noticeably different." : "Very different.";
    if (cs.front().v >= 97) s.summary = verdict + " Every measurement lines up.";
    else if (cs.size() > 1 && cs[1].v < 90) s.summary = verdict + " Biggest differences: " + cs[0].name + " and " + cs[1].name + ".";
    else s.summary = verdict + " Biggest difference: " + juce::String (cs[0].name) + ".";
    return s;
}
} // namespace pc
