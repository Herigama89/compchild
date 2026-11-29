#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_audio_utils/juce_audio_utils.h>

namespace pc
{
// Runs f on the message thread and waits (or runs it directly if already there)
inline void onMessageThread (std::function<void()> f)
{
    if (juce::MessageManager::getInstance()->isThisTheMessageThread()) { f(); return; }
    juce::WaitableEvent done;
    juce::MessageManager::callAsync ([&] { f(); done.signal(); });
    done.wait();
}

struct PluginEntry
{
    juce::String name, format, identifier;
};

// Lists every AU / VST3 installed on this computer (fast: no plugin is loaded)
inline juce::Array<PluginEntry> listInstalledPlugins (juce::AudioPluginFormatManager& fm)
{
    juce::Array<PluginEntry> list;
    for (auto* f : fm.getFormats())
    {
        auto ids = f->searchPathsForPlugins (f->getDefaultLocationsToSearch(), true, false);
        for (auto& id : ids)
        {
            auto n = f->getNameOfPluginFromIdentifier (id);
            if (n.isEmpty()) n = juce::File (id).getFileNameWithoutExtension();
            list.add ({ n, f->getName(), id });
        }
    }
    std::sort (list.begin(), list.end(), [] (auto& a, auto& b) { return a.name.compareIgnoreCase (b.name) < 0; });
    return list;
}

// Offline render of a mono or stereo signal through a plugin, stereo out.
// prepare/parameter calls happen on the message thread, processing on the calling thread.
inline bool renderOffline (juce::AudioPluginInstance& p, const juce::AudioBuffer<float>& in, double fs,
                           juce::AudioBuffer<float>& out, std::function<void (float)> progress,
                           const std::atomic<bool>& cancel, juce::String& error)
{
    constexpr int block = 512;
    int nIn = 0, nOut = 0;
    onMessageThread ([&]
    {
        p.releaseResources();
        p.setNonRealtime (true);
        // ask for stereo, fall back to mono, else take what the plugin has
        auto tryLayout = [&] (const juce::AudioChannelSet& s)
        {
            auto l = p.getBusesLayout();
            if (l.inputBuses.size() > 0)  l.inputBuses.getReference (0) = s;
            if (l.outputBuses.size() > 0) l.outputBuses.getReference (0) = s;
            return p.setBusesLayout (l);
        };
        if (! tryLayout (juce::AudioChannelSet::stereo())) tryLayout (juce::AudioChannelSet::mono());
        p.enableAllBuses();
        p.setRateAndBufferSizeDetails (fs, block);
        p.prepareToPlay (fs, block);
        nIn = p.getTotalNumInputChannels(); nOut = p.getTotalNumOutputChannels();
    });
    if (nOut == 0) { error = "The plugin has no audio outputs."; return false; }
    if (nIn == 0)  { error = "The plugin has no audio inputs (is it an instrument?)."; return false; }

    const int tail = (int) (fs * 1.5) + p.getLatencySamples();
    const int total = in.getNumSamples() + tail;
    out.setSize (2, total);
    juce::AudioBuffer<float> buf (std::max (nIn, nOut), block);
    juce::MidiBuffer midi;
    for (int pos = 0; pos < total; pos += block)
    {
        if (cancel.load()) { error = "Stopped."; return false; }
        const int n = std::min (block, total - pos);
        buf.setSize (buf.getNumChannels(), n, false, false, true);
        buf.clear();
        for (int c = 0; c < nIn; ++c)
        {
            const int src = std::min (c, in.getNumChannels() - 1);
            const int avail = juce::jlimit (0, n, in.getNumSamples() - pos);
            if (avail > 0) buf.copyFrom (c, 0, in, src, pos, avail);
        }
        midi.clear();
        p.processBlock (buf, midi);
        out.copyFrom (0, pos, buf, 0, 0, n);
        out.copyFrom (1, pos, buf, std::min (1, nOut - 1), 0, n);
        if (progress && (pos / block) % 64 == 0) progress ((float) pos / (float) total);
    }
    onMessageThread ([&] { p.setNonRealtime (false); p.releaseResources(); });
    // guard against plugins that output NaN
    for (int c = 0; c < 2; ++c) { auto* d = out.getWritePointer (c); for (int i = 0; i < total; ++i) if (! std::isfinite (d[i])) d[i] = 0.0f; }
    return true;
}
} // namespace pc
