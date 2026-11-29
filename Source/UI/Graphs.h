#pragma once
#include "Theme.h"
#include <array>

namespace pc
{
// A titled glass card with an x/y plot of A (solid) vs B (dashed) lines
class LineGraph : public juce::Component
{
public:
    struct Series { std::vector<float> x, y; juce::Colour colour; bool dashed = false; float width = 2.0f; float alpha = 1.0f; };

    juce::String title, subtitle, xUnit, yUnit;
    bool logX = false, logY = false;
    float xMin = 0, xMax = 1, yMin = 0, yMax = 1;
    bool autoY = true;
    float minYSpan = 6.0f;
    std::vector<Series> series;
    juce::String emptyText = "Not measured";
    std::function<juce::String (float)> xLabel, yLabel;

    void setSeries (std::vector<Series> s) { series = std::move (s); fitY(); repaint(); }

    void fitY()
    {
        if (! autoY) return;
        float lo = 1e9f, hi = -1e9f;
        for (auto& s : series) for (size_t i = 0; i < s.y.size(); ++i)
            if (std::isfinite (s.y[i]) && (s.x.empty() || (s.x[i] >= xMin && s.x[i] <= xMax))) { lo = std::min (lo, s.y[i]); hi = std::max (hi, s.y[i]); }
        if (lo > hi) { yMin = -1; yMax = 1; return; }
        if (logY) { yMin = std::pow (10.0f, std::floor (std::log10 (std::max (lo, 1e-4f)))); yMax = std::pow (10.0f, std::ceil (std::log10 (std::max (hi, yMin * 10.0f)))); return; }
        const float mid = 0.5f * (lo + hi), span = std::max (minYSpan, (hi - lo) * 1.15f);
        yMin = mid - span * 0.5f; yMax = mid + span * 0.5f;
    }

    void paint (juce::Graphics& g) override
    {
        auto r = getLocalBounds().toFloat();
        theme::glass (g, r);
        auto area = getLocalBounds().reduced (14, 10);
        auto head = area.removeFromTop (22);
        g.setColour (theme::text); g.setFont (theme::font (14.0f, true));
        const int tw = juce::GlyphArrangement::getStringWidthInt (theme::font (14.0f, true), title);
        g.drawText (title, head, juce::Justification::centredLeft);
        g.setColour (theme::dim); g.setFont (theme::font (12.5f));
        g.drawText (subtitle, head.withTrimmedLeft (tw + 8), juce::Justification::centredLeft);
        plot = area.withTrimmedLeft (40).withTrimmedBottom (18).withTrimmedTop (4).toFloat();

        bool any = false; for (auto& s : series) any |= ! s.y.empty();
        if (! any) { g.setColour (theme::faint); g.setFont (theme::font (13.0f)); g.drawText (emptyText, plot.toNearestInt(), juce::Justification::centred); return; }

        // grid + labels
        g.setFont (theme::font (10.5f));
        for (float v : xTicks())
        {
            const float px = mapX (v);
            g.setColour (theme::grid); g.drawVerticalLine ((int) px, plot.getY(), plot.getBottom());
            g.setColour (theme::faint);
            g.drawText (xLabel ? xLabel (v) : juce::String (v), juce::Rectangle<float> (px - 30, plot.getBottom() + 2, 60, 14), juce::Justification::centred);
        }
        for (float v : yTicks())
        {
            const float py = mapY (v);
            g.setColour (theme::grid); g.drawHorizontalLine ((int) py, plot.getX(), plot.getRight());
            g.setColour (theme::faint);
            g.drawText (yLabel ? yLabel (v) : juce::String (v, std::abs (yMax - yMin) < 4 ? 1 : 0), juce::Rectangle<float> (plot.getX() - 42, py - 7, 38, 14), juce::Justification::centredRight);
        }
        juce::Graphics::ScopedSaveState ss (g);
        g.reduceClipRegion (plot.expanded (1).toNearestInt());
        for (auto& s : series)
        {
            juce::Path p; bool started = false;
            for (size_t i = 0; i < s.y.size(); ++i)
            {
                const float xv = s.x.empty() ? (float) i : s.x[i];
                if (! std::isfinite (s.y[i]) || (logY && s.y[i] <= 0)) { started = false; continue; }
                const juce::Point<float> pt (mapX (xv), mapY (s.y[i]));
                if (! started) { p.startNewSubPath (pt); started = true; } else p.lineTo (pt);
            }
            juce::PathStrokeType st (s.width, juce::PathStrokeType::curved, juce::PathStrokeType::rounded);
            if (s.dashed)
            {
                const float d[] = { 6.0f, 4.0f }; juce::Path dp; st.createDashedStroke (dp, p, d, 2);
                g.setColour (s.colour.withAlpha (s.alpha)); g.fillPath (dp);
            }
            else
            {
                g.setColour (s.colour.withAlpha (0.18f * s.alpha)); g.strokePath (p, juce::PathStrokeType (s.width + 4.0f));   // neon glow
                g.setColour (s.colour.withAlpha (s.alpha)); g.strokePath (p, st);
            }
        }
    }

private:
    juce::Rectangle<float> plot;
    float mapX (float v) const
    {
        const float t = logX ? (std::log10 (std::max (v, 1e-6f)) - std::log10 (xMin)) / (std::log10 (xMax) - std::log10 (xMin)) : (v - xMin) / (xMax - xMin);
        return plot.getX() + t * plot.getWidth();
    }
    float mapY (float v) const
    {
        const float t = logY ? (std::log10 (std::max (v, 1e-6f)) - std::log10 (yMin)) / (std::log10 (yMax) - std::log10 (yMin)) : (v - yMin) / (yMax - yMin);
        return plot.getBottom() - t * plot.getHeight();
    }
    static std::vector<float> niceTicks (float lo, float hi, int want)
    {
        const float raw = (hi - lo) / (float) want; const float mag = std::pow (10.0f, std::floor (std::log10 (raw)));
        float step = mag; for (float m : { 1.0f, 2.0f, 2.5f, 5.0f, 10.0f }) if (raw <= m * mag) { step = m * mag; break; }
        std::vector<float> t; for (float v = std::ceil (lo / step) * step; v <= hi + step * 0.01f; v += step) t.push_back (std::abs (v) < step * 1e-3f ? 0.0f : v);
        return t;
    }
    std::vector<float> xTicks() const
    {
        if (logX) { std::vector<float> t; for (float v : { 20.f, 50.f, 100.f, 200.f, 500.f, 1000.f, 2000.f, 5000.f, 10000.f, 20000.f }) if (v >= xMin && v <= xMax) t.push_back (v); return t; }
        return niceTicks (xMin, xMax, 5);
    }
    std::vector<float> yTicks() const
    {
        if (logY) { std::vector<float> t; for (float v = yMin; v <= yMax * 1.01f; v *= 10.0f) t.push_back (v); return t; }
        return niceTicks (yMin, yMax, 4);
    }
};

// Pseudo-3D harmonic waterfall: H1..H10 peaks, one row per input level (back = quiet, front = loud)
class WaterfallGraph : public juce::Component
{
public:
    std::vector<std::array<float, 10>> a, b;   // rows for A and B
    std::vector<float> levels;

    void paint (juce::Graphics& g) override
    {
        theme::glass (g, getLocalBounds().toFloat());
        auto area = getLocalBounds().reduced (14, 10);
        auto head = area.removeFromTop (22);
        g.setColour (theme::text); g.setFont (theme::font (14.0f, true)); g.drawText ("Harmonic waterfall", head, juce::Justification::centredLeft);
        g.setColour (theme::dim); g.setFont (theme::font (12.5f));
        g.drawText ("H1-H10 as the level rises", head.withTrimmedLeft (140), juce::Justification::centredLeft);
        if (a.empty() || b.empty()) { g.setColour (theme::faint); g.setFont (theme::font (13.0f)); g.drawText ("Not measured", area, juce::Justification::centred); return; }

        auto r = area.toFloat().withTrimmedBottom (18).withTrimmedTop (6);
        const int rows = 7;
        const float depthX = r.getWidth() * 0.12f, depthY = r.getHeight() * 0.42f;
        const float baseW = r.getWidth() - depthX - 16.0f, baseH = r.getHeight() - depthY;
        const float x0 = r.getX() + 8.0f, yBase = r.getBottom();
        g.setColour (theme::grid);
        g.drawLine (x0, yBase, x0 + baseW, yBase); g.drawLine (x0 + baseW, yBase, x0 + baseW + depthX, yBase - depthY);
        g.setFont (theme::font (10.5f)); g.setColour (theme::faint);
        for (int h = 0; h < 10; ++h) g.drawText ("H" + juce::String (h + 1), juce::Rectangle<float> (x0 + baseW * (h + 0.5f) / 10.0f - 14, yBase + 2, 28, 14), juce::Justification::centred);
        g.drawText ("back = quiet, front = loud", juce::Rectangle<float> (r.getRight() - 170, r.getY() - 4, 170, 14), juce::Justification::centredRight);

        auto rowPath = [&] (const std::array<float, 10>& hs, float ox, float oy)
        {
            juce::Path p;
            for (int i = 0; i <= 300; ++i)
            {
                const float xn = (float) i / 300.0f * 10.0f - 0.5f;
                float v = 0;
                for (int h = 0; h < 10; ++h)
                {
                    const float amp = std::pow (juce::jlimit (0.0f, 1.0f, (hs[(size_t) h] + 100.0f) / 100.0f), 1.6f);
                    v = std::max (v, amp * std::exp (-std::pow ((xn - (float) h) / 0.13f, 2.0f)));
                }
                const juce::Point<float> pt (x0 + ox + (xn + 0.5f) / 10.0f * baseW, yBase - oy - v * baseH * 0.95f);
                if (i == 0) p.startNewSubPath (pt); else p.lineTo (pt);
            }
            return p;
        };
        const size_t n = std::min (a.size(), b.size());
        for (int k = 0; k < rows; ++k)                       // back (quiet) to front (loud)
        {
            const size_t idx = (size_t) juce::jlimit (0, (int) n - 1, (int) std::round ((float) k / (rows - 1) * (float) (n - 1)));
            const float depth = 1.0f - (float) k / (rows - 1);
            const float ox = depth * depthX, oy = depth * depthY, alpha = 0.3f + 0.7f * (1.0f - depth);
            auto pb = rowPath (b[idx], ox + 3.0f, oy), pa = rowPath (a[idx], ox, oy);
            g.setColour (theme::colB.withAlpha (alpha)); g.strokePath (pb, juce::PathStrokeType (1.4f));
            g.setColour (theme::colA.withAlpha (alpha)); g.strokePath (pa, juce::PathStrokeType (1.4f));
        }
    }
};
} // namespace pc
