#include "PluginEditor.h"

namespace
{
using ui::fr;

const char* chanName[4] = { "stéréo", "mid", "side", "m+s" };
const char* chanTip[4] = {
    "Stéréo liée : même correction sur les deux canaux, détectée sur l'ensemble.",
    "Ne traite que le centre (mid). Le side passe intact.",
    "Ne traite que les côtés (side). Le mid passe intact.",
    "Traite le mid et le side séparément, chacun avec sa propre détection."
};
const char* widthName[2] = { "étroit", "large" };
const char* widthTip[2] = {
    "Étroit : cherche les fréquences qui ressortent le plus de la plage et ne baisse qu'elles, trois au maximum. Le reste n'est pas touché.",
    "Large : une seule cloche dynamique, posée sur la zone qui ressort le plus (dureté, nasal, caisse). "
    "Laisse les pics fins au mode étroit."
};
const char* excessName[2] = { "couper", "diffuser" };
const char* excessTip[2] = {
    "Couper : ce qui dépasse est baissé.",
    "Diffuser : ce qui dépasse est réinjecté avec une phase aléatoire. La résonance s'émousse sans perte d'énergie."
};
const char* engineName[2] = { "direct", "spectral" };
const char* engineTip[2] = {
    "Direct : des cloches d'égaliseur dynamiques, sans latence. Les attaques restent intactes. Réagit environ 20 ms après le son.",
    "Spectral : 43 ms de latence, compensée par le DAW. Attrape mieux les sifflements très courts. Diffuser l'utilise toujours."
};
const char* sensTip = "Sensibilité : à quel point une fréquence doit dépasser de ses voisines pour être réduite. Le seuil s'adapte au son : plus il est accidenté, plus il faut dépasser. Monte jusqu'à voir l'indicateur réagir "
                      "sur la résonance gênante, puis vérifie avec Delta. À 0 %, presque rien n'est touché.";
const char* ringTip = "Ring : temps que met la réduction à s'installer. Court (10 à 30 ms) : réagit à chaque coup. Long (100 ms et plus) : "
                      "les attaques passent entières, seul ce qui traîne est retenu.";

const char* releaseTip = "Release : temps que met la réduction à se relâcher, donné à 3 kHz ; plus long en dessous, plus court au-dessus. "
                         "Monte si ça pompe d'une note à l'autre, baisse si le son reste terne après la résonance.";

const juce::Colour red (0xffe0122f);   // resonance zones
}

// ================================================================ spectrum
SpectrumView::SpectrumView (UnringProcessor& p) : proc (p)
{
    setTooltip (fr ("En blanc, le son. En framboise, depuis le haut, la réduction en cours : plus elle descend, plus Unring baisse cette fréquence (échelle à droite). Zones rouges : "
                    "fréquences qui dépassent souvent de leurs voisines, en moyenne sur 3 s. "
                    "Glisse les poignées pour la plage, glisse l'intérieur pour la déplacer, double-clic sur une zone rouge pour y caler la plage."));
}

juce::Rectangle<float> SpectrumView::plot() const
{
    return getLocalBounds().toFloat().reduced (24.0f, 0).withTrimmedTop (34.0f).withTrimmedBottom (32.0f);
}

float SpectrumView::xOf (float hz) const
{
    auto p = plot();
    return p.getX() + std::log (hz / 20.0f) / std::log (1000.0f) * p.getWidth();
}

float SpectrumView::hzOf (float x) const
{
    auto p = plot();
    return 20.0f * std::pow (1000.0f, (x - p.getX()) / p.getWidth());
}

float SpectrumView::sample (const std::atomic<float>* arr, float hz) const
{
    const int bins = proc.engine.displayBins.load();
    const float bw = proc.engine.displayBinHz.load();
    if (bins < 2 || bw <= 0) return 0.0f;
    const float kf = hz / bw;
    int k0 = (int) kf;
    float fr0 = kf - (float) k0;
    if (k0 >= bins - 1) { k0 = bins - 2; fr0 = 1.0f; }
    return arr[k0].load (std::memory_order_relaxed) * (1.0f - fr0) + arr[k0 + 1].load (std::memory_order_relaxed) * fr0;
}

float SpectrumView::lo() const { return proc.apvts.getRawParameterValue ("lo")->load(); }
float SpectrumView::hi() const { return proc.apvts.getRawParameterValue ("hi")->load(); }

void SpectrumView::setHz (const char* id, float hz)
{
    if (auto* prm = proc.apvts.getParameter (id))
        prm->setValueNotifyingHost (prm->convertTo0to1 (juce::jlimit (20.0f, 20000.0f, hz)));
}

int SpectrumView::hit (float x) const
{
    const float xl = xOf (lo()), xh = xOf (hi());
    if (std::abs (x - xl) < 9.0f) return 1;
    if (std::abs (x - xh) < 9.0f) return 2;
    if (x > xl && x < xh) return 3;
    return 0;
}

void SpectrumView::mouseMove (const juce::MouseEvent& e)
{
    const int h = plot().expanded (9.0f, 0).contains (e.position) ? hit (e.position.x) : 0;
    setMouseCursor (h == 1 || h == 2 ? juce::MouseCursor::LeftRightResizeCursor
                  : h == 3          ? juce::MouseCursor::DraggingHandCursor
                                    : juce::MouseCursor::NormalCursor);
}

void SpectrumView::mouseDown (const juce::MouseEvent& e)
{
    drag = 0;
    if (e.getNumberOfClicks() > 1 || ! plot().expanded (9.0f, 0).contains (e.position)) return;
    drag = hit (e.position.x);
    dragX0 = e.position.x; lo0 = lo(); hi0 = hi();
    if (drag == 1 || drag == 3) proc.apvts.getParameter ("lo")->beginChangeGesture();
    if (drag == 2 || drag == 3) proc.apvts.getParameter ("hi")->beginChangeGesture();
}

void SpectrumView::mouseDrag (const juce::MouseEvent& e)
{
    auto p = plot();
    const float x = juce::jlimit (p.getX(), p.getRight(), e.position.x);
    if (drag == 1) setHz ("lo", juce::jmin (hzOf (x), hi() * 0.9f));
    else if (drag == 2) setHz ("hi", juce::jmax (hzOf (x), lo() * 1.1f));
    else if (drag == 3)
    {
        const float ratio = std::pow (1000.0f, (e.position.x - dragX0) / p.getWidth());
        const float nl = lo0 * ratio, nh = hi0 * ratio;
        if (nl >= 20.0f && nh <= 20000.0f) { setHz ("lo", nl); setHz ("hi", nh); }
    }
}

void SpectrumView::mouseUp (const juce::MouseEvent&)
{
    if (drag == 1 || drag == 3) proc.apvts.getParameter ("lo")->endChangeGesture();
    if (drag == 2 || drag == 3) proc.apvts.getParameter ("hi")->endChangeGesture();
    drag = 0;
}

void SpectrumView::mouseDoubleClick (const juce::MouseEvent& e)
{
    // double-click on a red zone: the range snaps to it
    const int bins = proc.engine.displayBins.load();
    const float bw = proc.engine.displayBinHz.load();
    if (bins < 4 || bw <= 0 || ! plot().contains (e.position)) return;
    const auto* risk = proc.engine.dispRisk;
    const int kc = juce::jlimit (1, bins - 2, (int) std::lround (hzOf (e.position.x) / bw));
    if (risk[kc].load() <= riskShow) return;
    int ka = kc, kb = kc;
    while (ka > 1 && risk[ka - 1].load() > riskShow * 0.5f) --ka;
    while (kb < bins - 2 && risk[kb + 1].load() > riskShow * 0.5f) ++kb;
    const float nl = juce::jmax (20.0f, (float) ka * bw * 0.89f);
    const float nh = juce::jmin (20000.0f, juce::jmax ((float) kb * bw * 1.12f, nl * 1.1f));
    for (auto* id : { "lo", "hi" }) proc.apvts.getParameter (id)->beginChangeGesture();
    // order matters: never let lo pass hi on the way
    if (nl > hi()) { setHz ("hi", nh); setHz ("lo", nl); }
    else { setHz ("lo", nl); setHz ("hi", nh); }
    for (auto* id : { "lo", "hi" }) proc.apvts.getParameter (id)->endChangeGesture();
}

void SpectrumView::paint (juce::Graphics& g)
{
    using namespace juce;
    ui::drawPanel (g, getLocalBounds());
    const auto p = plot();
    auto& e = proc.engine;

    for (auto [hz, txt] : { std::pair<float, const char*> { 50.0f, "50" }, { 100.0f, "100" }, { 200.0f, "200" }, { 500.0f, "500" }, { 1000.0f, "1k" },
                            { 2000.0f, "2k" }, { 5000.0f, "5k" }, { 10000.0f, "10k" } })
        ui::text (g, txt, { xOf (hz) - 20.0f, p.getBottom() + 7.0f, 40.0f, 16.0f }, 12.0f, 1, Justification::centred);

    // range
    const float xl = xOf (lo()), xh = xOf (hi());
    g.setColour (Colours::white.withAlpha (0.35f));
    g.fillRect (Rectangle<float> (xl, p.getY(), xh - xl, p.getHeight()));

    // resonance zones
    float rmax = 0, fmax = 0;
    for (float x = p.getX(); x < p.getRight(); x += 1.0f)
    {
        const float hz = hzOf (x), risk = sample (e.dispRisk, hz);
        if (risk > riskShow)
        {
            g.setColour (red.withAlpha (jmin (0.45f, risk * 0.7f)));
            g.fillRect (x, p.getY(), 1.0f, p.getHeight());
        }
        if (risk > rmax) { rmax = risk; fmax = hz; }
    }

    // the sound, in the background
    Path in;
    in.startNewSubPath (p.getX(), p.getBottom());
    for (float x = p.getX(); x <= p.getRight(); x += 1.0f)
        in.lineTo (x, p.getBottom() - jlimit (0.0f, 1.0f, 1.0f + sample (e.dispMag, hzOf (x)) / 90.0f) * p.getHeight() * 0.72f);
    in.lineTo (p.getRight(), p.getBottom()); in.closeSubPath();
    g.setColour (Colours::white.withAlpha (0.55f));
    g.fillPath (in);

    // the reduction, in front: it hangs from the top, on its own scale (the whole height is 12 or 24 dB)
    const float full = proc.apvts.getRawParameterValue ("depth")->load() > 12.0f ? 24.0f : 12.0f;
    for (int k = 1; k < 4; ++k)
    {
        const float y = p.getY() + p.getHeight() * (float) k / 4.0f;
        g.setColour (ui::ink.withAlpha (0.12f));
        g.fillRect (p.getX(), y, p.getWidth(), 1.0f);
        ui::text (g, fr ("\xe2\x88\x92") + String (roundToInt (full * (float) k / 4.0f)), { p.getRight() - 30.0f, y - 15.0f, 28.0f, 14.0f }, 11.0f, 1, Justification::centredRight);
    }
    Path cut, line;
    cut.startNewSubPath (p.getX(), p.getY());
    for (float x = p.getX(); x <= p.getRight(); x += 1.0f)
    {
        const float y = p.getY() + jlimit (0.0f, 1.0f, -sample (e.dispGR, hzOf (x)) / full) * p.getHeight();
        cut.lineTo (x, y);
        if (line.isEmpty()) line.startNewSubPath (x, y); else line.lineTo (x, y);
    }
    cut.lineTo (p.getRight(), p.getY()); cut.closeSubPath();
    g.setColour (ui::deep.withAlpha (0.78f));
    g.fillPath (cut);
    g.setColour (ui::deep);
    g.strokePath (line, PathStrokeType (2.5f, PathStrokeType::curved));

    // handles
    g.setColour (ui::charcoal);
    for (float x : { xl, xh }) g.fillRoundedRectangle (x - 5.0f, p.getY(), 10.0f, p.getHeight(), 5.0f);

    ui::text (g, "plage " + freqText (lo()) + fr (" \xe2\x80\x93 ") + freqText (hi()), { p.getX() - 10.0f, 8.0f, 300.0f, 20.0f }, 14.0f, 2);
    if (rmax > riskShow)
        ui::text (g, fr ("ça résonne vers ") + freqText (fmax) + fr (" · double-clic pour y caler la plage"),
                  { p.getRight() - 440.0f, 8.0f, 450.0f, 20.0f }, 14.0f, 1, Justification::centredRight);
}

// ================================================================ view
UnringView::UnringView (UnringProcessor& p) : proc (p), spectrum (p)
{
    setLookAndFeel (&lnf);

    for (int i = 0; i < 2; ++i)
    {
        widthBtn[i].setButtonText (fr (widthName[i]));
        widthBtn[i].setTooltip (fr (widthTip[i]));
        widthBtn[i].onClick = [this, i] { setParam ("width", (float) i); };
        addAndMakeVisible (widthBtn[i]);
        excessBtn[i].setButtonText (excessName[i]);
        excessBtn[i].setTooltip (fr (excessTip[i]));
        excessBtn[i].onClick = [this, i] { setParam ("excess", (float) i); };
        addAndMakeVisible (excessBtn[i]);
        engineBtn[i].setButtonText (engineName[i]);
        engineBtn[i].setTooltip (fr (engineTip[i]));
        engineBtn[i].onClick = [this, i] { setParam ("engine", (float) i); };
        addAndMakeVisible (engineBtn[i]);
    }
    for (int i = 0; i < 4; ++i)
    {
        chanBtn[i].setButtonText (fr (chanName[i]));
        chanBtn[i].setTooltip (fr (chanTip[i]));
        chanBtn[i].onClick = [this, i] { setParam ("channels", (float) i); };
        addAndMakeVisible (chanBtn[i]);
    }

    bypassBtn.setClickingTogglesState (true);
    bypassBtn.setColour (juce::TextButton::buttonOnColourId, ui::deep);
    bypassBtn.setColour (juce::TextButton::textColourOnId, juce::Colours::white);
    bypassBtn.setTooltip (fr ("Bypass : signal d'origine, latence compensée et sans clic."));
    addAndMakeVisible (bypassBtn);
    bypassAtt = std::make_unique<ButtonAtt> (proc.apvts, "bypass", bypassBtn);

    tipsBtn.setButtonText ("tips");
    tipsBtn.setTooltip (fr ("Affiche les info-bulles."));
    addAndMakeVisible (tipsBtn);
    tipsAtt = std::make_unique<ButtonAtt> (proc.apvts, "tips", tipsBtn);

    for (auto* k : { &sensKnob, &ringKnob, &releaseKnob, &depthKnob })
    {
        k->setRotaryParameters (juce::MathConstants<float>::pi * -0.75f, juce::MathConstants<float>::pi * 0.75f, true);
        k->setMouseDragSensitivity (220);
        k->setVelocityBasedMode (false);
        k->onValueChange = [this] { repaint(); };
        addAndMakeVisible (*k);
    }
    sensKnob.setTooltip (fr (sensTip));
    sensAtt = std::make_unique<SliderAtt> (proc.apvts, "sens", sensKnob);
    sensKnob.setDoubleClickReturnValue (true, 50.0);
    ringKnob.setTooltip (fr (ringTip));
    ringAtt = std::make_unique<SliderAtt> (proc.apvts, "ring", ringKnob);
    ringKnob.setDoubleClickReturnValue (true, 30.0);
    releaseKnob.setTooltip (fr (releaseTip));
    releaseAtt = std::make_unique<SliderAtt> (proc.apvts, "release", releaseKnob);
    releaseKnob.setDoubleClickReturnValue (true, 200.0);
    depthKnob.setTooltip (fr ("Profondeur : réduction maximale, en dB. Quoi qu'il arrive, Unring ne retire jamais plus que cette valeur."));
    depthAtt = std::make_unique<SliderAtt> (proc.apvts, "depth", depthKnob);
    depthKnob.setDoubleClickReturnValue (true, 9.0);

    deltaBtn.setButtonText ("delta");
    deltaBtn.setTooltip (fr ("N'écoute que ce qui est retiré. Tu dois entendre la résonance, pas le corps du son."));
    addAndMakeVisible (deltaBtn);
    deltaAtt = std::make_unique<ButtonAtt> (proc.apvts, "delta", deltaBtn);

    addAndMakeVisible (spectrum);

    setOpaque (true);
    setSize (baseW, baseH);
    startTimerHz (30);
}

UnringView::~UnringView()
{
    stopTimer();
    tooltipWindow.reset();
    setLookAndFeel (nullptr);
}

void UnringView::setParam (const juce::String& id, float value)
{
    if (auto* prm = proc.apvts.getParameter (id))
    {
        prm->beginChangeGesture();
        prm->setValueNotifyingHost (prm->convertTo0to1 (value));
        prm->endChangeGesture();
    }
}

float UnringView::param (const juce::String& id) const { return proc.apvts.getRawParameterValue (id)->load(); }

juce::String UnringView::paramText (const juce::String& id) const
{
    if (auto* prm = proc.apvts.getParameter (id)) return prm->getCurrentValueAsText();
    return {};
}

void UnringView::resized()
{
    ui::placeTopBar (baseW, {}, nullptr, { &bypassBtn, &tipsBtn });
    bypassBtn.setTopLeftPosition (bypassBtn.getX(), 41);
    tipsBtn.setTopLeftPosition (tipsBtn.getX(), 41);

    widthTrack = ui::placeSegment ({ &widthBtn[0], &widthBtn[1] }, 252, 41);
    chanTrack = ui::placeSegment ({ &chanBtn[0], &chanBtn[1], &chanBtn[2], &chanBtn[3] }, widthTrack.getRight() + 24, 41);

    spectrum.setBounds (20, 100, 720, 246);

    ui::placeKnob (sensKnob, 80, 420, 30);
    ui::placeKnob (ringKnob, 196, 420, 30);
    ui::placeKnob (releaseKnob, 312, 420, 30);
    ui::placeKnob (depthKnob, 428, 420, 30);
    excessTrack = ui::placeSegment ({ &excessBtn[0], &excessBtn[1] }, 500, 404);
    engineTrack = ui::placeSegment ({ &engineBtn[0], &engineBtn[1] }, excessTrack.getRight() + 20, 404);
    deltaTrack = ui::placeSegment ({ &deltaBtn }, 900 - ui::pillWidth (deltaBtn), 404);
}

void UnringView::timerCallback()
{
    const int ch = juce::jlimit (0, 3, (int) param ("channels"));
    for (int i = 0; i < 4; ++i) chanBtn[i].setToggleState (i == ch, juce::dontSendNotification);
    for (int i = 0; i < 2; ++i)
    {
        widthBtn[i].setToggleState (i == (int) param ("width"), juce::dontSendNotification);
        excessBtn[i].setToggleState (i == (int) param ("excess"), juce::dontSendNotification);
        // diffuse needs the spectral engine
        engineBtn[i].setToggleState (i == (param ("excess") > 0.5f ? 1 : (int) param ("engine")), juce::dontSendNotification);
    }

    const bool tips = param ("tips") > 0.5f;
    if (tips && tooltipWindow == nullptr) tooltipWindow = std::make_unique<juce::TooltipWindow> (this, 600);
    else if (! tips && tooltipWindow != nullptr) tooltipWindow.reset();

    grShown = std::max (proc.engine.grNowDb.load(), grShown * 0.8f);
    spectrum.repaint();
    repaint (grPanel);
}

void UnringView::mouseDown (const juce::MouseEvent& e)
{
    if (grPanel.contains (e.getPosition())) proc.engine.resetMax = true;
}

// Gain reduction: the deepest cut right now and where it is, the held maximum; one LED per 1.5 dB
void UnringView::drawMeter (juce::Graphics& g)
{
    using namespace juce;
    ui::drawPanel (g, grPanel);
    auto& e = proc.engine;
    const float mx = e.grMaxDb.load();
    constexpr int leds = 16;
    const float x = (float) grPanel.getX() + 16, top = (float) grPanel.getY() + 16, pitch = ((float) grPanel.getHeight() - 32.0f) / (float) leds;
    for (int k = 0; k < leds; ++k)
    {
        const float at = 1.5f * (float) k + 0.5f;
        const bool lit = grShown >= at, held = ! lit && mx >= at && mx < at + 1.5f;
        g.setColour (lit ? ui::deep : held ? ui::deep.withAlpha (0.5f) : ui::off);
        g.fillRoundedRectangle (x, top + (float) k * pitch, 26.0f, pitch - 4.0f, (pitch - 4.0f) * 0.5f);
    }
    auto db = [] (float v) { return v < 0.05f ? String ("0") : fr ("\xe2\x88\x92") + String (v, 1).replaceCharacter ('.', ','); };
    const float tx = x + 38, w = 92;
    ui::text (g, fr ("réduction"), { tx, 114, w, 18 }, 13.0f, 1);
    ui::text (g, db (grShown), { tx, 131, w, 34 }, 28.0f, 2);
    ui::text (g, grShown > 0.3f ? "dB, " + freqText (e.grNowHz.load()) : String ("dB"), { tx, 165, w + 6, 18 }, 12.0f, 1);
    ui::text (g, "max", { tx, 286, w, 18 }, 13.0f, 1, Justification::centredLeft, ui::deep);
    ui::text (g, db (mx), { tx, 302, w, 28 }, 21.0f, 2, Justification::centredLeft, ui::deep);
}

void UnringView::paint (juce::Graphics& g)
{
    ui::drawBackground (g, getLocalBounds().toFloat());
    ui::wordmark (g, "unring", 6);
    ui::segment (g, chanTrack, "canaux");

    ui::knobCaption (g, sensKnob, fr ("sensibilité"), paramText ("sens"));
    ui::knobCaption (g, ringKnob, "ring", paramText ("ring"));
    ui::knobCaption (g, releaseKnob, "release", paramText ("release"));
    drawMeter (g);
    ui::knobCaption (g, depthKnob, "profondeur", paramText ("depth"));
    ui::segment (g, widthTrack, "mode");
    ui::segment (g, excessTrack, fr ("ce qui dépasse"));
    ui::segment (g, engineTrack, "moteur");
    ui::segment (g, deltaTrack, fr ("écoute"), false);
}
