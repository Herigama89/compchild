#pragma once
#include "Host.h"
#include "Analysis.h"

namespace pc
{
// Window that shows a hosted plugin's own interface
class PluginWindow : public juce::DocumentWindow
{
public:
    PluginWindow (juce::AudioPluginInstance& p, const juce::String& title, juce::Colour accent, std::function<void()> onClose)
        : DocumentWindow (title, juce::Colour (0xff10151c), DocumentWindow::closeButton), closed (std::move (onClose))
    {
        setUsingNativeTitleBar (true);
        juce::AudioProcessorEditor* ed = p.hasEditor() ? p.createEditorAndMakeActive() : nullptr;
        if (ed == nullptr) ed = new juce::GenericAudioProcessorEditor (p);
        setContentOwned (ed, true);
        setResizable (ed->isResizable(), false);
        juce::ignoreUnused (accent);
        centreWithSize (getWidth(), getHeight());
        setVisible (true);
        toFront (true);
    }
    void closeButtonPressed() override { if (closed) closed(); }
private:
    std::function<void()> closed;
};

struct Slot
{
    juce::String role;                 // "A" or "B"
    juce::PluginDescription desc;
    std::unique_ptr<juce::AudioPluginInstance> plugin;
    std::unique_ptr<PluginWindow> window;
    int sweepParam = -1;               // index into plugin->getParameters()
    bool loaded() const { return plugin != nullptr; }
    void closeWindow() { window = nullptr; }
    void reset() { closeWindow(); plugin = nullptr; sweepParam = -1; }
};

enum class PluginType { compressor, eq, saturation, channelStrip };

struct Session
{
    Slot a { "A" }, b { "B" };
    PluginType type = PluginType::compressor;
    int tests = testEQ | testHarmonics | testDistortion | testCompression | testDynamics | testNull;
    bool sweep = false;
    int sweepSteps = 5;
    std::vector<SettingResult> results;
    TestSignal signal;

    int effectiveTests() const
    {
        int t = tests;
        if (t & (testHarmonics | testDistortion | testCompression)) t |= testHarmonics | testDistortion | testCompression;  // they share one signal
        return t;
    }
};

// Runs the whole comparison on a background thread
class RunJob : public juce::Thread
{
public:
    struct Progress { int setting = 0, settings = 1; int slot = 0; float fraction = 0; double samplePos = 0; juce::String stage; };
    std::function<void (Progress)> onProgress;
    std::function<void (int settingIndex)> onSetting;          // a setting finished (Session::results updated)
    std::function<void (int slot, std::vector<float> burstGain, std::vector<float> gain1k)> onPluginDone;   // A or B analysed
    std::function<void (bool ok, juce::String message)> onFinished;
    SettingResult current;                                      // being filled (worker thread only)

    explicit RunJob (Session& s) : Thread ("PluginCompare run"), session (s) {}
    ~RunJob() override { life.reset(); cancel = true; stopThread (20000); }

    void requestStop() { cancel = true; }

    void run() override
    {
        juce::String err;
        const bool ok = runAll (err);
        post ([this, ok, err] { if (onFinished) onFinished (ok, ok ? juce::String() : err); });
    }

    // also used directly (on the message thread) by the command-line mode
    bool runAll (juce::String& err)
    {
        auto& S = session;   // the caller builds S.signal and clears S.results before starting
        Slot* slots[2] = { &S.a, &S.b };

        // settings: either "as set in the plugin windows", or a sweep of one knob on each plugin
        std::vector<float> values;
        const bool sweep = S.sweep && S.a.sweepParam >= 0 && S.b.sweepParam >= 0;
        if (sweep) for (int i = 0; i < S.sweepSteps; ++i) values.push_back ((float) i / (float) (S.sweepSteps - 1));
        else values.push_back (-1.0f);

        float orig[2] = { 0, 0 };
        auto param = [&] (int s) -> juce::AudioProcessorParameter*
        {
            auto& ps = slots[s]->plugin->getParameters();
            return juce::isPositiveAndBelow (slots[s]->sweepParam, ps.size()) ? ps[slots[s]->sweepParam] : nullptr;
        };
        if (sweep) onMessageThread ([&] { for (int s = 0; s < 2; ++s) if (auto* p = param (s)) orig[s] = p->getValue(); });

        bool ok = true;
        for (size_t i = 0; i < values.size() && ok; ++i)
        {
            current = {};
            if (sweep)
                onMessageThread ([&]
                {
                    for (int s = 0; s < 2; ++s) if (auto* p = param (s)) p->setValueNotifyingHost (values[i]);
                    auto* pa = param (0);
                    current.label = pa->getName (24) + "  " + pa->getCurrentValueAsText() + pa->getLabel();
                    auto* pb = param (1);
                    const auto tb = pb->getCurrentValueAsText() + pb->getLabel();
                    if (tb != pa->getCurrentValueAsText() + pa->getLabel()) current.label << "  (B: " << tb << ")";
                });
            else current.label = "Current settings";

            for (int s = 0; s < 2 && ok; ++s)
            {
                juce::AudioBuffer<float> out;
                const auto n = values.size();
                auto prog = [this, i, s, n] (float f)
                {
                    Progress p; p.setting = (int) i; p.settings = (int) n; p.slot = s;
                    p.fraction = ((float) i * 2 + (float) s + f) / (float) (n * 2);
                    p.samplePos = f * (session.signal.audio.getNumSamples() + TestSignal::fs * 1.5);
                    p.stage = juce::String ("Rendering ") + (s == 0 ? "A" : "B");
                    post ([this, p] { if (onProgress) onProgress (p); });
                };
                prog (0.0f);
                if (! renderOffline (*slots[s]->plugin, S.signal.audio, TestSignal::fs, out, prog, cancel, err))
                {
                    err = juce::String (s == 0 ? "Plugin A: " : "Plugin B: ") + err; ok = false; break;
                }
                const int lat = findLatency (S.signal, out.getReadPointer (0), out.getNumSamples());
                const int len = out.getNumSamples() - lat;
                auto an = analyse (S.signal, out.getReadPointer (0) + lat, len);
                an.latency = lat;
                (s == 0 ? current.a : current.b) = std::move (an);
                auto& done = s == 0 ? current.a : current.b;
                post ([this, s, bg = done.burstGain, g1 = done.gain1k] { if (onPluginDone) onPluginDone (s, bg, g1); });
            }
            if (! ok) break;
            current.scores = compare (current.a, current.b);
            auto res = current;
            onMessageThread ([&] { S.results.push_back (std::move (res)); });
            const int idx = (int) i;
            post ([this, idx] { if (onSetting) onSetting (idx); });
        }
        if (sweep) onMessageThread ([&] { for (int s = 0; s < 2; ++s) if (auto* p = param (s)) p->setValueNotifyingHost (orig[s]); });
        return ok;
    }

    std::atomic<bool> cancel { false };

private:
    Session& session;
    std::shared_ptr<bool> life = std::make_shared<bool> (true);
    void post (std::function<void()> f)
    {
        if (juce::MessageManager::getInstance()->isThisTheMessageThread()) { f(); return; }
        std::weak_ptr<bool> w = life;
        juce::MessageManager::callAsync ([w, f = std::move (f)] { if (w.lock()) f(); });
    }
};
} // namespace pc
