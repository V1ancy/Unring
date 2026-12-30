#pragma once

#include <juce_audio_utils/juce_audio_utils.h>
#include "PluginProcessor.h"
#include "Look.h"

juce::String freqText (float hz);

// Spectrum, range handles, red zones, live gain reduction.
class SpectrumView : public juce::Component, public juce::SettableTooltipClient
{
public:
    explicit SpectrumView (UnringProcessor&);

    void paint (juce::Graphics&) override;
    void mouseMove (const juce::MouseEvent&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseDoubleClick (const juce::MouseEvent&) override;

private:
    juce::Rectangle<float> plot() const;
    float xOf (float hz) const;
    float hzOf (float x) const;
    float sample (const std::atomic<float>* arr, float hz) const;
    float lo() const;
    float hi() const;
    void setHz (const char* id, float hz);
    int hit (float x) const;   // 1 low handle, 2 high handle, 3 inside, 0 none

    UnringProcessor& proc;
    int drag = 0;
    float dragX0 = 0, lo0 = 0, hi0 = 0;
    static constexpr float riskShow = 0.15f;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (SpectrumView)
};

// The whole interface at a fixed base size; the editor scales it.
class UnringView : public juce::Component, private juce::Timer
{
public:
    explicit UnringView (UnringProcessor&);
    ~UnringView() override;
    static constexpr int baseW = 920, baseH = 508;

    void paint (juce::Graphics&) override;
    void resized() override;
    void mouseDown (const juce::MouseEvent&) override;   // click on the meter: reset the held maximum

private:
    using SliderAtt = juce::AudioProcessorValueTreeState::SliderAttachment;
    using ButtonAtt = juce::AudioProcessorValueTreeState::ButtonAttachment;

    void timerCallback() override;
    void setParam (const juce::String& id, float value);
    float param (const juce::String& id) const;
    juce::String paramText (const juce::String& id) const;
    void drawMeter (juce::Graphics&);

    UnringProcessor& proc;
    WashLookAndFeel lnf;

    juce::TextButton widthBtn[2], excessBtn[2], chanBtn[4], bypassBtn { "bypass" };
    juce::ToggleButton tipsBtn, deltaBtn;
    juce::Slider sensKnob { juce::Slider::RotaryHorizontalVerticalDrag, juce::Slider::NoTextBox },
                 ringKnob { juce::Slider::RotaryHorizontalVerticalDrag, juce::Slider::NoTextBox },
                 earKnob { juce::Slider::RotaryHorizontalVerticalDrag, juce::Slider::NoTextBox },
                 releaseKnob { juce::Slider::RotaryHorizontalVerticalDrag, juce::Slider::NoTextBox },
                 depthKnob { juce::Slider::RotaryHorizontalVerticalDrag, juce::Slider::NoTextBox };
    std::unique_ptr<SliderAtt> sensAtt, earAtt, ringAtt, releaseAtt, depthAtt;
    std::unique_ptr<ButtonAtt> tipsAtt, deltaAtt, bypassAtt;
    std::unique_ptr<juce::TooltipWindow> tooltipWindow;
    SpectrumView spectrum;

    juce::Rectangle<int> widthTrack, excessTrack, chanTrack, deltaTrack, grPanel { 752, 100, 148, 246 };
    float grShown = 0;   // instant reduction: rises at once, falls in ~0.2 s

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (UnringView)
};

// Resizable editor: keeps the aspect ratio and scales the view.
class UnringEditor : public juce::AudioProcessorEditor
{
public:
    explicit UnringEditor (UnringProcessor& p) : AudioProcessorEditor (&p), proc (p), view (p)
    {
        const float scale = juce::jlimit (0.6f, 1.6f, proc.uiScale);
        addAndMakeVisible (view);
        setResizable (true, true);
        setResizeLimits ((int) (UnringView::baseW * 0.6f), (int) (UnringView::baseH * 0.6f),
                         (int) (UnringView::baseW * 1.6f), (int) (UnringView::baseH * 1.6f));
        if (auto* c = getConstrainer()) c->setFixedAspectRatio ((double) UnringView::baseW / UnringView::baseH);
        setSize ((int) std::round (UnringView::baseW * scale), (int) std::round (UnringView::baseH * scale));
        ready = true;
    }

    void resized() override
    {
        const float s = (float) getWidth() / (float) UnringView::baseW;
        view.setTransform (juce::AffineTransform::scale (s));
        if (ready) proc.uiScale = s;
    }

    bool ready = false;
    UnringProcessor& proc;
    UnringView view;
};
