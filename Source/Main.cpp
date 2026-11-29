#include "UI/MainComponent.h"

// Command line (used for testing):
//   PluginCompare --compare <pluginA> <pluginB> --out <folder> [--setB "Param=0.7"] [--sweep N] [--type eq] [--audio file.wav]
class PluginCompareApp : public juce::JUCEApplication
{
public:
    const juce::String getApplicationName() override { return "Plugin Compare"; }
    const juce::String getApplicationVersion() override { return "1.0.0"; }
    bool moreThanOneInstanceAllowed() override { return true; }

    void initialise (const juce::String& cmd) override
    {
        auto args = juce::StringArray::fromTokens (cmd, true);
        for (auto& a : args) a = a.unquoted();
        if (args.contains ("--compare")) { juce::MessageManager::callAsync ([this, args] { setApplicationReturnValue (runCli (args)); quit(); }); return; }
        window = std::make_unique<MainWindow>();
    }
    void shutdown() override { window = nullptr; }
    void systemRequestedQuit() override { quit(); }

private:
    struct MainWindow : juce::DocumentWindow
    {
        MainWindow() : DocumentWindow ("Plugin Compare", juce::Colour (0xff0a0e14), DocumentWindow::allButtons)
        {
            setUsingNativeTitleBar (true);
            setContentOwned (new pc::MainComponent(), true);
            setResizable (true, true);
            setResizeLimits (1120, 720, 3000, 2000);
            centreWithSize (1280, 800);
            setVisible (true);
        }
        void closeButtonPressed() override { juce::JUCEApplication::getInstance()->systemRequestedQuit(); }
    };

    static juce::String opt (const juce::StringArray& a, const juce::String& key, int offset = 1)
    {
        const int i = a.indexOf (key);
        return i >= 0 && i + offset < a.size() ? a[i + offset] : juce::String();
    }

    int runCli (const juce::StringArray& a)
    {
        auto mc = std::make_unique<pc::MainComponent>();
        mc->setSize (1280, 800);
        juce::String err;
        for (int s = 0; s < 2; ++s)
            if (! mc->loadPluginSync (s, opt (a, "--compare", 1 + s), err)) { std::cerr << "load " << s << ": " << err << "\n"; return 1; }
        auto& S = mc->session;
        if (opt (a, "--type") == "eq") S.type = pc::PluginType::eq;
        if (auto set = opt (a, "--setB"); set.isNotEmpty())
            for (auto* p : S.b.plugin->getParameters())
                if (p->getName (100) == set.upToFirstOccurrenceOf ("=", false, false)) p->setValueNotifyingHost (set.fromFirstOccurrenceOf ("=", false, false).getFloatValue());
        if (auto n = opt (a, "--sweep"); n.isNotEmpty())
        {
            S.sweep = true; S.sweepSteps = n.getIntValue(); mc->setup.refresh();
            std::cout << "sweep A param " << S.a.sweepParam << " B param " << S.b.sweepParam << "\n";
        }
        S.signal = pc::TestSignal::build (S.effectiveTests());
        S.results.clear();
        mc->runPage.start();
        pc::RunJob job (S);
        job.onProgress = [&] (pc::RunJob::Progress p) { mc->runPage.progress (p); };
        job.onPluginDone = [&] (int s, std::vector<float> b, std::vector<float> g) { mc->runPage.pluginDone (s, b, g); };
        job.onSetting = [&] (int i) { mc->runPage.settingDone (i); };
        if (! job.runAll (err)) { std::cerr << "run: " << err << "\n"; return 1; }
        for (auto& r : S.results)
            std::cout << r.label << ": overall " << r.scores.overall << "  eq " << r.scores.eq << " comp " << r.scores.compression << " dyn " << r.scores.dynamics
                      << " dist " << r.scores.distortion << " harm " << r.scores.harmonics << " null " << r.scores.nullDb << " dB (" << r.scores.null << ")  latA "
                      << r.a.latency << " latB " << r.b.latency << "\n    " << r.scores.summary << "\n";
        mc->runPage.finished (true, {});
        const juce::File out (opt (a, "--out"));
        out.createDirectory();
        auto save = [&] (const juce::String& name)
        {
            auto img = mc->createComponentSnapshot (mc->getLocalBounds(), true, 1.0f);
            auto f = out.getChildFile (name); f.deleteFile();
            juce::FileOutputStream os (f); juce::PNGImageFormat().writeImageToStream (img, os);
        };
        mc->showPage (0); save ("1_setup.png");
        mc->showPage (1); save ("2_run.png");
        mc->showPage (2); save ("3_results.png");
        { auto img = mc->resultsPage.snapshot(); auto f = out.getChildFile ("report.png"); f.deleteFile(); juce::FileOutputStream os (f); juce::PNGImageFormat().writeImageToStream (img, os); }
        if (auto audio = opt (a, "--audio"); audio.isNotEmpty())
        {
            mc->showPage (3);
            mc->listen.loadFile (juce::File (audio));
            for (int i = 0; i < 600 && ! mc->listen.rendered(); ++i) juce::MessageManager::getInstance()->runDispatchLoopUntil (100);
            juce::MessageManager::getInstance()->runDispatchLoopUntil (200);
            save ("4_listen.png");
        }
        else { mc->showPage (3); save ("4_listen.png"); }
        mc = nullptr;
        return 0;
    }

    std::unique_ptr<MainWindow> window;
};

START_JUCE_APPLICATION (PluginCompareApp)
