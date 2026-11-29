#pragma once
#include "Theme.h"
#include "Graphs.h"
#include "../Core/Session.h"
#include <juce_audio_utils/juce_audio_utils.h>

namespace pc
{
class MainComponent;

//==============================================================================
class SetupPage : public juce::Component, private juce::Timer
{
public:
    explicit SetupPage (MainComponent&);
    void paint (juce::Graphics&) override;
    void resized() override;
    void refresh();

private:
    struct Card
    {
        juce::TextButton choose { "Choose plugin..." }, open { "Open plugin window" };
        juce::ComboBox sweepParam;
        juce::Rectangle<int> bounds;
    };
    void timerCallback() override;
    void chooseFor (int slot);
    void layoutCard (Card&, juce::Rectangle<int>);
    void paintCard (juce::Graphics&, const Card&, const Slot&, juce::Colour, const juce::String& role);
    void updateEstimate();

    MainComponent& main;
    Card cards[2];
    juce::TextButton typeChips[4];
    juce::ToggleButton tests[6];
    juce::ToggleButton sweep { "Sweep a knob on both plugins" };
    juce::ComboBox steps;
    juce::TextButton run { "Run comparison" };
    juce::Rectangle<int> optionsArea, footerArea;
    juce::String estimate;
};

//==============================================================================
class RunPage : public juce::Component
{
public:
    explicit RunPage (MainComponent&);
    void paint (juce::Graphics&) override;
    void resized() override;
    void start();
    void progress (const RunJob::Progress&);
    void pluginDone (int slot, const std::vector<float>& burst, const std::vector<float>& gain1k);
    void settingDone (int);
    void finished (bool ok, const juce::String& msg);

private:
    MainComponent& main;
    LineGraph live;
    juce::TextButton stop { "Stop" }, results { "See results" };
    RunJob::Progress last;
    std::vector<juce::String> settingState;
    juce::String status = "Ready.";
    bool running = false;
    juce::Rectangle<int> listArea, sideArea, barArea;
};

//==============================================================================
class ScoreBars : public juce::Component
{
public:
    Scores s;
    void paint (juce::Graphics&) override;
};

class ResultsPage : public juce::Component
{
public:
    explicit ResultsPage (MainComponent&);
    void paint (juce::Graphics&) override;
    void resized() override;
    void refresh();
    void exportReport();
    juce::Image snapshot();

private:
    void show (int index);
    int shownIndex = -1;
    MainComponent& main;
    LineGraph eq, phase, comp, dist, dyn;
    WaterfallGraph waterfall;
    ScoreBars bars;
    juce::ComboBox setting;
    juce::TextButton exportBtn { "Export report (PNG)" };
    juce::Rectangle<int> overallArea;
    std::unique_ptr<juce::FileChooser> chooser;
};

//==============================================================================
// Plays A, B or the null difference, switching instantly with a short crossfade
class ListenSource : public juce::PositionableAudioSource
{
public:
    juce::AudioBuffer<float> buf[3];   // A, B (level matched), null
    std::atomic<int> mode { 0 };       // 0 A, 1 B, 2 null
    std::atomic<bool> loop { true };
    void prepareToPlay (int, double) override {}
    void releaseResources() override {}
    void getNextAudioBlock (const juce::AudioSourceChannelInfo&) override;
    void setNextReadPosition (juce::int64 p) override { pos = p; }
    juce::int64 getNextReadPosition() const override { return pos; }
    juce::int64 getTotalLength() const override { return buf[0].getNumSamples(); }
    bool isLooping() const override { return loop; }
    void setLooping (bool l) override { loop = l; }
private:
    std::atomic<juce::int64> pos { 0 };
    int playing = 0, fadeFrom = -1, fadePos = 0;
};

class WaveView : public juce::Component
{
public:
    std::function<void (double)> onSeek;
    std::vector<float> peaks[3];       // per pixel column, 0..1
    double playhead = 0;               // 0..1
    juce::String caption;
    void setFrom (const juce::AudioBuffer<float>* b, int columns);
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent& e) override { if (onSeek && getWidth() > 0) onSeek (juce::jlimit (0.0, 1.0, (double) e.x / getWidth())); }
    void mouseDrag (const juce::MouseEvent& e) override { mouseDown (e); }
};

class ListenPage : public juce::Component, public juce::FileDragAndDropTarget, private juce::Timer
{
public:
    explicit ListenPage (MainComponent&);
    ~ListenPage() override;
    void paint (juce::Graphics&) override;
    void resized() override;
    bool keyPressed (const juce::KeyPress&) override;
    bool isInterestedInFileDrag (const juce::StringArray&) override { return true; }
    void filesDropped (const juce::StringArray& f, int, int) override { if (! f.isEmpty()) loadFile (juce::File (f[0])); }
    void loadFile (const juce::File&);
    void shutdown();
    bool rendered() const { return hasRender; }
    std::atomic<bool> renderCancel { false };

private:
    void timerCallback() override;
    void render();
    void setMode (int);
    void blindAnswer (int guess);

    MainComponent& main;
    juce::AudioDeviceManager devices;
    juce::AudioSourcePlayer player;
    juce::AudioTransportSource transport;
    ListenSource source;
    juce::File file;
    juce::AudioBuffer<float> input;   // 48 kHz
    WaveView wave;
    juce::TextButton choose { "Choose file..." }, rerender { "Render again" };
    juce::TextButton abBtn[3];
    juce::TextButton play { "Play" };
    juce::ToggleButton loop { "Loop" }, match { "Match loudness" };
    juce::TextButton blindStart { "Start blind test" }, guessA { "X is A" }, guessB { "X is B" };
    int blindRound = -1, blindCorrect = 0, blindX = 0;
    float nullDb = 0, gainB = 1.0f;
    bool hasRender = false;
    juce::String status = "Drop a song, vocal or loop here, or choose a file.", blindText;
    juce::Rectangle<int> fileArea, abArea, nullArea, blindArea, transportArea;
    std::unique_ptr<juce::FileChooser> chooser;
    std::unique_ptr<juce::Thread> worker;
    std::shared_ptr<bool> life = std::make_shared<bool> (true);
};

//==============================================================================
class MainComponent : public juce::Component
{
public:
    MainComponent();
    ~MainComponent() override;
    void paint (juce::Graphics&) override;
    void resized() override;

    void showPage (int);
    void startRun();
    void stopRun();
    void loadPlugin (int slot, const PluginEntry&, std::function<void (juce::String error)> done = {});
    bool loadPluginSync (int slot, const juce::String& identifier, juce::String& error);
    const juce::Array<PluginEntry>& installedPlugins();
    void pluginsChanged();
    Slot& slot (int i) { return i == 0 ? session.a : session.b; }

    Session session;
    juce::AudioPluginFormatManager formats;
    std::unique_ptr<RunJob> job;
    SetupPage setup { *this };
    RunPage runPage { *this };
    ResultsPage resultsPage { *this };
    ListenPage listen { *this };

private:
    theme::LookAndFeel lnf;
    juce::Image backdrop;
    juce::TextButton tabs[4];
    juce::Array<PluginEntry> plugins; bool scanned = false;
    int page = 0;
};
} // namespace pc
