#include "PluginProcessor.h"
#include "PluginEditor.h"

namespace
{
juce::String u8 (const char* s) { return juce::String::fromUTF8 (s); }

// French number format with a real minus sign: "−1,5"
juce::String num (float v, int decimals)
{
    if (std::abs (v) < 0.5f * std::pow (10.0f, (float) -decimals)) v = 0.0f;
    auto s = juce::String (std::abs (v), decimals).replaceCharacter ('.', ',');
    return v < 0 ? u8 ("\xe2\x88\x92") + s : s;
}

float parseNum (const juce::String& t)
{
    auto s = t.replace (u8 ("\xe2\x88\x92"), "-").replaceCharacter (',', '.').retainCharacters ("+-.0123456789");
    return s.getFloatValue();
}

juce::NormalisableRange<float> logRange (float lo, float hi)
{
    return { lo, hi,
             [] (float s, float e, float v) { return s * std::pow (e / s, v); },
             [] (float s, float e, float x) { return std::log (x / s) / std::log (e / s); },
             [] (float s, float e, float x) { return juce::jlimit (s, e, x); } };
}
}

juce::String freqText (float hz)
{
    if (hz >= 1000.0f) return num (hz / 1000.0f, hz < 10000.0f ? 2 : 1) + " kHz";
    return num (hz, 0) + " Hz";
}

UnringProcessor::UnringProcessor()
    : AudioProcessor (BusesProperties()
                          .withInput ("Input", juce::AudioChannelSet::stereo(), true)
                          .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "STATE", createLayout())
{
    for (auto* id : { "engine", "excess" }) apvts.addParameterListener (id, this);
}

UnringProcessor::~UnringProcessor()
{
    for (auto* id : { "engine", "excess" }) apvts.removeParameterListener (id, this);
    cancelPendingUpdate();
}

int UnringProcessor::wantedLatency() const
{
    const bool spectral = apvts.getRawParameterValue ("engine")->load() > 0.5f || apvts.getRawParameterValue ("excess")->load() > 0.5f;
    return spectral ? fftSize.load() : 0;
}

void UnringProcessor::handleAsyncUpdate()
{
    if (fftSize.load() > 0) setLatencySamples (wantedLatency());
}

juce::AudioProcessorValueTreeState::ParameterLayout UnringProcessor::createLayout()
{
    using namespace juce;
    AudioProcessorValueTreeState::ParameterLayout layout;

    auto hz = AudioParameterFloatAttributes().withLabel ("Hz")
                  .withStringFromValueFunction ([] (float v, int) { return freqText (v); })
                  .withValueFromStringFunction ([] (const String& t)
                  {
                      const float v = parseNum (t);
                      return t.containsIgnoreCase ("k") ? v * 1000.0f : v;
                  });
    auto ms = AudioParameterFloatAttributes().withLabel ("ms")
                  .withStringFromValueFunction ([] (float v, int) { return num (v, 0) + " ms"; })
                  .withValueFromStringFunction ([] (const String& t) { return parseNum (t); });
    auto db = AudioParameterFloatAttributes().withLabel ("dB")
                  .withStringFromValueFunction ([] (float v, int) { return num (v, 1) + " dB"; })
                  .withValueFromStringFunction ([] (const String& t) { return parseNum (t); });
    layout.add (std::make_unique<AudioParameterChoice> (ParameterID { "width", 2 }, "Largeur", StringArray { u8 ("\xc3\x89troit"), "Large" }, 0));
    layout.add (std::make_unique<AudioParameterChoice> (ParameterID { "channels", 1 }, "Channels", StringArray { "Stereo", "Mid", "Side", "M+S" }, 0));
    layout.add (std::make_unique<AudioParameterFloat> (ParameterID { "lo", 1 }, "Range Low", logRange (20.0f, 20000.0f), 2500.0f, hz));
    layout.add (std::make_unique<AudioParameterFloat> (ParameterID { "hi", 1 }, "Range High", logRange (20.0f, 20000.0f), 12000.0f, hz));
    auto pc = AudioParameterFloatAttributes().withLabel ("%")
                  .withStringFromValueFunction ([] (float v, int) { return num (v, 0) + " %"; })
                  .withValueFromStringFunction ([] (const String& t) { return parseNum (t); });
    layout.add (std::make_unique<AudioParameterFloat> (ParameterID { "sens", 2 }, u8 ("Sensibilit\xc3\xa9"), NormalisableRange<float> (0.0f, 100.0f, 1.0f), 50.0f, pc));
    layout.add (std::make_unique<AudioParameterFloat> (ParameterID { "ring", 1 }, "Ring", logRange (10.0f, 500.0f), 30.0f, ms));
    layout.add (std::make_unique<AudioParameterFloat> (ParameterID { "release", 3 }, "Release", logRange (40.0f, 500.0f), 200.0f, ms));
    layout.add (std::make_unique<AudioParameterFloat> (ParameterID { "depth", 1 }, "Depth", NormalisableRange<float> (0.0f, 24.0f, 0.5f), 9.0f, db));
    layout.add (std::make_unique<AudioParameterChoice> (ParameterID { "excess", 2 }, u8 ("Exc\xc3\xa8s"), StringArray { "Couper", "Diffuser" }, 0));
    layout.add (std::make_unique<AudioParameterChoice> (ParameterID { "engine", 3 }, "Moteur", StringArray { "Direct", "Spectral" }, 0));
    layout.add (std::make_unique<AudioParameterBool> (ParameterID { "delta", 1 }, "Delta", false));
    layout.add (std::make_unique<AudioParameterBool> (ParameterID { "bypass", 1 }, "Bypass", false));
    layout.add (std::make_unique<AudioParameterBool> (ParameterID { "tips", 1 }, "Tips", true));
    return layout;
}

void UnringProcessor::updateEngineParams()
{
    auto v = [this] (const char* id) { return (double) apvts.getRawParameterValue (id)->load(); };
    ur::Engine::Params p;
    p.channels = juce::jlimit (0, 3, (int) v ("channels"));
    p.lo = v ("lo");
    p.hi = v ("hi");
    p.sens = v ("sens");
    p.ringMs = v ("ring");
    p.releaseMs = v ("release");
    p.ear = newDetection ? 50.0 : 0.0;
    p.adaptive = newDetection;
    p.direct = v ("engine") < 0.5;
    p.depthDb = v ("depth");
    p.diffuse = v ("excess") > 0.5 ? 1.0 : 0.0;
    p.wide = v ("width") > 0.5;
    p.delta = v ("delta") > 0.5;
    p.bypass = v ("bypass") > 0.5;
    engine.setParams (p);
}

void UnringProcessor::prepareToPlay (double sampleRate, int)
{
    updateEngineParams();
    engine.prepare (sampleRate);
    updateEngineParams();
    fftSize = engine.fftSize();
    setLatencySamples (wantedLatency());
}

bool UnringProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    return layouts.getMainInputChannelSet() == juce::AudioChannelSet::stereo()
        && layouts.getMainOutputChannelSet() == juce::AudioChannelSet::stereo();
}

void UnringProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;
    if (buffer.getNumChannels() < 2) return;
    updateEngineParams();
    engine.process (buffer.getWritePointer (0), buffer.getWritePointer (1), buffer.getNumSamples());
}

void UnringProcessor::getStateInformation (juce::MemoryBlock& dest)
{
    auto state = apvts.copyState();
    state.setProperty ("editorScale", uiScale, nullptr);
    state.setProperty ("detection", newDetection ? 22 : 21, nullptr);
    if (auto xml = state.createXml())
        copyXmlToBinary (*xml, dest);
}

void UnringProcessor::setStateInformation (const void* data, int size)
{
    if (auto xml = getXmlFromBinary (data, size))
        if (xml->hasTagName (apvts.state.getType()))
        {
            auto state = juce::ValueTree::fromXml (*xml);
            uiScale = juce::jlimit (0.6f, 1.6f, (float) (double) state.getProperty ("editorScale", 1.0));
            // projects saved before 2.2 keep their sound: spectral engine, 40 ms release, former detection
            const bool before22 = ! state.getChildWithProperty ("id", "release").isValid();
            if (before22)
                for (auto [id, value] : { std::pair<const char*, float> { "release", 40.0f }, { "engine", 1.0f } })
                {
                    juce::ValueTree old ("PARAM");
                    old.setProperty ("id", id, nullptr);
                    old.setProperty ("value", value, nullptr);
                    state.appendChild (old, nullptr);
                }
            newDetection = ! before22 && (int) state.getProperty ("detection", 22) >= 22;
            apvts.replaceState (state);
        }
}

juce::AudioProcessorEditor* UnringProcessor::createEditor() { return new UnringEditor (*this); }

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new UnringProcessor(); }
