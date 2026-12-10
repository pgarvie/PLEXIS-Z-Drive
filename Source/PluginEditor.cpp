#include "PluginEditor.h"

using namespace juce;

namespace
{
    const Colour kInk   { 0xff15151a };
    const Colour kSilverTop { 0xffdcdde0 }, kSilverBottom { 0xffb4b6ba };

    Font makeFont (float size, int style = Font::plain) { return Font (FontOptions (size, style)); }
}

//==============================================================================
ZLookAndFeel::ZLookAndFeel() {}

void ZLookAndFeel::drawRotarySlider (Graphics& g, int x, int y, int w, int h, float pos,
                                     float startAngle, float endAngle, Slider&)
{
    const auto bounds = Rectangle<float> ((float) x, (float) y, (float) w, (float) h);
    const auto c = bounds.getCentre();
    const float r = jmin (bounds.getWidth(), bounds.getHeight()) * 0.5f - 3.0f;
    const float angle = startAngle + pos * (endAngle - startAngle);

    // ombre portée
    g.setColour (Colours::black.withAlpha (0.35f));
    g.fillEllipse (Rectangle<float> (2.0f * r, 2.0f * r).withCentre (c.translated (2.0f, 3.0f)));

    // jupe crantée : 14 dents autour du pourtour
    Path skirt;
    const int teeth = 14;
    for (int i = 0; i < teeth; ++i)
    {
        const float a0 = MathConstants<float>::twoPi * ((float) i / teeth), a1 = MathConstants<float>::twoPi * ((i + 0.5f) / teeth);
        const float ro = r, ri = r * 0.93f;
        const auto p = [&] (float rad, float a) { return Point<float> (c.x + std::sin (a) * rad, c.y - std::cos (a) * rad); };
        if (i == 0) skirt.startNewSubPath (p (ri, a0)); else skirt.lineTo (p (ri, a0));
        skirt.lineTo (p (ro, a0 + 0.02f)); skirt.lineTo (p (ro, a1 - 0.02f)); skirt.lineTo (p (ri, a1));
    }
    skirt.closeSubPath();
    g.setGradientFill (ColourGradient (Colour (0xff3b3c42), c.x, c.y - r, Colour (0xff0b0b0d), c.x, c.y + r, false));
    g.fillPath (skirt);

    // capuchon supérieur
    const auto cap = Rectangle<float> (2.0f * r * 0.80f, 2.0f * r * 0.80f).withCentre (c);
    g.setGradientFill (ColourGradient (Colour (0xff4a4b52), c.x - r * 0.4f, c.y - r * 0.6f, Colour (0xff101012), c.x + r * 0.5f, c.y + r * 0.7f, false));
    g.fillEllipse (cap);
    g.setColour (Colours::black.withAlpha (0.7f));
    g.drawEllipse (cap, 1.0f);

    // repère : barre de la jupe vers le centre + point blanc
    const float s = std::sin (angle), co = std::cos (angle);
    g.setColour (Colour (0xff0a0a0c));
    g.drawLine (c.x + s * r * 0.25f, c.y - co * r * 0.25f, c.x + s * r * 0.97f, c.y - co * r * 0.97f, 3.2f);
    g.setColour (Colours::white.withAlpha (0.92f));
    g.fillEllipse (Rectangle<float> (7.0f, 7.0f).withCentre ({ c.x + s * r * 0.62f, c.y - co * r * 0.62f }));
}

//==============================================================================
FootSwitch::FootSwitch() : Button ("Footswitch") { setClickingTogglesState (true); }

void FootSwitch::paintButton (Graphics& g, bool highlighted, bool down)
{
    const auto b = getLocalBounds().toFloat();
    const auto c = b.getCentre();
    const float R = jmin (b.getWidth(), b.getHeight()) * 0.5f - 3.0f;   // marge pour l'ombre

    // collerette blanche
    g.setColour (Colours::black.withAlpha (0.25f));
    g.fillEllipse (Rectangle<float> (2.0f * R, 2.0f * R).withCentre (c.translated (1.5f, 2.5f)));
    g.setColour (Colour (0xfff2f2f0));
    g.fillEllipse (Rectangle<float> (2.0f * R, 2.0f * R).withCentre (c));

    // écrou hexagonal chromé
    Path hex;
    const float hr = R * 0.78f;
    for (int i = 0; i < 6; ++i)
    {
        const float a = MathConstants<float>::pi / 6.0f + i * MathConstants<float>::pi / 3.0f;
        const Point<float> p (c.x + std::cos (a) * hr, c.y + std::sin (a) * hr);
        if (i == 0) hex.startNewSubPath (p); else hex.lineTo (p);
    }
    hex.closeSubPath();
    g.setGradientFill (ColourGradient (Colour (0xfff7f7f8), c.x - hr, c.y - hr, Colour (0xff8d9096), c.x + hr, c.y + hr, false));
    g.fillPath (hex);
    g.setColour (Colour (0xff55585e));
    g.strokePath (hex, PathStrokeType (1.2f));

    // bouton
    const float br = R * (down ? 0.46f : 0.50f);
    g.setGradientFill (ColourGradient (Colour (0xffe9eaec), c.x - br, c.y - br, Colour (0xff9a9da3), c.x + br, c.y + br, false));
    g.fillEllipse (Rectangle<float> (2.0f * br, 2.0f * br).withCentre (c));
    g.setColour (Colour (0xff4b4d52));
    g.drawEllipse (Rectangle<float> (2.0f * br, 2.0f * br).withCentre (c), 1.2f);
    if (highlighted)
    {
        g.setColour (Colours::white.withAlpha (0.18f));
        g.fillEllipse (Rectangle<float> (2.0f * br, 2.0f * br).withCentre (c));
    }
}

//==============================================================================
PlexisZDriveEditor::PlexisZDriveEditor (PlexisZDriveProcessor& p)
    : AudioProcessorEditor (&p), processor (p)
{
    setLookAndFeel (&lnf);
    setSize (kWidth, kHeight);

    for (auto* k : { &volumeKnob, &gainKnob, &toneKnob, &voiceKnob }) setupKnob (*k);

    volumeAtt = std::make_unique<SliderAtt> (p.apvts, ParamIDs::volume, volumeKnob);
    gainAtt   = std::make_unique<SliderAtt> (p.apvts, ParamIDs::gain,   gainKnob);
    toneAtt   = std::make_unique<SliderAtt> (p.apvts, ParamIDs::tone,   toneKnob);
    voiceAtt  = std::make_unique<SliderAtt> (p.apvts, ParamIDs::voice,  voiceKnob);

    // lecture de 0 à 10 pendant le glissement
    for (auto* k : { &volumeKnob, &gainKnob, &toneKnob, &voiceKnob })
    {
        k->textFromValueFunction = [] (double v) { return String (v * 10.0, 1); };
        k->valueFromTextFunction = [] (const String& t) { return t.getDoubleValue() / 10.0; };
    }

    addAndMakeVisible (footSwitch);
    activeAtt = std::make_unique<ButtonAtt> (p.apvts, ParamIDs::active, footSwitch);

    // LED : suit directement le paramètre (aussi lors de l'automation hôte)
    ledAtt = std::make_unique<ParameterAttachment> (*p.apvts.getParameter (ParamIDs::active), [this] (float v)
    {
        ledOn = v > 0.5f;
        repaint (Rectangle<int> (80, 160).withCentre (yinCentre.toInt().translated (0, 40)));
    }, nullptr);
    ledAtt->sendInitialUpdate();

    buildBrushedMetal();
}

PlexisZDriveEditor::~PlexisZDriveEditor()
{
    setLookAndFeel (nullptr);
}

void PlexisZDriveEditor::setupKnob (Slider& s)
{
    s.setSliderStyle (Slider::RotaryHorizontalVerticalDrag);
    s.setRotaryParameters (degreesToRadians (-135.0f), degreesToRadians (135.0f), true);
    s.setTextBoxStyle (Slider::NoTextBox, true, 0, 0);
    s.setPopupDisplayEnabled (true, true, this);
    s.setMouseDragSensitivity (180);
    addAndMakeVisible (s);
}

void PlexisZDriveEditor::buildBrushedMetal()
{
    // finition argentée brossée : dégradé vertical + fines stries horizontales (graine fixe -> rendu stable)
    brushed = Image (Image::RGB, kWidth, kHeight, false);
    Graphics g (brushed);
    g.setGradientFill (ColourGradient (kSilverTop, 0.0f, 0.0f, kSilverBottom, 0.0f, (float) kHeight, false));
    g.fillAll();
    Random rng (0x5a656e44);
    for (int y = 0; y < kHeight; ++y)
    {
        g.setColour ((rng.nextBool() ? Colours::white : Colours::black).withAlpha (rng.nextFloat() * 0.07f));
        const int x0 = rng.nextInt (kWidth / 3), x1 = kWidth - rng.nextInt (kWidth / 3);
        g.drawHorizontalLine (y, (float) x0, (float) x1);
    }
}

void PlexisZDriveEditor::drawKnobLabel (Graphics& g, const Slider& s, const String& text)
{
    g.setColour (kInk);
    g.setFont (makeFont (24.0f, Font::italic));
    g.drawText (text, s.getBounds().withHeight (28).translated (0, s.getHeight() - 2), Justification::centred);
}

void PlexisZDriveEditor::drawYinYang (Graphics& g)
{
    const auto c = yinCentre;
    const float r = yinRadius;
    const Colour white = Colour (0xffe6e7e9);

    g.setColour (kInk);
    g.fillEllipse (Rectangle<float> (2 * r, 2 * r).withCentre (c));

    Path rightHalf;
    rightHalf.addCentredArc (c.x, c.y, r, r, 0.0f, 0.0f, MathConstants<float>::pi, true);
    rightHalf.closeSubPath();
    g.setColour (white);
    g.fillPath (rightHalf);

    g.setColour (kInk);   // bulbe supérieur (couleur de la moitié gauche)
    g.fillEllipse (Rectangle<float> (r, r).withCentre ({ c.x, c.y - r * 0.5f }));
    g.setColour (white);  // bulbe inférieur
    g.fillEllipse (Rectangle<float> (r, r).withCentre ({ c.x, c.y + r * 0.5f }));

    g.setColour (white);  // point clair du haut
    g.fillEllipse (Rectangle<float> (r * 0.34f, r * 0.34f).withCentre ({ c.x, c.y - r * 0.5f }));

    // LED dans le point du bas
    const Point<float> led (c.x, c.y + r * 0.5f);
    g.setColour (kInk);
    g.fillEllipse (Rectangle<float> (r * 0.42f, r * 0.42f).withCentre (led));
    if (ledOn)
    {
        g.setGradientFill (ColourGradient (Colour (0x66ff3b2f), led.x, led.y, Colour (0x00ff3b2f), led.x + r * 0.48f, led.y, true));
        g.fillEllipse (Rectangle<float> (r * 0.96f, r * 0.96f).withCentre (led));
    }
    const auto lens = Rectangle<float> (r * 0.26f, r * 0.26f).withCentre (led);
    g.setGradientFill (ColourGradient (ledOn ? Colour (0xffff8a7d) : Colour (0xff5a2f2c), led.x - 2.0f, led.y - 3.0f,
                                       ledOn ? Colour (0xffd5160a) : Colour (0xff2a1513), led.x + 3.0f, led.y + 4.0f, false));
    g.fillEllipse (lens);

    g.setColour (kInk);
    g.drawEllipse (Rectangle<float> (2 * r, 2 * r).withCentre (c), 3.0f);
}

void PlexisZDriveEditor::drawJack (Graphics& g, Point<float> c, bool left)
{
    const float dir = left ? -1.0f : 1.0f;
    const auto nut = Rectangle<float> (16.0f, 40.0f).withCentre ({ c.x + dir * 4.0f, c.y });
    g.setGradientFill (ColourGradient (Colour (0xfff2f2f3), nut.getX(), nut.getY(), Colour (0xff7d8086), nut.getRight(), nut.getBottom(), false));
    g.fillRoundedRectangle (nut, 3.0f);
    g.setColour (Colour (0xff44474c));
    g.drawRoundedRectangle (nut, 3.0f, 1.0f);
}

void PlexisZDriveEditor::paint (Graphics& g)
{
    // boîtier noir texturé, face argentée
    g.fillAll (Colour (0xff0c0c0f));
    g.setColour (Colour (0xff1c1c22));
    g.fillRoundedRectangle (getLocalBounds().toFloat().reduced (0.5f), 22.0f);

    Path facePath; facePath.addRoundedRectangle (face, 14.0f);
    {
        Graphics::ScopedSaveState state (g);
        g.reduceClipRegion (facePath);
        g.drawImageAt (brushed, 0, 0);
    }
    g.setColour (Colours::black.withAlpha (0.25f));
    g.strokePath (facePath, PathStrokeType (1.5f));

    drawKnobLabel (g, volumeKnob, "Vol");
    drawKnobLabel (g, gainKnob,   "Gain");
    drawKnobLabel (g, toneKnob,   "Tone");
    drawKnobLabel (g, voiceKnob,  "Voice");

    drawYinYang (g);

    // prises latérales : Out à gauche, In à droite
    drawJack (g, { face.getX() - 2.0f, yinCentre.y + 12.0f }, true);
    drawJack (g, { face.getRight() + 2.0f, yinCentre.y + 12.0f }, false);
    g.setColour (kInk);
    g.setFont (makeFont (14.0f, Font::italic));
    g.drawText ("Out", Rectangle<float> (face.getX() + 14.0f, yinCentre.y + 36.0f, 40.0f, 18.0f), Justification::centredLeft);
    g.drawText ("In",  Rectangle<float> (face.getRight() - 54.0f, yinCentre.y + 36.0f, 40.0f, 18.0f), Justification::centredRight);

    // symbole alimentation 9 V (centre négatif)
    const Point<float> pw (face.getRight() - 52.0f, footSwitch.getBounds().getCentreY() - 6.0f);
    g.setColour (kInk);
    g.drawEllipse (Rectangle<float> (16.0f, 16.0f).withCentre (pw), 1.4f);
    g.drawLine (pw.x - 12.0f, pw.y, pw.x - 8.0f, pw.y, 1.4f);
    g.drawLine (pw.x, pw.y - 8.0f, pw.x, pw.y - 14.0f, 1.4f);
    g.setFont (makeFont (11.0f));
    g.drawText ("9V dc", Rectangle<float> (pw.x + 10.0f, pw.y - 10.0f, 44.0f, 16.0f), Justification::centredLeft);

    // titre
    g.setFont (makeFont (46.0f, Font::italic));
    g.drawText ("Z-Drive", Rectangle<float> (face.getX(), face.getBottom() - 74.0f, face.getWidth(), 56.0f), Justification::centred);
    g.setFont (makeFont (10.5f));
    g.setColour (kInk.withAlpha (0.7f));
    g.drawText ("PLEXIS Labs", Rectangle<float> (face.getX(), face.getBottom() - 22.0f, face.getWidth(), 14.0f), Justification::centred);
}

void PlexisZDriveEditor::resized()
{
    face = getLocalBounds().toFloat().reduced (12.0f);

    const int kd = 92, cx1 = 96, cx2 = kWidth - 96;
    volumeKnob.setBounds (Rectangle<int> (kd, kd).withCentre ({ cx1, 98 }));
    gainKnob.setBounds   (Rectangle<int> (kd, kd).withCentre ({ cx2, 98 }));
    toneKnob.setBounds   (Rectangle<int> (kd, kd).withCentre ({ cx1, 250 }));
    voiceKnob.setBounds  (Rectangle<int> (kd, kd).withCentre ({ cx2, 250 }));

    yinCentre = { kWidth * 0.5f, 386.0f };
    footSwitch.setBounds (Rectangle<int> (88, 88).withCentre ({ kWidth / 2, 508 }));
}
