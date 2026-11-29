#include "MainComponent.h"
#include "BinaryData.h"
#include <map>
#include <cstring>

namespace pc
{
using namespace theme;
namespace
{
    const char* typeNames[] = { "Compressor", "EQ", "Saturation / Tape", "Channel strip" };
    const char* testNames[] = { "EQ curve + phase", "Harmonics", "Distortion vs level", "Compression curve", "Attack & release", "Null test" };
    const int testBits[] = { testEQ, testHarmonics, testDistortion, testCompression, testDynamics, testNull };
    juce::String fmtFreq (float v) { return v >= 1000 ? juce::String (v / 1000.0f, 0) + "k" : juce::String ((int) v); }
    juce::String segmentTitle (const juce::String& n)
    {
        if (n == "chirp") return "Latency check";
        if (n.startsWith ("sweep")) return "Log sweep at " + n.fromFirstOccurrenceOf ("_", false, false) + " dBFS";
        if (n == "steps_1k") return "Level steps -40 to 0 dBFS at 1 kHz";
        if (n == "steps_100") return "Level steps at 100 Hz";
        if (n == "steps_5k") return "Level steps at 5 kHz";
        if (n == "bursts") return "Tone bursts (attack & release)";
        if (n == "imd") return "Two-tone intermodulation";
        if (n == "pink") return "Pink noise (null test)";
        return n;
    }
    juce::String segmentFor (const juce::String& n)
    {
        if (n.startsWith ("sweep")) return "EQ curve + phase";
        if (n.startsWith ("steps")) return "Compression, harmonics, THD";
        if (n == "bursts") return "Attack & release";
        if (n == "imd") return "Distortion";
        if (n == "pink") return "Null test";
        return "Alignment";
    }
}

//==============================================================================
// Plugin picker: search box + list, shown in a call-out
class PickerList : public juce::Component, private juce::ListBoxModel
{
public:
    PickerList (const juce::Array<PluginEntry>& all, std::function<void (const PluginEntry&)> chosen) : entries (all), onChosen (std::move (chosen))
    {
        addAndMakeVisible (search); search.setTextToShowWhenEmpty ("Search plugins...", dim);
        search.setFont (font (15.0f));
        search.onTextChange = [this] { filter(); };
        search.onReturnKey = [this] { if (! shown.isEmpty()) pick (list.getSelectedRow() >= 0 ? list.getSelectedRow() : 0); };
        addAndMakeVisible (list); list.setModel (this); list.setRowHeight (30);
        filter(); setSize (440, 480);
    }
    void resized() override { auto r = getLocalBounds().reduced (6); search.setBounds (r.removeFromTop (36)); r.removeFromTop (6); list.setBounds (r); }
    void visibilityChanged() override { if (isShowing()) search.grabKeyboardFocus(); }
private:
    int getNumRows() override { return shown.size(); }
    void paintListBoxItem (int row, juce::Graphics& g, int w, int h, bool sel) override
    {
        if (! juce::isPositiveAndBelow (row, shown.size())) return;
        if (sel) { g.setColour (colB.withAlpha (0.22f)); g.fillRect (0, 0, w, h); }
        auto& e = entries.getReference (shown[row]);
        g.setColour (text); g.setFont (font (14.0f)); g.drawText (e.name, 10, 0, w - 80, h, juce::Justification::centredLeft);
        g.setColour (dim); g.setFont (font (12.0f)); g.drawText (e.format, w - 74, 0, 64, h, juce::Justification::centredRight);
    }
    void listBoxItemDoubleClicked (int row, const juce::MouseEvent&) override { pick (row); }
    void returnKeyPressed (int row) override { pick (row); }
    void pick (int row) { if (juce::isPositiveAndBelow (row, shown.size())) { auto e = entries[shown[row]]; if (auto* c = findParentComponentOfClass<juce::CallOutBox>()) c->dismiss(); onChosen (e); } }
    void filter()
    {
        shown.clear(); const auto q = search.getText().trim();
        for (int i = 0; i < entries.size(); ++i) if (q.isEmpty() || entries[i].name.containsIgnoreCase (q)) shown.add (i);
        list.updateContent(); list.repaint(); if (! shown.isEmpty()) list.selectRow (0);
    }
    juce::Array<PluginEntry> entries; juce::Array<int> shown;
    std::function<void (const PluginEntry&)> onChosen;
    juce::TextEditor search; juce::ListBox list;
};

//==============================================================================
SetupPage::SetupPage (MainComponent& m) : main (m)
{
    for (int s = 0; s < 2; ++s)
    {
        auto& c = cards[s];
        const auto acc = s == 0 ? colA : colB;
        styleButton (c.choose, "glass"); styleButton (c.open, "outline", acc);
        addAndMakeVisible (c.choose); addAndMakeVisible (c.open); addChildComponent (c.sweepParam);
        c.choose.onClick = [this, s] { chooseFor (s); };
        c.open.onClick = [this, s]
        {
            auto& sl = main.slot (s);
            if (! sl.loaded()) return;
            if (sl.window != nullptr) { sl.window->toFront (true); return; }
            sl.window = std::make_unique<PluginWindow> (*sl.plugin, juce::String (s == 0 ? "A - " : "B - ") + sl.plugin->getName(), s == 0 ? colA : colB,
                                                        [this, s] { juce::MessageManager::callAsync ([this, s] { main.slot (s).closeWindow(); }); });
        };
        c.sweepParam.onChange = [this, s] { main.slot (s).sweepParam = cards[s].sweepParam.getSelectedId() - 1; };
    }
    for (int i = 0; i < 4; ++i)
    {
        auto& b = typeChips[i]; b.setButtonText (typeNames[i]); styleButton (b, "chip", text, 13.0f);
        b.setClickingTogglesState (true); b.setRadioGroupId (101);
        b.onClick = [this, i]
        {
            main.session.type = (PluginType) i;
            // sensible test defaults per plugin type
            const int defaults[] = { 63, testEQ | testHarmonics | testDistortion | testNull, testEQ | testHarmonics | testDistortion | testCompression | testNull, 63 };
            main.session.tests = defaults[i];
            refresh();
        };
        addAndMakeVisible (b);
    }
    typeChips[0].setToggleState (true, juce::dontSendNotification);
    for (int i = 0; i < 6; ++i)
    {
        tests[i].setButtonText (testNames[i]); addAndMakeVisible (tests[i]);
        tests[i].onClick = [this, i] { auto& t = main.session.tests; t = tests[i].getToggleState() ? (t | testBits[i]) : (t & ~testBits[i]); updateEstimate(); repaint(); };
    }
    addAndMakeVisible (sweep);
    sweep.onClick = [this] { main.session.sweep = sweep.getToggleState(); refresh(); };
    for (int n : { 3, 5, 7, 9 }) steps.addItem (juce::String (n) + " settings", n);
    steps.setSelectedId (5, juce::dontSendNotification);
    steps.onChange = [this] { main.session.sweepSteps = steps.getSelectedId(); updateEstimate(); repaint(); };
    addAndMakeVisible (steps);
    styleButton (run, "primary", colA, 16.0f);
    run.onClick = [this] { main.startRun(); };
    addAndMakeVisible (run);
    refresh();
    startTimerHz (4);
}

void SetupPage::chooseFor (int s)
{
    auto& list = main.installedPlugins();
    auto picker = std::make_unique<PickerList> (list, [this, s] (const PluginEntry& e)
    {
        main.loadPlugin (s, e, [this] (juce::String err)
        {
            if (err.isNotEmpty()) juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::WarningIcon, "Could not load the plugin", err);
            refresh();
        });
        refresh();
    });
    juce::CallOutBox::launchAsynchronously (std::move (picker), cards[s].choose.getScreenBounds(), nullptr);
}

void SetupPage::refresh()
{
    for (int s = 0; s < 2; ++s)
    {
        auto& c = cards[s]; auto& sl = main.slot (s);
        c.open.setEnabled (sl.loaded());
        c.sweepParam.setVisible (main.session.sweep && sl.loaded());
        c.sweepParam.clear (juce::dontSendNotification);
        if (sl.loaded())
        {
            auto& ps = sl.plugin->getParameters();
            for (int i = 0; i < ps.size(); ++i) { auto n = ps[i]->getName (40); if (n.isNotEmpty()) c.sweepParam.addItem (n, i + 1); }
            if (sl.sweepParam < 0 && ps.size() > 0)
            {
                // try to match the other plugin's knob by name, else common compressor / EQ names
                juce::String want;
                auto& other = main.slot (1 - s);
                if (other.loaded() && juce::isPositiveAndBelow (other.sweepParam, other.plugin->getParameters().size()))
                    want = other.plugin->getParameters()[other.sweepParam]->getName (40);
                for (auto key : { want, juce::String ("Peak"), juce::String ("Threshold"), juce::String ("Gain"), juce::String ("Drive"), juce::String ("Input") })
                {
                    if (key.isEmpty()) continue;
                    for (int i = 0; i < ps.size() && sl.sweepParam < 0; ++i)
                        if (ps[i]->getName (40).containsIgnoreCase (key.substring (0, 4))) sl.sweepParam = i;
                    if (sl.sweepParam >= 0) break;
                }
                if (sl.sweepParam < 0) sl.sweepParam = 0;
            }
            c.sweepParam.setSelectedId (sl.sweepParam + 1, juce::dontSendNotification);
        }
    }
    for (int i = 0; i < 4; ++i) typeChips[i].setToggleState ((int) main.session.type == i, juce::dontSendNotification);
    for (int i = 0; i < 6; ++i) tests[i].setToggleState ((main.session.tests & testBits[i]) != 0, juce::dontSendNotification);
    sweep.setToggleState (main.session.sweep, juce::dontSendNotification);
    steps.setVisible (main.session.sweep);
    run.setEnabled (main.session.a.loaded() && main.session.b.loaded() && main.session.tests != 0);
    updateEstimate();
    resized(); repaint();
}

void SetupPage::updateEstimate()
{
    static std::map<int, double> cache;
    const int t = main.session.effectiveTests();
    if (cache.find (t) == cache.end()) cache[t] = TestSignal::build (t).seconds();
    const double secs = cache[t];
    const int n = main.session.sweep ? main.session.sweepSteps : 1;
    estimate = juce::String ((int) std::round (secs)) + " s of test audio per plugin" + (n > 1 ? "  -  " + juce::String (n) + " settings" : juce::String());
}

void SetupPage::timerCallback() { repaint (cards[0].bounds.getUnion (cards[1].bounds)); }

void SetupPage::layoutCard (Card& c, juce::Rectangle<int> r)
{
    c.bounds = r;
    auto in = r.reduced (20, 18);
    in.removeFromTop (98);
    auto row = in.removeFromTop (44);
    c.choose.setBounds (row.removeFromLeft (170)); row.removeFromLeft (10);
    c.open.setBounds (row.removeFromLeft (190));
    in.removeFromTop (14);
    auto sweepRow = in.removeFromBottom (36);
    c.sweepParam.setBounds (sweepRow.withTrimmedLeft (120));
}

void SetupPage::resized()
{
    auto r = getLocalBounds().reduced (24, 20);
    footerArea = r.removeFromBottom (72);
    auto top = r.removeFromTop (juce::jmax (300, (int) (r.getHeight() * 0.56f)));
    const int w = (top.getWidth() - 20) / 2;
    layoutCard (cards[0], top.removeFromLeft (w)); top.removeFromLeft (20); layoutCard (cards[1], top);
    r.removeFromTop (20);
    optionsArea = r;
    auto o = r.reduced (20, 16);
    auto left = o.removeFromLeft (300);
    left.removeFromTop (26);
    auto chips = left;
    int x = chips.getX(), y = chips.getY();
    for (auto& b : typeChips)
    {
        const int bw = juce::GlyphArrangement::getStringWidthInt (font (13.0f), b.getButtonText()) + 30;
        if (x + bw > chips.getRight()) { x = chips.getX(); y += 44; }
        b.setBounds (x, y, bw, 36); x += bw + 8;
    }
    o.removeFromLeft (24);
    o.removeFromTop (26);
    const int cw = o.getWidth() / 3;
    for (int i = 0; i < 6; ++i) tests[i].setBounds (o.getX() + (i % 3) * cw, o.getY() + (i / 3) * 34, cw - 10, 30);
    auto f = footerArea;
    run.setBounds (f.removeFromRight (240).withSizeKeepingCentre (240, 52));
    sweep.setBounds (f.removeFromLeft (250).withSizeKeepingCentre (250, 32));
    steps.setBounds (f.removeFromLeft (140).withSizeKeepingCentre (140, 34));
}

void SetupPage::paintCard (juce::Graphics& g, const Card& c, const Slot& sl, juce::Colour acc, const juce::String& role)
{
    auto r = c.bounds.toFloat();
    glass (g, r);
    g.setColour (acc); g.fillRoundedRectangle (r.withHeight (3.0f).reduced (6.0f, 0), 1.5f);
    auto in = c.bounds.reduced (20, 18);
    auto head = in.removeFromTop (44);
    auto badge = head.removeFromLeft (30).withSizeKeepingCentre (30, 30).toFloat();
    g.setColour (acc); g.fillEllipse (badge);
    g.setColour (ink); g.setFont (font (15.0f, true)); g.drawText (sl.role, badge, juce::Justification::centred);
    head.removeFromLeft (12);
    caps (g, role, head.removeFromTop (16));
    g.setColour (text); g.setFont (font (19.0f, true));
    g.drawText (sl.loaded() ? sl.plugin->getName() : (sl.desc.name.isNotEmpty() ? "Loading " + sl.desc.name + "..." : juce::String ("No plugin chosen")), head, juce::Justification::centredLeft);
    g.setColour (dim); g.setFont (font (13.0f));
    juce::String info = sl.loaded() ? sl.desc.pluginFormatName + "  -  " + sl.desc.manufacturerName + "  -  latency " + juce::String (sl.plugin->getLatencySamples()) + " samples"
                                    : "Click \"Choose plugin...\" to pick any AU or VST3 on this Mac.";
    g.drawText (info, in.removeFromTop (22), juce::Justification::centredLeft);
    in.removeFromTop (76);
    auto sweepRow = in.removeFromBottom (36); in.removeFromBottom (10);
    if (main.session.sweep && sl.loaded()) { g.setColour (dim); g.setFont (font (13.0f)); g.drawText ("Knob to sweep", sweepRow.removeFromLeft (120), juce::Justification::centredLeft); }
    if (! sl.loaded() || in.getHeight() < 30) return;
    g.setColour (juce::Colour (0x8c04080c)); g.fillRoundedRectangle (in.toFloat(), 8.0f);
    auto ps = in.reduced (14, 8);
    auto& params = sl.plugin->getParameters();
    const int rows = juce::jmin (params.size(), ps.getHeight() / 22);
    for (int i = 0, shown = 0; i < params.size() && shown < rows; ++i)
    {
        auto* p = params[i]; auto n = p->getName (30); if (n.isEmpty()) continue;
        auto line = ps.removeFromTop (22); ++shown;
        g.setColour (dim); g.setFont (font (13.0f)); g.drawText (n, line, juce::Justification::centredLeft);
        g.setColour (i == sl.sweepParam && main.session.sweep ? acc : text); g.setFont (mono (13.0f));
        g.drawText (p->getCurrentValueAsText() + " " + p->getLabel(), line, juce::Justification::centredRight);
    }
}

void SetupPage::paint (juce::Graphics& g)
{
    paintCard (g, cards[0], main.session.a, colA, "Reference");
    paintCard (g, cards[1], main.session.b, colB, "Your plugin");
    glass (g, optionsArea.toFloat());
    auto o = optionsArea.reduced (20, 16);
    auto capsRow = o.removeFromTop (20);
    caps (g, "Plugin type", capsRow.removeFromLeft (300));
    capsRow.removeFromLeft (24); o.removeFromLeft (324);
    caps (g, "Tests to run", capsRow);
    g.setColour (dim); g.setFont (font (13.0f));
    g.drawFittedText ("Set both plugins the same in their windows, or tick \"Sweep a knob\" to test several settings automatically (the app turns the knob, renders and measures).",
                      o.withTrimmedTop (82).removeFromTop (40), juce::Justification::topLeft, 2);
    g.setColour (dim); g.setFont (font (13.0f));
    auto f = footerArea; f.removeFromLeft (main.session.sweep ? 410 : 260); f.removeFromRight (260);
    g.drawText (estimate, f, juce::Justification::centredLeft);
}

//==============================================================================
RunPage::RunPage (MainComponent& m) : main (m)
{
    live.title = "Live"; live.subtitle = "gain over time, A vs B";
    live.xMin = 0; live.xMax = 29.3f; live.minYSpan = 6.0f;
    live.xLabel = [] (float v) { return juce::String ((int) v) + " s"; };
    live.emptyText = "Graphs appear as each plugin finishes";
    addAndMakeVisible (live);
    styleButton (stop, "glass"); styleButton (results, "primary", colB);
    stop.onClick = [this] { main.stopRun(); };
    results.onClick = [this] { main.showPage (2); };
    addAndMakeVisible (stop); addAndMakeVisible (results);
    results.setEnabled (false); stop.setEnabled (false);
}

void RunPage::start()
{
    running = true; status = "Starting..."; last = {};
    const int n = main.session.sweep ? main.session.sweepSteps : 1;
    settingState.assign ((size_t) n, "waiting");
    live.setSeries ({});
    results.setEnabled (false); stop.setEnabled (true);
    repaint();
}

void RunPage::progress (const RunJob::Progress& p)
{
    last = p;
    status = p.stage + (p.settings > 1 ? "  -  setting " + juce::String (p.setting + 1) + " of " + juce::String (p.settings) : juce::String());
    if (juce::isPositiveAndBelow (p.setting, (int) settingState.size())) settingState[(size_t) p.setting] = "running";
    repaint();
}

void RunPage::pluginDone (int s, const std::vector<float>& burst, const std::vector<float>& gain1k)
{
    auto series = live.series;
    if (s == 0) series.clear();
    LineGraph::Series ls; ls.colour = s == 0 ? colA : colB; ls.dashed = s == 1; ls.width = s == 0 ? 2.5f : 2.0f;
    if (! burst.empty())
    {
        live.subtitle = "gain over time (tone bursts), A vs B"; live.xMin = 0; live.xMax = (float) burst.size() * 0.005f;
        live.xLabel = [] (float v) { return juce::String ((int) v) + " s"; };
        for (size_t i = 0; i < burst.size(); ++i) ls.x.push_back ((float) i * 0.005f);
        ls.y = burst;
    }
    else if (! gain1k.empty())
    {
        live.subtitle = "gain vs input level, 1 kHz"; live.xMin = -40; live.xMax = 0;
        live.xLabel = [] (float v) { return juce::String ((int) v); };
        for (size_t i = 0; i < gain1k.size(); ++i) ls.x.push_back (TestSignal::stepLevelDb ((int) i));
        ls.y = gain1k;
    }
    series.push_back (ls);
    live.setSeries (series);
}

void RunPage::settingDone (int i) { if (juce::isPositiveAndBelow (i, (int) settingState.size())) settingState[(size_t) i] = "done"; results.setEnabled (true); repaint(); }

void RunPage::finished (bool ok, const juce::String& msg)
{
    running = false; stop.setEnabled (false);
    status = ok ? "Done." : msg;
    if (! ok) for (auto& s : settingState) if (s != "done") s = "stopped";
    last.fraction = ok ? 1.0f : last.fraction;
    repaint();
}

void RunPage::resized()
{
    auto r = getLocalBounds().reduced (24, 24);
    sideArea = r.removeFromRight (320); r.removeFromRight (24);
    auto head = r.removeFromTop (70);
    barArea = r.removeFromTop (12); r.removeFromTop (20);
    listArea = r.removeFromTop (220); r.removeFromTop (18);
    live.setBounds (r);
    juce::ignoreUnused (head);
    auto s = sideArea; auto bt = s.removeFromBottom (48);
    stop.setBounds (bt.removeFromLeft (bt.getWidth() / 2 - 5)); bt.removeFromLeft (10); results.setBounds (bt);
}

void RunPage::paint (juce::Graphics& g)
{
    auto r = getLocalBounds().reduced (24, 24); r.removeFromRight (344);
    g.setColour (text); g.setFont (font (26.0f, true));
    g.drawText (running ? "Running the tests..." : (main.session.results.empty() ? "Ready to run" : "Tests finished"), r.removeFromTop (36), juce::Justification::centredLeft);
    g.setColour (dim); g.setFont (font (14.0f));
    g.drawText (status + "  -  rendered offline, faster than real time", r.removeFromTop (26), juce::Justification::centredLeft);

    auto bar = barArea.toFloat();
    g.setColour (juce::Colour (0xff24303c)); g.fillRoundedRectangle (bar, 6.0f);
    g.setGradientFill (juce::ColourGradient (colA, bar.getX(), 0, colB, bar.getRight(), 0, false));
    g.fillRoundedRectangle (bar.withWidth (bar.getWidth() * juce::jlimit (0.0f, 1.0f, last.fraction)), 6.0f);

    // checklist of test segments
    glass (g, listArea.toFloat());
    auto l = listArea.reduced (20, 12);
    const auto& segs = main.session.signal.segments;
    const int rowH = juce::jmin (24, segs.empty() ? 24 : l.getHeight() / (int) segs.size());
    for (auto& sg : segs)
    {
        auto row = l.removeFromTop (rowH);
        const bool done = ! running && ! main.session.results.empty() ? true : last.samplePos > sg.start + sg.length;
        const bool now = running && last.samplePos >= sg.start && last.samplePos <= sg.start + sg.length;
        auto icon = row.removeFromLeft (26).withSizeKeepingCentre (16, 16).toFloat();
        if (done) { juce::Path p; p.startNewSubPath (icon.getX() + 2, icon.getCentreY()); p.lineTo (icon.getX() + 6, icon.getBottom() - 3); p.lineTo (icon.getRight() - 1, icon.getY() + 3); g.setColour (colB); g.strokePath (p, juce::PathStrokeType (2.2f)); }
        else { g.setColour (now ? colA : faint); g.drawEllipse (icon.reduced (1.5f), 1.6f); }
        g.setColour (now ? juce::Colours::white : done ? text : faint); g.setFont (font (14.0f, now));
        g.drawText (segmentTitle (sg.name), row.withTrimmedRight (220), juce::Justification::centredLeft);
        g.setColour (now ? colA : dim); g.setFont (font (13.0f));
        g.drawText (now ? "now" : segmentFor (sg.name), row, juce::Justification::centredRight);
    }

    // settings list
    auto s = sideArea.withTrimmedBottom (62);
    glass (g, s.toFloat());
    auto in = s.reduced (20, 16);
    caps (g, "Settings", in.removeFromTop (20)); in.removeFromTop (6);
    for (size_t i = 0; i < settingState.size(); ++i)
    {
        auto row = in.removeFromTop (26);
        const auto& st = settingState[i];
        juce::String label = i < main.session.results.size() ? main.session.results[i].label : (settingState.size() > 1 ? "Setting " + juce::String ((int) i + 1) : juce::String ("Current settings"));
        g.setColour (st == "waiting" ? faint : st == "running" ? colA : text); g.setFont (mono (13.0f));
        g.drawText (label, row.withTrimmedRight (70), juce::Justification::centredLeft);
        g.setColour (st == "done" ? colB : st == "running" ? colA : faint);
        g.drawText (st, row, juce::Justification::centredRight);
    }
    in.removeFromTop (16);
    g.setColour (dim); g.setFont (font (13.0f));
    g.drawFittedText ("Both plugins get exactly the same test audio. You don't need Logic or FL, and nothing needs bouncing.", in.removeFromTop (60), juce::Justification::topLeft, 3);
}

//==============================================================================
void ScoreBars::paint (juce::Graphics& g)
{
    auto r = getLocalBounds().toFloat();
    glass (g, r);
    auto in = getLocalBounds().reduced (18, 14);
    struct Row { const char* n; float v; };
    const Row rows[] = { { "EQ curve", s.eq }, { "Compression curve", s.compression }, { "Attack & release", s.dynamics },
                         { "Distortion", s.distortion }, { "Harmonics", s.harmonics }, { "Null test", s.null } };
    const int h = in.getHeight() / 6;
    for (auto& row : rows)
    {
        auto line = in.removeFromTop (h);
        auto top = line.removeFromTop (18);
        g.setColour (row.v < 0 ? faint : text); g.setFont (font (13.0f)); g.drawText (row.n, top, juce::Justification::centredLeft);
        g.setFont (mono (13.0f));
        juce::String v = row.v < 0 ? juce::String ("-") : juce::String ((int) std::round (row.v)) + "%";
        if (juce::String (row.n) == "Null test" && row.v >= 0) v = juce::String (s.nullDb, 1) + " dB";
        g.drawText (v, top, juce::Justification::centredRight);
        auto bar = line.removeFromTop (8).withTrimmedTop (2).toFloat();
        g.setColour (juce::Colour (0xff24303c)); g.fillRoundedRectangle (bar, 3.0f);
        if (row.v >= 0) { g.setColour (scoreColour (row.v)); g.fillRoundedRectangle (bar.withWidth (bar.getWidth() * row.v / 100.0f), 3.0f); }
    }
}

ResultsPage::ResultsPage (MainComponent& m) : main (m)
{
    eq.title = "EQ curve"; eq.subtitle = "dB vs frequency"; eq.logX = true; eq.xMin = 20; eq.xMax = 20000; eq.xLabel = fmtFreq;
    phase.title = "Phase"; phase.subtitle = "degrees, relative to 1 kHz"; phase.logX = true; phase.xMin = 20; phase.xMax = 20000; phase.xLabel = fmtFreq; phase.minYSpan = 30;
    comp.title = "Compression curve"; comp.subtitle = "output vs input (dBFS)"; comp.xMin = -40; comp.xMax = 0; comp.minYSpan = 20;
    comp.xLabel = [] (float v) { return juce::String ((int) v); };
    dist.title = "Distortion vs level"; dist.subtitle = "THD %, 1 kHz"; dist.logY = true; dist.xMin = -40; dist.xMax = 0;
    dist.xLabel = [] (float v) { return juce::String ((int) v); };
    dist.yLabel = [] (float v) { return v >= 1 ? juce::String (v, 0) + "%" : juce::String (v, v >= 0.1f ? 1 : v >= 0.01f ? 2 : 3) + "%"; };
    dyn.title = "Attack & release"; dyn.subtitle = "gain over time, tone bursts"; dyn.xMin = 0; dyn.xMax = 29.3f;
    dyn.xLabel = [] (float v) { return juce::String ((int) v) + " s"; };
    for (auto* c : std::initializer_list<juce::Component*> { &eq, &phase, &waterfall, &comp, &dist, &dyn, &bars, &setting, &exportBtn }) addAndMakeVisible (c);
    setting.onChange = [this] { show (setting.getSelectedItemIndex()); };
    styleButton (exportBtn, "primary", colA);
    exportBtn.onClick = [this] { exportReport(); };
}

void ResultsPage::refresh()
{
    setting.clear (juce::dontSendNotification);
    for (size_t i = 0; i < main.session.results.size(); ++i) setting.addItem (main.session.results[i].label, (int) i + 1);
    const int idx = (int) main.session.results.size() - 1;
    const int want = juce::isPositiveAndBelow (shownIndex, idx + 1) ? shownIndex : idx;
    if (want >= 0) setting.setSelectedItemIndex (want, juce::dontSendNotification);
    show (want);
    exportBtn.setEnabled (idx >= 0);
}

void ResultsPage::show (int i)
{
    shownIndex = i;
    if (! juce::isPositiveAndBelow (i, (int) main.session.results.size()))
    {
        for (auto* g : { &eq, &phase, &comp, &dist, &dyn }) g->setSeries ({});
        waterfall.a.clear(); waterfall.b.clear(); bars.s = {}; repaint(); return;
    }
    auto& r = main.session.results[(size_t) i];
    using S = LineGraph::Series;
    auto pair = [] (std::vector<float> x, const std::vector<float>& ya, const std::vector<float>& yb)
    { return std::vector<S> { S { x, ya, colA, false, 2.5f }, S { x, yb, colB, true, 2.0f } }; };
    if (r.a.hasEQ && r.b.hasEQ)
    {
        auto s = pair (r.a.freq, r.a.magLow, r.b.magLow);
        if (main.session.type != PluginType::compressor)   // the hot sweep shows level-dependent EQ (saturation); a compressor would just show its gain reduction
        { s.push_back ({ r.a.freq, r.a.magHot, colA, false, 1.2f, 0.45f }); s.push_back ({ r.b.freq, r.b.magHot, colB, true, 1.2f, 0.45f }); }
        eq.subtitle = main.session.type != PluginType::compressor ? "dB vs frequency (thin = hot -10 dBFS sweep)" : "dB vs frequency, -30 dBFS sweep";
        eq.setSeries (s); phase.setSeries (pair (r.a.freq, r.a.phaseLow, r.b.phaseLow));
    }
    else { eq.setSeries ({}); phase.setSeries ({}); }
    if (r.a.hasSteps && r.b.hasSteps)
    {
        auto out = [] (const Analysis& a, const std::vector<float>& g) { std::vector<float> v; for (size_t k = 0; k < g.size(); ++k) v.push_back (a.levels[k] + g[k]); return v; };
        auto s = pair (r.a.levels, out (r.a, r.a.gain1k), out (r.b, r.b.gain1k));
        S unity { { -40.0f, 0.0f }, { -40.0f, 0.0f }, faint, true, 1.0f, 0.6f };
        s.insert (s.begin(), unity);
        comp.setSeries (s);
        dist.setSeries (pair (r.a.levels, r.a.thd1k, r.b.thd1k));
        waterfall.a = r.a.harm1k; waterfall.b = r.b.harm1k; waterfall.levels = r.a.levels;
    }
    else { comp.setSeries ({}); dist.setSeries ({}); waterfall.a.clear(); waterfall.b.clear(); }
    if (r.a.hasBursts && r.b.hasBursts)
    {
        std::vector<float> t; for (size_t k = 0; k < r.a.burstGain.size(); ++k) t.push_back ((float) k * 0.005f);
        dyn.xMax = t.empty() ? 1.0f : t.back();
        dyn.setSeries (pair (t, r.a.burstGain, r.b.burstGain));
    }
    else dyn.setSeries ({});
    bars.s = r.scores;
    waterfall.repaint(); bars.repaint(); repaint();
}

void ResultsPage::resized()
{
    auto r = getLocalBounds().reduced (24, 18);
    auto left = r.removeFromLeft (280); r.removeFromLeft (18);
    overallArea = left.removeFromTop (170); left.removeFromTop (14);
    auto bottom = left.removeFromBottom (112);
    bars.setBounds (left);
    bottom.removeFromTop (8);
    auto lab = bottom.removeFromTop (18); juce::ignoreUnused (lab);
    setting.setBounds (bottom.removeFromTop (38)); bottom.removeFromTop (10);
    exportBtn.setBounds (bottom.removeFromTop (44));
    const int gw = (r.getWidth() - 14) / 2, gh = (r.getHeight() - 28) / 3;
    juce::Component* gs[] = { &eq, &phase, &comp, &waterfall, &dist, &dyn };
    for (int i = 0; i < 6; ++i) gs[i]->setBounds (r.getX() + (i % 2) * (gw + 14), r.getY() + (i / 2) * (gh + 14), gw, gh);
}

void ResultsPage::paint (juce::Graphics& g)
{
    glass (g, overallArea.toFloat());
    auto in = overallArea.reduced (18, 14);
    const bool has = juce::isPositiveAndBelow (setting.getSelectedItemIndex(), (int) main.session.results.size());
    caps (g, "Overall match", in.removeFromTop (18));
    if (! has)
    {
        g.setColour (dim); g.setFont (font (14.0f));
        g.drawFittedText ("Run a comparison to see results.", in, juce::Justification::centredLeft, 2);
        return;
    }
    auto& sc = main.session.results[(size_t) setting.getSelectedItemIndex()].scores;
    g.setColour (scoreColour (sc.overall)); g.setFont (font (58.0f, true));
    g.drawText (juce::String ((int) std::round (sc.overall)) + "%", in.removeFromTop (66), juce::Justification::centredLeft);
    g.setColour (juce::Colour (0xffb5b8be)); g.setFont (font (13.0f));
    juce::String txt = sc.summary;
    if (main.session.results.size() > 1)
    {
        float avg = 0; for (auto& r : main.session.results) avg += r.scores.overall;
        txt << "  Average over " << (int) main.session.results.size() << " settings: " << (int) std::round (avg / main.session.results.size()) << "%.";
    }
    g.drawFittedText (txt, in, juce::Justification::topLeft, 4);
    g.setColour (dim); g.setFont (font (12.0f));
    g.drawText ("Showing setting", setting.getBounds().translated (0, -20).withHeight (18), juce::Justification::centredLeft);
}

juce::Image ResultsPage::snapshot()
{
    juce::Image img (juce::Image::ARGB, getWidth() * 2, getHeight() * 2 + 120, true);
    juce::Graphics g (img);
    g.addTransform (juce::AffineTransform::scale (2.0f));
    g.fillAll (juce::Colour (0xff0b0f15));
    g.setColour (text); g.setFont (font (20.0f, true));
    g.drawText ("Plugin Compare report", 24, 14, 400, 28, juce::Justification::centredLeft);
    g.setFont (font (14.0f));
    const auto an = main.session.a.loaded() ? main.session.a.plugin->getName() : juce::String ("A"), bn = main.session.b.loaded() ? main.session.b.plugin->getName() : juce::String ("B");
    g.setColour (colA); g.drawText ("A  " + an, 440, 14, 300, 28, juce::Justification::centredLeft);
    g.setColour (colB); g.drawText ("B  " + bn, 760, 14, 300, 28, juce::Justification::centredLeft);
    g.setColour (dim); g.drawText (juce::Time::getCurrentTime().toString (true, true, false), getWidth() - 260, 14, 236, 28, juce::Justification::centredRight);
    g.addTransform (juce::AffineTransform::translation (0, 60));
    paintEntireComponent (g, true);
    return img;
}

void ResultsPage::exportReport()
{
    chooser = std::make_unique<juce::FileChooser> ("Save report", juce::File::getSpecialLocation (juce::File::userDesktopDirectory).getChildFile ("Plugin Compare report.png"), "*.png");
    chooser->launchAsync (juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::canSelectFiles | juce::FileBrowserComponent::warnAboutOverwriting,
        [this] (const juce::FileChooser& fc)
        {
            auto f = fc.getResult(); if (f == juce::File()) return;
            f = f.withFileExtension ("png"); f.deleteFile();
            juce::FileOutputStream os (f);
            if (os.openedOk()) juce::PNGImageFormat().writeImageToStream (snapshot(), os);
        });
}

//==============================================================================
void ListenSource::getNextAudioBlock (const juce::AudioSourceChannelInfo& info)
{
    info.clearActiveBufferRegion();
    const int len = buf[0].getNumSamples();
    if (len == 0) return;
    const int want = mode.load();
    if (want != playing) { fadeFrom = playing; playing = want; fadePos = 0; }
    juce::int64 p = pos.load();
    constexpr int fadeLen = 480;
    for (int i = 0; i < info.numSamples; ++i)
    {
        if (p >= len) { if (loop) p = 0; else break; }
        float g = 1.0f;
        if (fadeFrom >= 0) { g = (float) fadePos / fadeLen; if (++fadePos >= fadeLen) fadeFrom = -1; }
        for (int c = 0; c < info.buffer->getNumChannels(); ++c)
        {
            const int sc = juce::jmin (c, buf[playing].getNumChannels() - 1);
            float v = buf[playing].getSample (sc, (int) p) * g;
            if (fadeFrom >= 0 && g < 1.0f) v += buf[fadeFrom].getSample (juce::jmin (c, buf[fadeFrom].getNumChannels() - 1), (int) p) * (1.0f - g);
            info.buffer->setSample (c, info.startSample + i, v);
        }
        ++p;
    }
    pos = p;
}

void WaveView::setFrom (const juce::AudioBuffer<float>* b, int columns)
{
    float scale = 1e-6f;
    for (int k = 0; k < 3; ++k)
    {
        peaks[k].assign ((size_t) juce::jmax (1, columns), 0.0f);
        const int n = b[k].getNumSamples(); if (n == 0) continue;
        for (int c = 0; c < columns; ++c)
        {
            const int s0 = (int) ((juce::int64) n * c / columns), s1 = (int) ((juce::int64) n * (c + 1) / columns);
            float m = 0; for (int ch = 0; ch < b[k].getNumChannels(); ++ch) m = juce::jmax (m, b[k].getMagnitude (ch, s0, juce::jmax (1, s1 - s0)));
            peaks[k][(size_t) c] = m;
        }
        if (k < 2) for (auto v : peaks[k]) scale = juce::jmax (scale, v);
    }
    for (auto& p : peaks) for (auto& v : p) v /= scale;        // null drawn on the same scale as A and B
    repaint();
}

void WaveView::paint (juce::Graphics& g)
{
    glass (g, getLocalBounds().toFloat());
    auto in = getLocalBounds().reduced (16, 12);
    auto head = in.removeFromTop (22);
    g.setColour (text); g.setFont (font (14.0f, true)); g.drawText ("Waveforms", head, juce::Justification::centredLeft);
    g.setColour (dim); g.setFont (font (13.0f)); g.drawText (caption, head.withTrimmedLeft (90), juce::Justification::centredLeft);
    const juce::Colour cols[3] = { colA, colB, colNull };
    const char* names[3] = { "A", "B", "Null" };
    const int h = in.getHeight() / 3;
    for (int k = 0; k < 3; ++k)
    {
        auto row = in.removeFromTop (h).reduced (0, 4).toFloat();
        g.setColour (faint); g.setFont (font (11.0f)); g.drawText (names[k], row.removeFromLeft (36), juce::Justification::centredLeft);
        g.setColour (grid); g.drawHorizontalLine ((int) row.getCentreY(), row.getX(), row.getRight());
        if (peaks[k].empty()) continue;
        juce::Path p;
        const float w = row.getWidth() / (float) peaks[k].size();
        for (size_t c = 0; c < peaks[k].size(); ++c)
        {
            const float a = juce::jmin (1.0f, peaks[k][c]) * row.getHeight() * 0.48f;
            p.addRectangle (row.getX() + (float) c * w, row.getCentreY() - a, juce::jmax (1.0f, w * 0.8f), a * 2.0f + 0.5f);
        }
        g.setColour (cols[k].withAlpha (0.85f)); g.fillPath (p);
    }
    auto area = getLocalBounds().reduced (16, 12).withTrimmedTop (22).withTrimmedLeft (36);
    const float x = (float) area.getX() + (float) playhead * (float) area.getWidth();
    g.setColour (text); g.fillRect (x - 1.0f, (float) area.getY(), 2.0f, (float) area.getHeight());
}

ListenPage::ListenPage (MainComponent& m) : main (m)
{
    setWantsKeyboardFocus (true);
    for (auto* b : { &choose, &rerender, &play, &blindStart, &guessA, &guessB }) { addAndMakeVisible (b); styleButton (*b, "glass"); }
    styleButton (guessA, "outline", colA); styleButton (guessB, "outline", colB);
    guessA.setVisible (false); guessB.setVisible (false);
    const char* abNames[3] = { "A", "B", "Null" };
    const juce::Colour abCols[3] = { colA, colB, colNull };
    for (int i = 0; i < 3; ++i)
    {
        abBtn[i].setButtonText (abNames[i]); styleButton (abBtn[i], "ab", abCols[i], i == 2 ? 16.0f : 24.0f);
        abBtn[i].setClickingTogglesState (true); abBtn[i].setRadioGroupId (202);
        abBtn[i].onClick = [this, i] { if (abBtn[i].getToggleState()) setMode (i); };
        addAndMakeVisible (abBtn[i]);
    }
    abBtn[0].setToggleState (true, juce::dontSendNotification);
    addAndMakeVisible (loop); addAndMakeVisible (match);
    loop.setToggleState (true, juce::dontSendNotification); match.setToggleState (true, juce::dontSendNotification);
    loop.onClick = [this] { source.setLooping (loop.getToggleState()); };
    match.onClick = [this] { render(); };
    addAndMakeVisible (wave);
    wave.onSeek = [this] (double t) { transport.setPosition (t * transport.getLengthInSeconds()); };
    choose.onClick = [this]
    {
        chooser = std::make_unique<juce::FileChooser> ("Choose audio", juce::File::getSpecialLocation (juce::File::userMusicDirectory), "*.wav;*.aif;*.aiff;*.mp3;*.m4a;*.flac");
        chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles, [this] (const juce::FileChooser& fc) { if (fc.getResult().existsAsFile()) loadFile (fc.getResult()); });
    };
    rerender.onClick = [this] { render(); };
    play.onClick = [this] { if (! hasRender) return; if (transport.isPlaying()) transport.stop(); else transport.start(); };
    blindStart.onClick = [this]
    {
        if (! hasRender) return;
        blindRound = 0; blindCorrect = 0; blindX = juce::Random::getSystemRandom().nextInt (2);
        for (auto& b : abBtn) b.setEnabled (false);
        source.mode = blindX; if (! transport.isPlaying()) transport.start();
        guessA.setVisible (true); guessB.setVisible (true); blindStart.setVisible (false);
        blindText = "Round 1 of 10: listen to X, then guess."; repaint();
    };
    guessA.onClick = [this] { blindAnswer (0); };
    guessB.onClick = [this] { blindAnswer (1); };

    devices.initialiseWithDefaultDevices (0, 2);
    transport.setSource (&source, 0, nullptr, TestSignal::fs, 2);
    player.setSource (&transport);
    devices.addAudioCallback (&player);
    startTimerHz (30);
}

ListenPage::~ListenPage() { shutdown(); }

void ListenPage::shutdown()
{
    life.reset();
    renderCancel = true;
    if (worker != nullptr) { worker->stopThread (30000); worker = nullptr; }
    transport.stop();
    devices.removeAudioCallback (&player);
    player.setSource (nullptr);
    transport.setSource (nullptr);
}

void ListenPage::blindAnswer (int guess)
{
    if (guess == blindX) ++blindCorrect;
    ++blindRound;
    if (blindRound >= 10)
    {
        const juce::String verdict = blindCorrect >= 9 ? "You can clearly hear a difference." : blindCorrect >= 7 ? "You can probably hear a small difference."
                                                                                                   : "That's close to guessing: you can't really tell them apart.";
        blindText = "You got " + juce::String (blindCorrect) + " / 10 right. " + verdict;
        guessA.setVisible (false); guessB.setVisible (false); blindStart.setVisible (true); blindStart.setButtonText ("Start again");
        for (auto& b : abBtn) b.setEnabled (true);
        setMode (0); abBtn[0].setToggleState (true, juce::dontSendNotification);
        blindRound = -1;
    }
    else
    {
        blindX = juce::Random::getSystemRandom().nextInt (2);
        source.mode = blindX;
        blindText = "Round " + juce::String (blindRound + 1) + " of 10  -  " + juce::String (blindCorrect) + " right so far. Listen to X, then guess.";
    }
    repaint();
}

void ListenPage::setMode (int i) { if (blindRound < 0) source.mode = i; repaint(); }

bool ListenPage::keyPressed (const juce::KeyPress& k)
{
    if (k == juce::KeyPress::tabKey && blindRound < 0) { const int next = source.mode == 0 ? 1 : 0; abBtn[next].setToggleState (true, juce::sendNotification); return true; }
    if (k == juce::KeyPress::spaceKey) { play.triggerClick(); return true; }
    return false;
}

void ListenPage::loadFile (const juce::File& f)
{
    juce::AudioFormatManager fm; fm.registerBasicFormats();
    std::unique_ptr<juce::AudioFormatReader> r (fm.createReaderFor (f));
    if (r == nullptr) { status = "Can't read " + f.getFileName(); repaint(); return; }
    const int maxLen = (int) juce::jmin<juce::int64> (r->lengthInSamples, (juce::int64) (r->sampleRate * 600.0));
    juce::AudioBuffer<float> raw ((int) juce::jmin (2u, r->numChannels), maxLen);
    r->read (&raw, 0, maxLen, 0, true, raw.getNumChannels() > 1);
    // resample to 48 kHz so both plugins and the player run at one rate
    if (std::abs (r->sampleRate - TestSignal::fs) > 1.0)
    {
        const double ratio = r->sampleRate / TestSignal::fs;
        const int outLen = (int) (maxLen / ratio);
        input.setSize (raw.getNumChannels(), outLen);
        for (int c = 0; c < raw.getNumChannels(); ++c) { juce::LagrangeInterpolator li; li.process (ratio, raw.getReadPointer (c), input.getWritePointer (c), outLen); }
    }
    else input = std::move (raw);
    file = f;
    render();
}

void ListenPage::render()
{
    if (input.getNumSamples() == 0) return;
    if (! main.session.a.loaded() || ! main.session.b.loaded()) { status = "Load plugin A and plugin B on the Setup page first."; repaint(); return; }
    if (main.job != nullptr && main.job->isThreadRunning()) { status = "Wait for the test run to finish."; repaint(); return; }
    renderCancel = true;
    if (worker != nullptr) { worker->stopThread (30000); worker = nullptr; }
    renderCancel = false;
    transport.stop(); hasRender = false;
    status = "Rendering " + file.getFileName() + " through A and B..."; repaint();

    struct Job : juce::Thread
    {
        Job (ListenPage& p) : Thread ("listen render"), page (p), w (p.life) {}
        void run() override
        {
            juce::AudioBuffer<float> outs[2]; juce::String err; auto& cancel = page.renderCancel;
            for (int s = 0; s < 2; ++s)
            {
                auto& sl = page.main.slot (s);
                if (! renderOffline (*sl.plugin, page.input, TestSignal::fs, outs[s], {}, cancel, err) || threadShouldExit())
                { post ([err] (ListenPage& p) { p.status = err; p.repaint(); }); return; }
                // remove the plugin's reported latency
                const int lat = sl.plugin->getLatencySamples();
                if (lat > 0) for (int c = 0; c < 2; ++c) { auto* d = outs[s].getWritePointer (c); std::memmove (d, d + lat, sizeof (float) * (size_t) (outs[s].getNumSamples() - lat)); }
                outs[s].setSize (2, page.input.getNumSamples(), true);
            }
            // fine-align B to A (some plugins report latency wrongly)
            const int n = outs[0].getNumSamples(), mid = n / 2, win = juce::jmin (n / 2, 4 * 48000), maxLag = 2048;
            int best = 0; double bv = -1;
            if (win > maxLag * 2)
                for (int lag = -maxLag; lag <= maxLag; ++lag)
                {
                    double acc = 0; const float* a = outs[0].getReadPointer (0); const float* b = outs[1].getReadPointer (0);
                    for (int i = mid - win / 2; i < mid + win / 2; i += 4) { const int j = i + lag; if (j >= 0 && j < n) acc += a[i] * b[j]; }
                    if (acc > bv) { bv = acc; best = lag; }
                }
            juce::AudioBuffer<float> b2 (2, n); b2.clear();
            for (int c = 0; c < 2; ++c) for (int i = 0; i < n; ++i) { const int j = i + best; if (j >= 0 && j < n) b2.setSample (c, i, outs[1].getSample (c, j)); }
            float g = 1.0f;
            const float res = nullResidualDb (outs[0].getReadPointer (0), b2.getReadPointer (0), n, &g);
            const bool matchLoud = page.match.getToggleState();
            if (matchLoud) b2.applyGain (g);
            juce::AudioBuffer<float> nb (2, n);
            for (int c = 0; c < 2; ++c) for (int i = 0; i < n; ++i) nb.setSample (c, i, outs[0].getSample (c, i) - b2.getSample (c, i) * (matchLoud ? 1.0f : g));
            auto A = std::make_shared<juce::AudioBuffer<float>> (std::move (outs[0]));
            auto Bb = std::make_shared<juce::AudioBuffer<float>> (std::move (b2));
            auto N = std::make_shared<juce::AudioBuffer<float>> (std::move (nb));
            post ([A, Bb, N, res, g, best] (ListenPage& p)
            {
                p.transport.stop();
                p.transport.setSource (nullptr);
                p.source.buf[0] = *A; p.source.buf[1] = *Bb; p.source.buf[2] = *N;
                p.source.setNextReadPosition (0);
                p.transport.setSource (&p.source, 0, nullptr, TestSignal::fs, 2);
                p.nullDb = res; p.gainB = g; p.hasRender = true;
                const float gdb = juce::Decibels::gainToDecibels (1.0f / juce::jmax (g, 1e-6f));
                p.status = p.file.getFileName() + "  -  " + juce::String (p.source.getTotalLength() / TestSignal::fs, 1) + " s";
                p.wave.caption = "A on top, B in the middle, null (A - B) at the bottom" + juce::String (std::abs (gdb) > 0.05f ? "  -  B is " + juce::String (std::abs (gdb), 1) + " dB " + (gdb > 0 ? "louder" : "quieter") + (p.match.getToggleState() ? " (corrected)" : "") : juce::String())
                               + (best != 0 ? "  -  realigned " + juce::String (best) + " samples" : juce::String());
                p.wave.setFrom (p.source.buf, juce::jmax (100, p.wave.getWidth() - 60));
                p.repaint();
            });
        }
        void post (std::function<void (ListenPage&)> f)
        {
            auto* pg = &page; auto wk = w;
            juce::MessageManager::callAsync ([wk, pg, f] { if (wk.lock()) f (*pg); });
        }
        ListenPage& page;
        std::weak_ptr<bool> w;
    };
    worker = std::make_unique<Job> (*this);
    worker->startThread();
}

void ListenPage::timerCallback()
{
    play.setButtonText (transport.isPlaying() ? "Pause" : "Play");
    if (hasRender)
    {
        const double len = transport.getLengthInSeconds();
        wave.playhead = len > 0 ? transport.getCurrentPosition() / len : 0.0;
        wave.repaint();
        repaint (transportArea);
    }
}

void ListenPage::resized()
{
    auto r = getLocalBounds().reduced (24, 18);
    fileArea = r.removeFromTop (72); r.removeFromTop (14);
    auto fb = fileArea.reduced (18, 0);
    choose.setBounds (fb.removeFromRight (150).withSizeKeepingCentre (150, 40)); fb.removeFromRight (10);
    rerender.setBounds (fb.removeFromRight (140).withSizeKeepingCentre (140, 40));
    transportArea = r.removeFromBottom (56); r.removeFromBottom (14);
    auto bottom = r.removeFromBottom (190); r.removeFromBottom (14);
    wave.setBounds (r);
    const int cw = (bottom.getWidth() - 28) / 3;
    abArea = bottom.removeFromLeft (cw); bottom.removeFromLeft (14);
    nullArea = bottom.removeFromLeft (cw); bottom.removeFromLeft (14);
    blindArea = bottom;
    auto ab = abArea.reduced (18, 16).withTrimmedTop (28).removeFromTop (64);
    const int bw = (ab.getWidth() - 20) / 3;
    for (int i = 0; i < 3; ++i) abBtn[i].setBounds (ab.getX() + i * (bw + 10), ab.getY(), bw, 64);
    auto bl = blindArea.reduced (18, 16); auto bt = bl.removeFromBottom (44);
    blindStart.setBounds (bt);
    guessA.setBounds (bt.removeFromLeft (bt.getWidth() / 2 - 5)); bt.removeFromLeft (10); guessB.setBounds (bt);
    auto t = transportArea;
    play.setBounds (t.removeFromLeft (100).withSizeKeepingCentre (100, 48)); t.removeFromLeft (180);
    loop.setBounds (t.removeFromLeft (100).withSizeKeepingCentre (100, 30));
    match.setBounds (t.removeFromLeft (180).withSizeKeepingCentre (180, 30));
    if (hasRender) wave.setFrom (source.buf, juce::jmax (100, wave.getWidth() - 60));
}

void ListenPage::paint (juce::Graphics& g)
{
    glass (g, fileArea.toFloat());
    auto f = fileArea.reduced (18, 12);
    g.setColour (text); g.setFont (font (15.0f, true));
    g.drawText (file.existsAsFile() ? "Your audio: " + file.getFileName() : juce::String ("Your audio"), f.removeFromTop (24), juce::Justification::centredLeft);
    g.setColour (dim); g.setFont (font (13.0f));
    g.drawText (status + "  -  drag any song, vocal or drum loop here. Renders through A and B with their current settings.", f.withTrimmedRight (320), juce::Justification::centredLeft);

    glass (g, abArea.toFloat());
    auto a = abArea.reduced (18, 16);
    caps (g, "A / B switch", a.removeFromTop (20));
    g.setColour (dim); g.setFont (font (13.0f));
    g.drawFittedText ("Instant, in-sync switching. Press Tab to flip A and B, Space to play.", a.withTrimmedTop (80), juce::Justification::topLeft, 2);

    glass (g, nullArea.toFloat());
    auto n = nullArea.reduced (18, 16);
    caps (g, "Null residual", n.removeFromTop (20));
    g.setColour (colNull); g.setFont (mono (40.0f));
    g.drawText (hasRender ? juce::String (nullDb, 1) + " dB" : juce::String ("-"), n.removeFromTop (54), juce::Justification::centredLeft);
    g.setColour (juce::Colour (0xffb5b8be)); g.setFont (font (13.0f));
    g.drawFittedText ("What's left when B is subtracted from A. Below -40 dB is very hard to hear; above -20 dB is an obvious difference.", n, juce::Justification::topLeft, 4);

    glass (g, blindArea.toFloat());
    auto b = blindArea.reduced (18, 16);
    caps (g, "Blind test", b.removeFromTop (20));
    g.setColour (juce::Colour (0xffb5b8be)); g.setFont (font (13.0f));
    g.drawFittedText (blindText.isNotEmpty() ? blindText : juce::String ("The app hides which is which and plays X. Guess A or B ten times: if you score around 5/10, you can't tell them apart."),
                      b.withTrimmedBottom (52), juce::Justification::topLeft, 4);

    if (hasRender)
    {
        auto t = transportArea.withTrimmedLeft (116).removeFromLeft (170);
        auto tm = [] (double s) { return juce::String ((int) s / 60) + ":" + juce::String (std::fmod (s, 60.0), 1).paddedLeft ('0', 4); };
        g.setColour (juce::Colour (0xffb5b8be)); g.setFont (mono (14.0f));
        g.drawText (tm (transport.getCurrentPosition()) + " / " + tm (transport.getLengthInSeconds()), t, juce::Justification::centredLeft);
    }
}

//==============================================================================
MainComponent::MainComponent()
{
    setLookAndFeel (&lnf);
    juce::addDefaultFormatsToManager (formats);
    backdrop = juce::ImageCache::getFromMemory (BinaryData::backdrop_jpg, BinaryData::backdrop_jpgSize);
    const char* names[4] = { "1  Setup", "2  Run", "3  Results", "4  Listen" };
    for (int i = 0; i < 4; ++i)
    {
        tabs[i].setButtonText (names[i]); styleButton (tabs[i], "tab", text, 13.0f);
        tabs[i].setClickingTogglesState (true); tabs[i].setRadioGroupId (303);
        tabs[i].onClick = [this, i] { if (tabs[i].getToggleState()) showPage (i); };
        addAndMakeVisible (tabs[i]);
    }
    addAndMakeVisible (setup); addChildComponent (runPage); addChildComponent (resultsPage); addChildComponent (listen);
    tabs[0].setToggleState (true, juce::dontSendNotification);
    setSize (1280, 800);
}

MainComponent::~MainComponent()
{
    listen.shutdown();
    job = nullptr;
    session.a.reset(); session.b.reset();
    setLookAndFeel (nullptr);
}

void MainComponent::showPage (int p)
{
    page = p;
    juce::Component* pages[] = { &setup, &runPage, &resultsPage, &listen };
    for (int i = 0; i < 4; ++i) { pages[i]->setVisible (i == p); tabs[i].setToggleState (i == p, juce::dontSendNotification); }
    if (p == 0) setup.refresh();
    if (p == 2) resultsPage.refresh();
    if (p == 3) listen.grabKeyboardFocus();
    repaint();
}

const juce::Array<PluginEntry>& MainComponent::installedPlugins()
{
    if (! scanned) { plugins = listInstalledPlugins (formats); scanned = true; }
    return plugins;
}

void MainComponent::loadPlugin (int s, const PluginEntry& e, std::function<void (juce::String)> done)
{
    auto& sl = slot (s);
    juce::OwnedArray<juce::PluginDescription> types;
    for (auto* f : formats.getFormats()) if (f->getName() == e.format) f->findAllTypesForFile (types, e.identifier);
    if (types.isEmpty()) { if (done) done ("No plugin found in " + e.identifier); return; }
    sl.reset(); sl.desc = *types[0]; sl.sweepParam = -1;
    session.results.clear();
    formats.createPluginInstanceAsync (sl.desc, TestSignal::fs, 512, [this, s, done] (std::unique_ptr<juce::AudioPluginInstance> inst, const juce::String& err)
    {
        auto& sl2 = slot (s);
        sl2.plugin = std::move (inst);
        pluginsChanged();
        if (done) done (sl2.plugin == nullptr ? (err.isNotEmpty() ? err : juce::String ("The plugin failed to load.")) : juce::String());
    });
    pluginsChanged();
}

bool MainComponent::loadPluginSync (int s, const juce::String& id, juce::String& error)
{
    juce::OwnedArray<juce::PluginDescription> types;
    for (auto* f : formats.getFormats()) f->findAllTypesForFile (types, id);
    if (types.isEmpty()) { error = "Nothing found at " + id; return false; }
    auto& sl = slot (s); sl.reset(); sl.desc = *types[0];
    sl.plugin = formats.createPluginInstance (sl.desc, TestSignal::fs, 512, error);
    pluginsChanged();
    return sl.plugin != nullptr;
}

void MainComponent::pluginsChanged() { setup.refresh(); repaint(); }

void MainComponent::startRun()
{
    if (! session.a.loaded() || ! session.b.loaded()) return;
    if (job != nullptr && job->isThreadRunning()) return;
    job = std::make_unique<RunJob> (session);
    session.signal = TestSignal::build (session.effectiveTests());
    session.results.clear();
    runPage.start();
    job->onProgress = [this] (RunJob::Progress p) { runPage.progress (p); };
    job->onPluginDone = [this] (int s, std::vector<float> b, std::vector<float> g) { runPage.pluginDone (s, b, g); };
    job->onSetting = [this] (int i) { runPage.settingDone (i); resultsPage.refresh(); };
    job->onFinished = [this] (bool ok, juce::String msg)
    {
        runPage.finished (ok, msg);
        if (ok) showPage (2);
    };
    showPage (1);
    job->startThread();
}

void MainComponent::stopRun() { if (job != nullptr) job->requestStop(); }

void MainComponent::resized()
{
    auto r = getLocalBounds();
    auto head = r.removeFromTop (56);
    auto t = head.withTrimmedLeft (330).withWidth (420).withSizeKeepingCentre (420, 34);
    for (auto& b : tabs) { b.setBounds (t.removeFromLeft (100)); t.removeFromLeft (4); }
    for (auto* p : std::initializer_list<juce::Component*> { &setup, &runPage, &resultsPage, &listen }) p->setBounds (r);
}

void MainComponent::paint (juce::Graphics& g)
{
    g.fillAll (juce::Colour (0xff0a0e14));
    if (backdrop.isValid()) g.drawImage (backdrop, getLocalBounds().toFloat(), juce::RectanglePlacement::fillDestination);
    auto head = getLocalBounds().removeFromTop (56);
    g.setColour (juce::Colour (0xb80a0e14)); g.fillRect (head);
    g.setColour (juce::Colour (0x248cd2ff)); g.drawHorizontalLine (55, 0, (float) getWidth());
    // logo
    juce::Path p; const float y = 28; p.startNewSubPath (24, y); p.lineTo (30, y); p.lineTo (35, y - 10); p.lineTo (41, y + 10); p.lineTo (46, y); p.lineTo (54, y);
    g.setColour (colA); g.strokePath (p, juce::PathStrokeType (2.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    g.setColour (text); g.setFont (font (16.0f, true)); g.drawText ("Plugin Compare", 64, 0, 140, 56, juce::Justification::centredLeft);
    g.setColour (dim); g.setFont (font (16.0f)); g.drawText ("Audio Analyzer", 196, 0, 140, 56, juce::Justification::centredLeft);
    // legend
    auto legend = head.withTrimmedLeft (780).reduced (24, 0);
    auto drawKey = [&] (juce::Rectangle<int> r, juce::Colour c, bool dashed, const juce::String& s)
    {
        auto ln = r.removeFromLeft (22).withSizeKeepingCentre (22, 3).toFloat();
        if (dashed) { g.setColour (c); g.fillRect (ln.withWidth (8)); g.fillRect (ln.withTrimmedLeft (13)); } else { g.setColour (c); g.fillRect (ln); }
        g.setColour (text); g.setFont (font (13.0f)); g.drawText (s, r.withTrimmedLeft (8), juce::Justification::centredLeft);
    };
    const auto an = session.a.loaded() ? session.a.plugin->getName() : juce::String ("reference"), bn = session.b.loaded() ? session.b.plugin->getName() : juce::String ("your plugin");
    drawKey (legend.removeFromLeft (legend.getWidth() / 2), colA, false, "A  " + an);
    drawKey (legend, colB, true, "B  " + bn);
}
} // namespace pc
