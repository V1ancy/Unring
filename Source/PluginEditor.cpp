#include "PluginEditor.h"

namespace
{
using ui::fr;

const char* detName[3] = { "ring", "de-ess", "tame" };
const char* detTip[3] = {
    "Ring. Limite la durée des résonances étroites : un pic peut sonner librement sur l'attaque, puis il est atténué "
    "s'il traîne au-delà du temps Ring. Pour les modes de pièce, les sifflements de micro, le ring d'une caisse claire. "
    "Le caractère (baffle, caisse) reste, parce qu'il est bref.",
    "De-ess. Compare l'énergie de la plage au reste du spectre et baisse toute la plage quand elle domine, jusqu'au seuil. "
    "Pour les sifflantes : règle la plage vers 4,5 à 10 kHz. Un peu de Diffuse adoucit sans zézaiement.",
    "Tame. Correction lente des bosses larges du timbre (honk, harshness), par rapport à la propre courbe de la source "
    "lissée sur une octave et demie : la pente générale et le caractère restent. Ne touche pas les résonances étroites (mode Ring)."
};
const char* srcName[2] = { "mix", "solo" };
const char* srcTip[2] = {
    "Mix : chaque fréquence est comparée à la moyenne de sa bande. Pour les mix, les bus et tout ce qui joue plusieurs sons à la fois.",
    "Solo : chaque pic est comparé aux pics voisins. Pour une voix ou un instrument seul : ses harmoniques ne sont plus prises pour des "
    "résonances, seule celle qui dépasse des autres est traitée. Agit sur Ring et sur les zones rouges."
};
const char* chanName[4] = { "stéréo", "mid", "side", "m+s" };
const char* chanTip[4] = {
    "Stéréo liée : même correction sur les deux canaux, détectée sur l'ensemble.",
    "Ne traite que le centre (mid). Le side passe intact.",
    "Ne traite que les côtés (side). Le mid passe intact.",
    "Traite le mid et le side séparément, chacun avec sa propre détection."
};
const char* ctxTip[3] = {
    "Ring : temps pendant lequel une résonance peut sonner librement après une attaque. Au-delà, elle perd 20 dB par durée Ring, "
    "dans la limite de la profondeur. Court : plus sec. Long : ne vise que ce qui traîne vraiment.",
    "Seuil : niveau de la plage par rapport au reste du spectre au-dessus duquel le de-esser agit. Plus bas : plus de sifflantes traitées.",
    "Vitesse : vitesse à laquelle Tame suit le timbre. Lent : correction stable, comme un EQ. Rapide : suit le jeu note à note. 30 à 60 ms : réagit coup par coup sur une batterie ou un mix percussif."
};

const juce::Colour red (0xffe0122f);   // resonance zones
}

// ================================================================ look
void UnringLook::drawLinearSlider (juce::Graphics& g, int x, int y, int w, int h, float pos, float, float,
                                   juce::Slider::SliderStyle, juce::Slider& s)
{
    using namespace juce;
    // the whole width of the component, whatever margin JUCE keeps for its own thumb
    ignoreUnused (x, y, w, h, pos);
    const auto track = s.getLocalBounds().toFloat().withSizeKeepingCentre ((float) s.getWidth(), 30.0f);
    g.setColour (Colours::white.withAlpha (0.40f));
    g.fillRoundedRectangle (track, 15.0f);
    const float t = (float) s.valueToProportionOfLength (s.getValue());
    g.setColour (s.isMouseOverOrDragging() ? ui::charcoal.brighter (0.12f) : ui::charcoal);
    g.fillRoundedRectangle (track.getX() + 4.0f + (track.getWidth() - 52.0f) * t, track.getY() + 4.0f, 44.0f, 22.0f, 11.0f);
}

// ================================================================ spectrum
SpectrumView::SpectrumView (UnringProcessor& p) : proc (p)
{
    setTooltip (fr ("Spectre reçu (blanc) et ce qu'il en reste (framboise) : le blanc qui dépasse est ce qui est retiré. Zones rouges : "
                    "fréquences qui résonnent souvent plus longtemps que le temps Ring, en moyenne sur 3 s. "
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

    // what comes in, in white, and what is left of it, in the plugin's colour: the white showing above is what is removed
    Path in, kept;
    in.startNewSubPath (p.getX(), p.getBottom());
    kept.startNewSubPath (p.getX(), p.getBottom());
    for (float x = p.getX(); x <= p.getRight(); x += 1.0f)
    {
        const float hz = hzOf (x), db = sample (e.dispMag, hz), gr = jmin (0.0f, sample (e.dispGR, hz));
        in.lineTo   (x, p.getY() + jlimit (0.0f, 1.0f, -db / 90.0f) * p.getHeight());
        kept.lineTo (x, p.getY() + jlimit (0.0f, 1.0f, -(db + gr) / 90.0f) * p.getHeight());
    }
    in.lineTo (p.getRight(), p.getBottom());   in.closeSubPath();
    kept.lineTo (p.getRight(), p.getBottom()); kept.closeSubPath();
    g.setColour (Colours::white.withAlpha (0.88f));
    g.fillPath (in);
    g.setColour (ui::deep);
    g.fillPath (kept);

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

    for (int i = 0; i < 3; ++i)
    {
        detBtn[i].setButtonText (detName[i]);
        detBtn[i].setTooltip (fr (detTip[i]));
        detBtn[i].onClick = [this, i] { setParam ("detector", (float) i); };
        addAndMakeVisible (detBtn[i]);
    }
    for (int i = 0; i < 2; ++i)
    {
        srcBtn[i].setButtonText (srcName[i]);
        srcBtn[i].setTooltip (fr (srcTip[i]));
        srcBtn[i].onClick = [this, i] { setParam ("source", (float) i); };
        addAndMakeVisible (srcBtn[i]);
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

    for (auto* k : { &ctxKnob, &depthKnob })
    {
        k->setRotaryParameters (juce::MathConstants<float>::pi * -0.75f, juce::MathConstants<float>::pi * 0.75f, true);
        k->setMouseDragSensitivity (220);
        k->setVelocityBasedMode (false);
        k->onValueChange = [this] { repaint(); };
        addAndMakeVisible (*k);
    }
    depthKnob.setTooltip (fr ("Profondeur : réduction maximale, en dB. Quoi qu'il arrive, Unring ne retire jamais plus que cette valeur."));
    depthAtt = std::make_unique<SliderAtt> (proc.apvts, "depth", depthKnob);
    depthKnob.setDoubleClickReturnValue (true, 9.0);

    diffuseFader.setTooltip (fr ("Couper / Diffuser : ce qui dépasse est atténué (couper) ou réinjecté avec une phase aléatoire (diffuser), "
                                 "qui émousse la résonance sans retirer d'énergie. Entre les deux, un mélange."));
    diffuseFader.setMouseDragSensitivity (220);
    addAndMakeVisible (diffuseFader);
    diffuseAtt = std::make_unique<SliderAtt> (proc.apvts, "diffuse", diffuseFader);
    diffuseFader.setDoubleClickReturnValue (true, 0.0);

    deltaBtn.setButtonText ("delta");
    deltaBtn.setTooltip (fr ("N'écoute que ce qui est retiré. Tu dois entendre la résonance, le honk ou la sifflante, pas le corps du son."));
    addAndMakeVisible (deltaBtn);
    deltaAtt = std::make_unique<ButtonAtt> (proc.apvts, "delta", deltaBtn);

    addAndMakeVisible (spectrum);

    attachContextKnob (juce::jlimit (0, 2, (int) param ("detector")));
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

void UnringView::attachContextKnob (int det)
{
    static const char* ids[3] = { "ring", "deessthr", "speed" };
    static const char* titles[3] = { "ring", "seuil", "vitesse" };
    static const double defaults[3] = { 60.0, -8.0, 800.0 };
    ctxAtt.reset();
    ctxDetector = det;
    ctxId = ids[det];
    ctxTitle = titles[det];
    ctxAtt = std::make_unique<SliderAtt> (proc.apvts, ctxId, ctxKnob);
    ctxKnob.setDoubleClickReturnValue (true, defaults[det]);
    ctxKnob.setTooltip (fr (ctxTip[det]));
    repaint();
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

    detTrack  = ui::placeSegment ({ &detBtn[0], &detBtn[1], &detBtn[2] }, 232, 41);
    srcTrack  = ui::placeSegment ({ &srcBtn[0], &srcBtn[1] }, detTrack.getRight() + 22, 41);
    chanTrack = ui::placeSegment ({ &chanBtn[0], &chanBtn[1], &chanBtn[2], &chanBtn[3] }, srcTrack.getRight() + 22, 41);

    spectrum.setBounds (20, 100, 880, 246);

    ui::placeKnob (ctxKnob, 80, 420, 30);
    ui::placeKnob (depthKnob, 200, 420, 30);
    diffuseFader.setBounds (310, 404, 380, 30);
    deltaTrack = ui::placeSegment ({ &deltaBtn }, 740, 404);
}

void UnringView::timerCallback()
{
    const int det = juce::jlimit (0, 2, (int) param ("detector")), ch = juce::jlimit (0, 3, (int) param ("channels"));
    for (int i = 0; i < 3; ++i) detBtn[i].setToggleState (i == det, juce::dontSendNotification);
    for (int i = 0; i < 4; ++i) chanBtn[i].setToggleState (i == ch, juce::dontSendNotification);
    const int src = juce::jlimit (0, 1, (int) param ("source"));
    for (int i = 0; i < 2; ++i) srcBtn[i].setToggleState (i == src, juce::dontSendNotification);
    if (det != ctxDetector) attachContextKnob (det);

    const bool tips = param ("tips") > 0.5f;
    if (tips && tooltipWindow == nullptr) tooltipWindow = std::make_unique<juce::TooltipWindow> (this, 600);
    else if (! tips && tooltipWindow != nullptr) tooltipWindow.reset();

    spectrum.repaint();
}

void UnringView::paint (juce::Graphics& g)
{
    ui::drawBackground (g, getLocalBounds().toFloat());
    ui::wordmark (g, "unring", 6);
    ui::segment (g, detTrack, fr ("détecteur"));
    ui::segment (g, srcTrack, "source");
    ui::segment (g, chanTrack, "canaux");

    ui::knobCaption (g, ctxKnob, ctxTitle, paramText (ctxId));
    ui::knobCaption (g, depthKnob, "profondeur", paramText ("depth"));
    const auto f = diffuseFader.getBounds().toFloat();
    ui::text (g, fr ("excès"), { f.getX() + 4, f.getY() - 23, 100, 18 }, 13.0f, 2);
    ui::text (g, "couper", { f.getX() + 4, f.getBottom() + 4, 100, 18 }, 13.0f);
    ui::text (g, "diffuser", { f.getRight() - 104, f.getBottom() + 4, 100, 18 }, 13.0f, 1, juce::Justification::centredRight);
    ui::segment (g, deltaTrack, fr ("écoute"), false);
}
