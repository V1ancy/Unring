// Renders the editor to PNG after running programme material through the full processor (no window needed)
#include "../Source/PluginProcessor.h"
#define private public
#include "../Source/PluginEditor.h"
#undef private
#include <juce_gui_basics/juce_gui_basics.h>
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter();

int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI init;
    std::unique_ptr<juce::AudioProcessor> p (createPluginFilter());
    for (int i = 2; i < argc; ++i)   // parameter=value
        if (const juce::String kv (argv[i]); kv.contains ("="))
            if (auto* prm = static_cast<UnringProcessor*> (p.get())->apvts.getParameter (kv.upToFirstOccurrenceOf ("=", false, false)))
                prm->setValueNotifyingHost (prm->convertTo0to1 (kv.fromFirstOccurrenceOf ("=", false, false).getFloatValue()));
    p->setPlayConfigDetails (2, 2, 48000, 512);
    p->prepareToPlay (48000, 512);
    juce::AudioBuffer<float> buf (2, 512); juce::MidiBuffer midi; juce::Random rnd (3);
    double t = 0, lp = 0;
    const double tau = 2 * juce::MathConstants<double>::pi;
    auto fill = [&]
    {
        for (int i = 0; i < 512; ++i, t += 1.0 / 48000)
        {
            // plucked chords every 0.5 s, a ringing 6.3 kHz resonance, a short 2 kHz "cab" peak on each pluck
            const double tb = std::fmod (t, 0.5), env = std::exp (-tb * 5.0), pick = std::exp (-tb * 60.0);
            double v = 0;
            for (double f : { 196.0, 247.0, 294.0, 392.0 })
                for (int h = 1; h <= 8; ++h) v += env * std::sin (tau * f * h * t) / (h * 1.6);
            v += 0.25 * std::sin (tau * 6300 * t);
            v += 0.4 * pick * std::sin (tau * 2000 * t);
            const double nz = rnd.nextFloat() - 0.5; lp += 0.08 * (nz - lp);
            v = 0.12 * v + 0.05 * lp + 0.01 * nz;
            buf.setSample (0, i, (float) v); buf.setSample (1, i, (float) (v * 0.97));
        }
    };
    for (int blk = 0; blk < 400; ++blk) { fill(); p->processBlock (buf, midi); }
    std::unique_ptr<juce::AudioProcessorEditor> ed (p->createEditor());
    auto& v = static_cast<UnringEditor*> (ed.get())->view;
    for (int k = 0; k < 200; ++k) { fill(); p->processBlock (buf, midi); if (k % 4 == 0) v.timerCallback(); }
    juce::Image img (juce::Image::ARGB, v.getWidth() * 2, v.getHeight() * 2, true);
    { juce::Graphics g (img); g.addTransform (juce::AffineTransform::scale (2.0f)); v.paintEntireComponent (g, true); }
    juce::File out (argc > 1 ? argv[1] : "/tmp/unring_ui.png"); out.deleteFile();
    juce::FileOutputStream os (out); juce::PNGImageFormat().writeImageToStream (img, os);
    std::printf ("latency %d\n", p->getLatencySamples());
    // a project saved before 2.2 (no release) opens with 40 ms and the former detection
    {
        auto& tree = static_cast<UnringProcessor*> (p.get())->apvts;
        auto old = tree.copyState();
        for (auto* id : { "release", "engine" }) old.removeChild (old.getChildWithProperty ("id", id), nullptr);
        old.removeProperty ("detection", nullptr);
        juce::MemoryBlock mb, now; juce::AudioProcessor::copyXmlToBinary (*old.createXml(), mb);
        p->getStateInformation (now);
        p->setStateInformation (mb.getData(), (int) mb.getSize());
        p->prepareToPlay (48000, 512);
        std::printf ("old project: release %.0f engine %d detection %d latency %d\n", tree.getRawParameterValue ("release")->load(), (int) tree.getRawParameterValue ("engine")->load(), (int) static_cast<UnringProcessor*> (p.get())->newDetection.load(), p->getLatencySamples());
        p->setStateInformation (now.getData(), (int) now.getSize());
        p->prepareToPlay (48000, 512);
        std::printf ("2.2 project: release %.0f engine %d detection %d latency %d\n", tree.getRawParameterValue ("release")->load(), (int) tree.getRawParameterValue ("engine")->load(), (int) static_cast<UnringProcessor*> (p.get())->newDetection.load(), p->getLatencySamples());
    }
    ed.reset(); p.reset();
    return 0;
}
