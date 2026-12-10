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
    auto mix = AudioParameterFloatAttributes()
                   .withStringFromValueFunction ([] (float v, int)
                   {
                       return v < 0.02f ? String ("Cut") : v > 0.98f ? String ("Diffuse") : String ("Cut / Diffuse");
                   });

    layout.add (std::make_unique<AudioParameterChoice> (ParameterID { "detector", 1 }, "Detector", StringArray { "Ring", "De-ess", "Tame" }, 0));
    layout.add (std::make_unique<AudioParameterChoice> (ParameterID { "source", 1 }, "Source", StringArray { "Mix", "Solo" }, 0));
    layout.add (std::make_unique<AudioParameterChoice> (ParameterID { "channels", 1 }, "Channels", StringArray { "Stereo", "Mid", "Side", "M+S" }, 0));
    layout.add (std::make_unique<AudioParameterFloat> (ParameterID { "lo", 1 }, "Range Low", logRange (20.0f, 20000.0f), 2500.0f, hz));
    layout.add (std::make_unique<AudioParameterFloat> (ParameterID { "hi", 1 }, "Range High", logRange (20.0f, 20000.0f), 12000.0f, hz));
    layout.add (std::make_unique<AudioParameterFloat> (ParameterID { "ring", 1 }, "Ring", logRange (10.0f, 500.0f), 60.0f, ms));
    layout.add (std::make_unique<AudioParameterFloat> (ParameterID { "deessthr", 1 }, "De-ess Threshold", NormalisableRange<float> (-30.0f, 10.0f, 0.5f), -8.0f, db));
    layout.add (std::make_unique<AudioParameterFloat> (ParameterID { "speed", 1 }, "Tame Speed", logRange (100.0f, 3000.0f), 800.0f, ms));
    layout.add (std::make_unique<AudioParameterFloat> (ParameterID { "depth", 1 }, "Depth", NormalisableRange<float> (0.0f, 24.0f, 0.5f), 9.0f, db));
    layout.add (std::make_unique<AudioParameterFloat> (ParameterID { "diffuse", 1 }, "Cut / Diffuse", NormalisableRange<float> (0.0f, 1.0f, 0.01f), 0.0f, mix));
    layout.add (std::make_unique<AudioParameterBool> (ParameterID { "delta", 1 }, "Delta", false));
    layout.add (std::make_unique<AudioParameterBool> (ParameterID { "bypass", 1 }, "Bypass", false));
    layout.add (std::make_unique<AudioParameterBool> (ParameterID { "tips", 1 }, "Tips", true));
    return layout;
}

void UnringProcessor::updateEngineParams()
{
    auto v = [this] (const char* id) { return (double) apvts.getRawParameterValue (id)->load(); };
    ur::Engine::Params p;
    p.detector = juce::jlimit (0, 2, (int) v ("detector"));
    p.channels = juce::jlimit (0, 3, (int) v ("channels"));
    p.source = juce::jlimit (0, 1, (int) v ("source"));
    p.lo = v ("lo");
    p.hi = v ("hi");
    p.ringMs = v ("ring");
    p.deessThrDb = v ("deessthr");
    p.speedMs = v ("speed");
    p.depthDb = v ("depth");
    p.diffuse = v ("diffuse");
    p.delta = v ("delta") > 0.5;
    p.bypass = v ("bypass") > 0.5;
    engine.setParams (p);
}

void UnringProcessor::prepareToPlay (double sampleRate, int)
{
    updateEngineParams();
    engine.prepare (sampleRate);
    updateEngineParams();
    setLatencySamples (engine.latency());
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
            apvts.replaceState (state);
        }
}

juce::AudioProcessorEditor* UnringProcessor::createEditor() { return new UnringEditor (*this); }

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new UnringProcessor(); }
