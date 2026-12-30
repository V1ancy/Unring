#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include "Engine.h"

class UnringProcessor : public juce::AudioProcessor,
                        private juce::AudioProcessorValueTreeState::Listener,
                        private juce::AsyncUpdater
{
public:
    UnringProcessor();
    ~UnringProcessor() override;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return "Unring"; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    double getTailLengthSeconds() const override { return 0.0; }

    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock&) override;
    void setStateInformation (const void*, int) override;

    static juce::AudioProcessorValueTreeState::ParameterLayout createLayout();
    juce::AudioProcessorParameter* getBypassParameter() const override { return apvts.getParameter ("bypass"); }

    float uiScale = 1.0f;
    // detection of 2.2 (follows the sensitivity of hearing, adaptive margin); projects saved before keep the former one
    std::atomic<bool> newDetection { true };

    juce::AudioProcessorValueTreeState apvts;
    ur::Engine engine;

private:
    void updateEngineParams();

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (UnringProcessor)

private:
    // the latency depends on the engine: 0 in direct mode, one window in spectral mode
    void parameterChanged (const juce::String&, float) override { triggerAsyncUpdate(); }
    void handleAsyncUpdate() override;
    int wantedLatency() const;
    std::atomic<int> fftSize { 0 };
};
