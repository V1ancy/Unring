#include "PluginEditor.h"

namespace
{
juce::String fr (const char* s) { return juce::String::fromUTF8 (s); }

const char* detName[3] = { "Ring", "De-ess", "Tame" };
const char* detTip[3] = {
    "Ring. Limite la durée des résonances étroites : un pic peut sonner librement sur l'attaque, puis il est atténué "
    "s'il traîne au-delà du temps Ring. Pour les modes de pièce, les sifflements de micro, le ring d'une caisse claire. "
    "Le caractère (baffle, caisse) reste, parce qu'il est bref.",
    "De-ess. Compare l'énergie de la plage au reste du spectre et baisse toute la plage quand elle domine, jusqu'au seuil. "
    "Pour les sifflantes : règle la plage vers 4,5 à 10 kHz. Un peu de Diffuse adoucit sans zézaiement.",
    "Tame. Correction lente des bosses larges du timbre (honk, harshness), par rapport à la propre courbe de la source "
    "lissée sur une octave et demie : la pente générale et le caractère restent. Ne touche pas les résonances étroites (mode Ring)."
};
const char* srcName[2] = { "Mix", "Solo" };
const char* srcTip[2] = {
    "Mix : chaque fréquence est comparée à la moyenne de sa bande. Pour les mix, les bus et tout ce qui joue plusieurs sons à la fois.",
    "Solo : chaque pic est comparé aux pics voisins. Pour une voix ou un instrument seul : ses harmoniques ne sont plus prises pour des "
    "résonances, seule celle qui dépasse des autres est traitée. Agit sur Ring et sur les zones rouges."
};
const char* chanName[4] = { "Stereo", "Mid", "Side", "M+S" };
const char* chanTip[4] = {
    "Stéréo liée : même correction sur les deux canaux, détectée sur l'ensemble.",
    "Ne traite que le centre (mid). Le side passe intact.",
    "Ne traite que les côtés (side). Le mid passe intact.",
    "Traite le mid et le side séparément, chacun avec sa propre détection."
};
const char* ctxTip[3] = {
    "Ring : temps pendant lequel une résonance peut sonner librement après une attaque. Au-delà, elle perd 20 dB par durée Ring, "
    "dans la limite de Depth. Court : plus sec. Long : ne vise que ce qui traîne vraiment.",
    "Threshold : niveau de la plage par rapport au reste du spectre au-dessus duquel le de-esser agit. Plus bas : plus de sifflantes traitées.",
    "Speed : vitesse à laquelle Tame suit le timbre. Lent : correction stable, comme un EQ. Rapide : suit le jeu note à note."
};

void caption (juce::Graphics& g, juce::Rectangle<int> r, const juce::String& text)
{
    const auto f = ui::font (9.5f, 3, 0.18f);
    const int w = (int) std::ceil (juce::GlyphArrangement::getStringWidth (f, text));
    g.setColour (ui::sub);
    g.setFont (f);
    g.drawText (text, r.getX(), r.getY(), w + 2, 14, juce::Justification::centredLeft);
    g.setColour (ui::lineSoft);
    g.drawHorizontalLine (r.getY() + 7, (float) (r.getX() + w + 8), (float) r.getRight());
}
}

// ================================================================ look
void UnringLook::drawLinearSlider (juce::Graphics& g, int x, int y, int w, int h, float pos, float, float,
                                   juce::Slider::SliderStyle, juce::Slider&)
{
    using namespace juce;
    const float cy = (float) y + (float) h * 0.5f;
    auto groove = Rectangle<float> ((float) x + 6.0f, cy - 2.5f, (float) w - 12.0f, 5.0f);
    g.setColour (Colours::white.withAlpha (0.55f));
    g.drawRoundedRectangle (groove.translated (0, 1.0f), 2.5f, 1.0f);
    g.setColour (ui::disp);
    g.fillRoundedRectangle (groove, 2.5f);
    g.setColour (ui::amber.withAlpha (0.85f));
    g.fillRoundedRectangle (groove.withRight (jmax (groove.getX(), pos)), 2.5f);

    for (int i = 0; i <= 4; ++i)                                                 // engraved ticks
    {
        const float tx = groove.getX() + groove.getWidth() * (float) i / 4.0f;
        g.setColour (i == 0 || i == 4 ? ui::sub : ui::faint);
        g.drawLine (tx, cy - 13.0f, tx, cy - 8.0f, 1.0f);
    }

    auto cap = Rectangle<float> (14.0f, 28.0f).withCentre ({ pos, cy });
    g.setColour (Colours::black.withAlpha (0.28f));
    g.fillRoundedRectangle (cap.translated (0, 1.8f), 3.0f);
    g.setGradientFill (ColourGradient (Colour (0xff4d4d51), cap.getX(), cap.getY(), Colour (0xff1b1b1d), cap.getX(), cap.getBottom(), false));
    g.fillRoundedRectangle (cap, 3.0f);
    g.setColour (ui::dispInk);
    g.drawLine (pos, cap.getY() + 5.0f, pos, cap.getBottom() - 5.0f, 2.0f);
}

// ================================================================ spectrum
SpectrumView::SpectrumView (UnringProcessor& p) : proc (p)
{
    setTooltip (fr ("Spectre (crème), plage traitée (bleu), réduction en cours (ambre, depuis le haut) et zones rouges : "
                    "fréquences qui résonnent souvent plus longtemps que le temps Ring, en moyenne sur 3 s. "
                    "Glisse les poignées pour la plage, glisse l'intérieur pour la déplacer, double-clic sur une zone rouge pour y caler la plage."));
}

juce::Rectangle<float> SpectrumView::plot() const
{
    return getLocalBounds().toFloat().reduced (12.0f, 0).withTrimmedTop (10.0f).withTrimmedBottom (24.0f);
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
    if (std::abs (x - xl) < 7.0f) return 1;
    if (std::abs (x - xh) < 7.0f) return 2;
    if (x > xl && x < xh) return 3;
    return 0;
}

void SpectrumView::mouseMove (const juce::MouseEvent& e)
{
    const int h = plot().expanded (6.0f, 0).contains (e.position) ? hit (e.position.x) : 0;
    setMouseCursor (h == 1 || h == 2 ? juce::MouseCursor::LeftRightResizeCursor
                  : h == 3          ? juce::MouseCursor::DraggingHandCursor
                                    : juce::MouseCursor::NormalCursor);
}

void SpectrumView::mouseDown (const juce::MouseEvent& e)
{
    drag = 0;
    if (e.getNumberOfClicks() > 1 || ! plot().expanded (6.0f, 0).contains (e.position)) return;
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
    auto b = getLocalBounds().toFloat();
    ui::drawDisplay (g, b, 4.0f);
    auto p = plot();
    auto& e = proc.engine;

    // grid
    for (float d = 10.0f; d <= 10000.0f; d *= 10.0f)
    {
        if (d >= 100.0f)
        {
            g.setColour (ui::dispLine.brighter (0.15f));
            g.drawVerticalLine ((int) xOf (d), p.getY(), p.getBottom());
        }
        g.setColour (ui::dispLine.withAlpha (0.6f));
        for (float m : { 2.0f, 5.0f })
            if (d * m <= 20000.0f && d * m >= 20.0f) g.drawVerticalLine ((int) xOf (d * m), p.getY(), p.getBottom());
    }
    for (int db = 24; db <= 72; db += 24)
        g.drawHorizontalLine ((int) (p.getY() + (float) db / 90.0f * p.getHeight()), p.getX(), p.getRight());
    g.setColour (ui::dispSub);
    g.setFont (ui::font (9.5f, 2));
    for (auto [hz, txt] : { std::pair<float, const char*> { 100.0f, "100" }, { 1000.0f, "1k" }, { 10000.0f, "10k" } })
        g.drawText (txt, Rectangle<float> (xOf (hz) - 20.0f, p.getBottom() + 5.0f, 40.0f, 13.0f), Justification::centred);

    // range
    const float xl = xOf (lo()), xh = xOf (hi());
    g.setColour (ui::cool.withAlpha (0.13f));
    g.fillRect (Rectangle<float> (xl, p.getY(), xh - xl, p.getHeight()));

    // red zones
    float rmax = 0, fmax = 0;
    for (float x = p.getX(); x <= p.getRight(); x += 1.0f)
    {
        const float hz = hzOf (x), r = sample (e.dispRisk, hz);
        if (r > riskShow)
        {
            g.setColour (ui::warn.withAlpha (jmin (0.45f, r * 0.7f)));
            g.fillRect (x, p.getY(), 1.0f, p.getHeight());
        }
        if (r > rmax) { rmax = r; fmax = hz; }
    }

    // gain reduction, from the top
    g.setColour (ui::amber.withAlpha (0.6f));
    for (float x = p.getX(); x <= p.getRight(); x += 1.0f)
    {
        const float gr = sample (e.dispGR, hzOf (x));
        if (gr < -0.05f) g.fillRect (x, p.getY(), 1.0f, jmin (1.0f, -gr / 24.0f) * p.getHeight() * 0.6f);
    }

    // spectrum
    Path spec;
    bool first = true;
    for (float x = p.getX(); x <= p.getRight(); x += 1.0f)
    {
        const float db = sample (e.dispMag, hzOf (x));
        const float y = p.getY() + jlimit (0.0f, 1.0f, -db / 90.0f) * p.getHeight();
        if (first) { spec.startNewSubPath (x, y); first = false; } else spec.lineTo (x, y);
    }
    g.setColour (ui::dispInk.withAlpha (0.9f));
    g.strokePath (spec, PathStrokeType (1.2f));

    // handles
    g.setColour (ui::cool);
    for (float x : { xl, xh })
    {
        g.drawLine (x, p.getY(), x, p.getBottom(), 1.5f);
        g.fillRoundedRectangle (Rectangle<float> (9.0f, 16.0f).withCentre ({ x, p.getY() + 8.0f }), 2.0f);
    }
    if (rmax > riskShow)
    {
        g.setFont (ui::font (11.0f, 2));
        g.setColour (ui::warn);
        g.drawText (fr ("Zone : ") + freqText (fmax), Rectangle<float> (p.getX() + 8.0f, p.getY() + 4.0f, 200.0f, 14.0f),
                    Justification::centredLeft);
    }
}

// ================================================================ view
UnringView::UnringView (UnringProcessor& p) : proc (p), spectrum (p)
{
    setLookAndFeel (&lnf);

    for (int i = 0; i < 3; ++i)
    {
        detBtn[i].setButtonText (detName[i]);
        detBtn[i].setTooltip (fr (detTip[i]));
        detBtn[i].setConnectedEdges ((i > 0 ? juce::Button::ConnectedOnLeft : 0) | (i < 2 ? juce::Button::ConnectedOnRight : 0));
        detBtn[i].onClick = [this, i] { setParam ("detector", (float) i); };
        addAndMakeVisible (detBtn[i]);
    }
    for (int i = 0; i < 2; ++i)
    {
        srcBtn[i].setButtonText (srcName[i]);
        srcBtn[i].setTooltip (fr (srcTip[i]));
        srcBtn[i].setConnectedEdges (i == 0 ? juce::Button::ConnectedOnRight : juce::Button::ConnectedOnLeft);
        srcBtn[i].onClick = [this, i] { setParam ("source", (float) i); };
        addAndMakeVisible (srcBtn[i]);
    }
    for (int i = 0; i < 4; ++i)
    {
        chanBtn[i].setButtonText (chanName[i]);
        chanBtn[i].setTooltip (fr (chanTip[i]));
        chanBtn[i].setConnectedEdges ((i > 0 ? juce::Button::ConnectedOnLeft : 0) | (i < 3 ? juce::Button::ConnectedOnRight : 0));
        chanBtn[i].onClick = [this, i] { setParam ("channels", (float) i); };
        addAndMakeVisible (chanBtn[i]);
    }

    bypassBtn.setClickingTogglesState (true);
    bypassBtn.setColour (juce::TextButton::buttonOnColourId, ui::bypassOn);
    bypassBtn.setColour (juce::TextButton::textColourOnId, juce::Colours::white);
    bypassBtn.setTooltip (fr ("Bypass : signal d'origine, latence compensée et sans clic."));
    addAndMakeVisible (bypassBtn);
    bypassAtt = std::make_unique<ButtonAtt> (proc.apvts, "bypass", bypassBtn);

    tipsBtn.setButtonText ("Tips");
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
    depthKnob.setTooltip (fr ("Depth : réduction maximale, en dB. Quoi qu'il arrive, Unring ne retire jamais plus que cette valeur."));
    depthAtt = std::make_unique<SliderAtt> (proc.apvts, "depth", depthKnob);
    depthKnob.setDoubleClickReturnValue (true, 9.0);

    diffuseFader.setTooltip (fr ("Cut / Diffuse : ce qui dépasse est atténué (Cut) ou réinjecté avec une phase aléatoire (Diffuse), "
                                 "qui émousse la résonance sans retirer d'énergie. Entre les deux, un mélange."));
    diffuseFader.setMouseDragSensitivity (220);
    addAndMakeVisible (diffuseFader);
    diffuseAtt = std::make_unique<SliderAtt> (proc.apvts, "diffuse", diffuseFader);
    diffuseFader.setDoubleClickReturnValue (true, 0.0);

    deltaBtn.setButtonText ("Delta");
    deltaBtn.setTooltip (fr ("N'écoute que ce qui est retiré. Tu dois entendre la résonance, le honk ou la sifflante, pas le corps du son."));
    addAndMakeVisible (deltaBtn);
    deltaAtt = std::make_unique<ButtonAtt> (proc.apvts, "delta", deltaBtn);

    addAndMakeVisible (spectrum);

    attachContextKnob (juce::jlimit (0, 2, (int) param ("detector")));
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
    static const char* titles[3] = { "RING", "THRESHOLD", "SPEED" };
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
    // header (right to left)
    const int hy = 14, hh = 28;
    tipsBtn.setBounds (baseW - 20 - 54, hy, 54, hh);
    bypassBtn.setBounds (baseW - 20 - 54 - 12 - 78, hy, 78, hh);

    // 1-2: what to hunt, on which channels
    detectPanel = { 20, 70, 880, 96 };
    detCol = { 36, 100, 276, 14 };
    srcCol = { 336, 100, 168, 14 };
    chanCol = { 528, 100, 356, 14 };
    for (int i = 0; i < 3; ++i) detBtn[i].setBounds (detCol.getX() + i * 92, 122, 92, 28);
    for (int i = 0; i < 2; ++i) srcBtn[i].setBounds (srcCol.getX() + i * 84, 122, 84, 28);
    for (int i = 0; i < 4; ++i) chanBtn[i].setBounds (chanCol.getX() + i * 86, 122, 86, 28);

    // 3: where
    spectrumPanel = { 20, 178, 880, 254 };
    spectrum.setBounds (36, 204, 848, 214);

    // 4-7: when, how much, how, check
    treatPanel = { 20, 444, 880, 120 };
    ctxKnob.setBounds (66, 484, 60, 60);
    depthKnob.setBounds (186, 484, 60, 60);
    faderCol = { 296, 474, 400, 14 };
    diffuseFader.setBounds (faderCol.getX(), 496, faderCol.getWidth(), 36);
    deltaCol = { 728, 474, 156, 14 };
    deltaBtn.setBounds (deltaCol.getX(), 501, deltaCol.getWidth(), 26);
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
    repaint (treatPanel);
    repaint (spectrumPanel.withHeight (32));
}

void UnringView::drawPanel (juce::Graphics& g, juce::Rectangle<int> r, const juce::String& title, const juce::String& sub)
{
    auto rf = r.toFloat();
    g.setColour (ui::faceHi.withAlpha (0.55f));
    g.fillRoundedRectangle (rf, 5.0f);
    g.setColour (ui::line.withAlpha (0.75f));
    g.drawRoundedRectangle (rf.reduced (0.5f), 5.0f, 1.0f);
    g.setColour (juce::Colours::white.withAlpha (0.6f));
    g.drawLine (rf.getX() + 5.0f, rf.getY() + 1.5f, rf.getRight() - 5.0f, rf.getY() + 1.5f, 1.0f);

    g.setColour (ui::ink);
    g.setFont (ui::font (12.0f, 3, 0.22f));
    const int tx = r.getX() + 16, ty = r.getY() + 10;
    g.drawText (title, tx, ty, 300, 16, juce::Justification::centredLeft);
    if (sub.isNotEmpty())
    {
        const int tw = (int) std::ceil (juce::GlyphArrangement::getStringWidth (ui::font (12.0f, 3, 0.22f), title));
        g.setColour (ui::sub);
        g.setFont (ui::font (11.5f, 1));
        g.drawText (sub, tx + tw + 10, ty, 700, 16, juce::Justification::centredLeft);
    }
}

void UnringView::drawKnobCaption (juce::Graphics& g, const juce::Slider& k, const juce::String& title, const juce::String& paramId)
{
    auto b = k.getBounds();
    g.setColour (ui::sub);
    g.setFont (ui::font (10.0f, 3, 0.13f));
    g.drawText (title, b.getCentreX() - 60, b.getY() - 16, 120, 14, juce::Justification::centred);
    g.setColour (ui::ink);
    g.setFont (ui::font (12.0f, 2));
    g.drawText (paramText (paramId), b.getCentreX() - 60, b.getBottom() + 1, 120, 16, juce::Justification::centred);
}

void UnringView::paint (juce::Graphics& g)
{
    using namespace juce;
    g.setGradientFill (ColourGradient (Colour (0xffdedcd7), 0, 0, Colour (0xffd1cfca), 0, (float) baseH, false));
    g.fillAll();

    // header
    g.setColour (ui::ink);
    g.setFont (ui::font (15.0f, 3, 0.3f));
    g.drawText ("UNRING", 20, 14, 120, 28, Justification::centredLeft);
    const int tw = (int) std::ceil (GlyphArrangement::getStringWidth (ui::font (15.0f, 3, 0.3f), "UNRING"));
    g.setColour (ui::sub);
    g.setFont (ui::font (11.0f, 2));
    g.drawText ("Dietcoke audio", 20 + tw + 8, 15, 120, 28, Justification::centredLeft);
    g.setColour (ui::lineSoft);
    g.drawHorizontalLine (56, 20.0f, (float) baseW - 20.0f);
    g.setColour (Colours::white.withAlpha (0.6f));
    g.drawHorizontalLine (57, 20.0f, (float) baseW - 20.0f);

    drawPanel (g, detectPanel, fr ("DÉTECTION"));
    caption (g, detCol, fr ("DÉTECTEUR"));
    caption (g, srcCol, "SOURCE");
    caption (g, chanCol, "CANAUX");

    drawPanel (g, spectrumPanel, "SPECTRE", fr ("poignées : plage  ·  double-clic sur une zone rouge : y caler la plage"));
    g.setColour (ui::ink);
    g.setFont (ui::font (12.0f, 2));
    g.drawText (freqText (param ("lo")) + fr (" \xe2\x80\x93 ") + freqText (param ("hi")),
                spectrumPanel.getRight() - 236, spectrumPanel.getY() + 10, 220, 16, Justification::centredRight);

    drawPanel (g, treatPanel, "TRAITEMENT");
    drawKnobCaption (g, ctxKnob, ctxTitle, ctxId);
    drawKnobCaption (g, depthKnob, "DEPTH", "depth");
    caption (g, faderCol, fr ("EXCÈS"));
    g.setColour (ui::ink);
    g.setFont (ui::font (11.5f, 2));
    g.drawText ("Cut", faderCol.getX() + 2, 532, 80, 16, Justification::centredLeft);
    g.drawText ("Diffuse", faderCol.getRight() - 82, 532, 80, 16, Justification::centredRight);
    caption (g, deltaCol, fr ("ÉCOUTE"));
}
