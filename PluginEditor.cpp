#include "PluginEditor.h"
#include "MetalRender.h"

using namespace juce;

namespace
{
    const Colour kInk       { 0xff2a2e34 };   // gravure sombre
    const Colour kInkSoft   { 0xff5b6168 };
    const Colour kAccent     { 0xffffa53a };
    const Colour kAccentHi   { 0xffffc56e };
    const Colour kScreenTop { 0xff15181c };
    const Colour kScreenBot { 0xff1d2126 };
    const Colour kDrive     { 0xffff9a2e };

    Font makeFont (const String& face, float h, int style = Font::plain)
    {
        return Font (FontOptions (face, h, style));
    }

    Colour bandColour (int b)
    {
        static const uint32 cols[8] = { 0xffe8674a, 0xfff0a43a, 0xffe6d44c, 0xff8cc65a,
                                        0xff4ac1a0, 0xff4aa3d8, 0xff8a7be0, 0xffd878b8 };
        return Colour (cols[b & 7]);
    }

    // texte gravé : trait sombre + liseré clair juste en dessous (la lumière vient d'en haut)
    void drawEngraved (Graphics& g, const String& text, Rectangle<float> r, const Font& f,
                       Justification j, Colour ink = kInk, float alpha = 1.0f)
    {
        g.setFont (f);
        g.setColour (Colours::white.withAlpha (0.75f * alpha));
        g.drawText (text, r.translated (0.0f, 1.0f), j, false);
        g.setColour (ink.withMultipliedAlpha (alpha));
        g.drawText (text, r, j, false);
    }

    // rainure gravée horizontale / verticale
    void drawGrooveH (Graphics& g, float y, float x0, float x1)
    {
        g.setColour (Colours::black.withAlpha (0.28f));
        g.drawLine (x0, y, x1, y, 1.0f);
        g.setColour (Colours::white.withAlpha (0.75f));
        g.drawLine (x0, y + 1.0f, x1, y + 1.0f, 1.0f);
    }

    void drawGrooveV (Graphics& g, float x, float y0, float y1)
    {
        g.setColour (Colours::black.withAlpha (0.28f));
        g.drawLine (x, y0, x, y1, 1.0f);
        g.setColour (Colours::white.withAlpha (0.75f));
        g.drawLine (x + 1.0f, y0, x + 1.0f, y1, 1.0f);
    }

    // vis cruciforme en acier
    void drawScrew (Graphics& g, float cx, float cy, float angle)
    {
        const float r = 7.0f;

        for (int i = 3; i >= 1; --i)
        {
            const float e = (float) i * 0.9f;
            g.setColour (Colours::black.withAlpha (0.10f));
            g.fillEllipse (cx - r - e + 1.2f, cy - r - e + 2.0f, (r + e) * 2, (r + e) * 2);
        }

        // logement fraisé
        g.setColour (Colours::black.withAlpha (0.35f));
        g.fillEllipse (cx - r - 1.0f, cy - r - 1.0f, (r + 1.0f) * 2, (r + 1.0f) * 2);

        ColourGradient head (Colour (0xfffafbfc), cx - r * 0.5f, cy - r * 0.6f,
                             Colour (0xff7d838b), cx + r * 0.8f, cy + r * 0.9f, true);
        g.setGradientFill (head);
        g.fillEllipse (cx - r, cy - r, r * 2, r * 2);

        g.setColour (Colours::black.withAlpha (0.35f));
        g.drawEllipse (cx - r, cy - r, r * 2, r * 2, 0.8f);

        for (int k = 0; k < 2; ++k)
        {
            const float a = angle + (float) k * MathConstants<float>::halfPi;
            const float dx = std::cos (a) * r * 0.62f, dy = std::sin (a) * r * 0.62f;
            g.setColour (Colours::white.withAlpha (0.7f));
            g.drawLine (cx - dx + 0.4f, cy - dy + 0.9f, cx + dx + 0.4f, cy + dy + 0.9f, 1.4f);
            g.setColour (Colour (0xff33373d));
            g.drawLine (cx - dx, cy - dy, cx + dx, cy + dy, 1.8f);
        }
    }


}

// ───────────────────────── Look & feel ─────────────────────────

ArpDriveLookAndFeel::ArpDriveLookAndFeel()
{
    setColour (PopupMenu::backgroundColourId,            Colour (0xffe9ebee));
    setColour (PopupMenu::textColourId,                  Colour (0xff1f2226));
    setColour (PopupMenu::headerTextColourId,            Colour (0xff70767e));
    setColour (PopupMenu::highlightedBackgroundColourId, kAccent);
    setColour (PopupMenu::highlightedTextColourId,       Colours::black);

    setColour (ComboBox::textColourId,  kAccentHi);
    setColour (ComboBox::arrowColourId, kAccent);

    setColour (Slider::textBoxTextColourId,       kInk);
    setColour (Slider::textBoxOutlineColourId,    Colours::transparentBlack);
    setColour (Slider::textBoxBackgroundColourId, Colours::transparentBlack);
    setColour (Slider::textBoxHighlightColourId,  kAccent.withAlpha (0.4f));

    setColour (TextEditor::textColourId,       kAccentHi);
    setColour (TextEditor::backgroundColourId, Colour (0xff1a1d21));
    setColour (TextEditor::outlineColourId,    Colours::transparentBlack);
    setColour (TextEditor::focusedOutlineColourId, kAccent);
    setColour (CaretComponent::caretColourId,  kAccentHi);
}

const Image& ArpDriveLookAndFeel::knobImage (int diameterPx)
{
    auto it = knobCache.find (diameterPx);
    if (it != knobCache.end())
        return it->second;

    std::vector<float> px;
    int S = 0;
    metal::renderKnobFront ((float) diameterPx, metal::KnobFront(), px, S);

    Image img (Image::ARGB, S, S, true);
    {
        Image::BitmapData bd (img, Image::BitmapData::writeOnly);
        for (int y = 0; y < S; ++y)
            for (int x = 0; x < S; ++x)
            {
                const float* p = &px[((size_t) y * (size_t) S + (size_t) x) * 4];
                bd.setPixelColour (x, y, Colour::fromFloatRGBA (p[0], p[1], p[2], p[3]));
            }
    }

    return knobCache.emplace (diameterPx, img).first->second;
}

void ArpDriveLookAndFeel::drawRotarySlider (Graphics& g, int x, int y, int w, int h,
                                         float pos, float a0, float a1, Slider&)
{
    const auto  b = Rectangle<float> ((float) x, (float) y, (float) w, (float) h);
    const float R = jmin (b.getWidth(), b.getHeight()) * 0.5f / 1.95f;   // rayon du bouton (2/3 de la v1.4)
    const auto  c = b.getCentre();

    // graduations : points gravés dans la façade
    for (int i = 0; i <= 10; ++i)
    {
        const float a  = a0 + (a1 - a0) * (float) i / 10.0f;
        const bool big = (i == 0 || i == 5 || i == 10);
        const float dr = big ? 2.0f : 1.4f;
        const auto  p  = c.getPointOnCircumference (R * 1.36f, a);
        g.setColour (Colours::white.withAlpha (0.8f));
        g.fillEllipse (p.x - dr, p.y - dr + 0.9f, dr * 2, dr * 2);
        g.setColour (kInk.withAlpha (0.85f));
        g.fillEllipse (p.x - dr, p.y - dr, dr * 2, dr * 2);
    }

    // corps du bouton vu de face : rendu 3D calculé une fois par taille, à la résolution réelle de l'écran.
    // Les reflets du chrome ne tournent pas (la lumière est fixe) : seul l'index tourne.
    const float scale = jmax (1.0f, g.getInternalContext().getPhysicalPixelScaleFactor());
    const int   Dpx   = jmax (16, roundToInt (R * 2.0f * scale));
    const auto& img   = knobImage (Dpx);
    const float side  = (float) img.getWidth() / scale;
    const float Rr    = (float) Dpx * 0.5f / scale;

    g.setImageResamplingQuality (Graphics::highResamplingQuality);
    g.drawImage (img, Rectangle<float> (side, side).withCentre (c));

    // index : trait noir court, de mi-rayon jusque sur l'arrondi
    const float a  = a0 + pos * (a1 - a0);
    const auto  p1 = c.getPointOnCircumference (Rr * 0.40f, a);
    const auto  p2 = c.getPointOnCircumference (Rr * 0.82f, a);
    const float lw = jmax (2.2f, Rr * 0.08f);

    Path ptr;
    ptr.startNewSubPath (p1);
    ptr.lineTo (p2);
    g.setColour (Colours::white.withAlpha (0.35f));
    g.strokePath (ptr, PathStrokeType (lw, PathStrokeType::curved, PathStrokeType::rounded),
                  AffineTransform::translation (0.0f, 0.8f));
    g.setColour (Colour (0xff131417));
    g.strokePath (ptr, PathStrokeType (lw, PathStrokeType::curved, PathStrokeType::rounded));
}

// sélecteurs de bande 1..8 : petits boutons carrés lumineux en plastique
namespace
{
    Rectangle<float> lampRect (Rectangle<float> bounds, float size)
    {
        return Rectangle<float> (size, size).withCentre (bounds.getCentre().translated (0.0f, -1.5f));
    }
}

const Image& ArpDriveLookAndFeel::lampImage (int lensPx, Colour col, float light)
{
    const int lq = jlimit (0, 20, roundToInt (light * 20.0f));
    const uint64 key = ((uint64) col.getARGB() << 24) | ((uint64) (lensPx & 0xffff) << 8) | (uint64) lq;

    auto it = lampCache.find (key);
    if (it != lampCache.end())
        return it->second;

    std::vector<float> px;
    int S = 0;
    metal::renderLamp ((float) lensPx, col.getFloatRed(), col.getFloatGreen(), col.getFloatBlue(),
                       (float) lq / 20.0f, px, S);

    Image img (Image::ARGB, S, S, true);
    {
        Image::BitmapData bd (img, Image::BitmapData::writeOnly);
        for (int y = 0; y < S; ++y)
            for (int x = 0; x < S; ++x)
            {
                const float* p = &px[((size_t) y * (size_t) S + (size_t) x) * 4];
                bd.setPixelColour (x, y, Colour::fromFloatRGBA (p[0], p[1], p[2], p[3]));
            }
    }
    return lampCache.emplace (key, img).first->second;
}

void ArpDriveLookAndFeel::drawLamp (Graphics& g, Rectangle<float> lens, Colour col, float light, bool pressed)
{
    if (pressed)
        lens = lens.translated (0.0f, 0.5f);

    const float scale = jmax (1.0f, g.getInternalContext().getPhysicalPixelScaleFactor());
    const int   lpx   = jmax (6, roundToInt (lens.getWidth() * scale));
    const auto& img   = lampImage (lpx, col, light);
    const float side  = (float) img.getWidth() / scale;

    // lueur colorée autour du cadre quand c'est allumé
    if (light > 0.5f)
    {
        const auto c = lens.getCentre();
        g.setGradientFill (ColourGradient (col.withAlpha (0.38f * light), c.x, c.y,
                                           col.withAlpha (0.0f), c.x + lens.getWidth() * 0.95f, c.y, true));
        g.fillEllipse (lens.expanded (lens.getWidth() * 0.45f));
    }

    g.setImageResamplingQuality (Graphics::highResamplingQuality);
    g.drawImage (img, Rectangle<float> (side, side).withCentre (lens.getCentre()));
}

void ArpDriveLookAndFeel::drawButtonBackground (Graphics& g, Button& btn, const Colour&,
                                             bool highlighted, bool down)
{
    const auto col = btn.findColour (TextButton::buttonOnColourId);
    const bool sel = btn.getToggleState();
    const bool on  = (bool) btn.getProperties().getWithDefault ("bandOn", false);

    // active : allumée (plus fort si c'est la bande sélectionnée) ; inactive : éteinte
    float light = on ? (sel ? 1.0f : 0.62f) : 0.0f;
    if (highlighted)
        light = jmin (1.0f, light + 0.12f);

    const auto lens = lampRect (btn.getLocalBounds().toFloat(), 17.0f);
    drawLamp (g, lens, col, light, down);

    // bande sélectionnée (réglages du bas) : petit trait gravé sous le bouton
    if (sel)
    {
        auto mark = Rectangle<float> (14.0f, 2.2f).withCentre ({ lens.getCentreX(), lens.getBottom() + 8.6f });
        g.setColour (Colours::white.withAlpha (0.8f));
        g.fillRoundedRectangle (mark.translated (0.0f, 1.0f), 1.0f);
        g.setColour (kInk);
        g.fillRoundedRectangle (mark, 1.0f);
    }
}

void ArpDriveLookAndFeel::drawButtonText (Graphics& g, TextButton& btn, bool, bool down)
{
    const bool sel = btn.getToggleState();
    const bool on  = (bool) btn.getProperties().getWithDefault ("bandOn", false);
    auto r = lampRect (btn.getLocalBounds().toFloat(), 17.0f);
    if (down)
        r.translate (0.0f, 0.5f);

    g.setFont (makeFont ("Helvetica Neue", 10.5f, Font::bold));
    g.setColour (Colours::black.withAlpha (on ? (sel ? 0.80f : 0.62f) : 0.38f));
    g.drawText (btn.getButtonText(), r, Justification::centred, false);
}

// boutons "ACTIVE" et "CLIP" : voyants carrés (couleur = tickColourId), même famille que les sélecteurs de bande
void ArpDriveLookAndFeel::drawToggleButton (Graphics& g, ToggleButton& btn, bool highlighted, bool down)
{
    if (btn.getProperties().contains ("power"))
    {
        // bouton ON/OFF façon ARP : anneau lumineux bleu autour d'un capuchon en aluminium
        const auto  b  = btn.getLocalBounds().toFloat();
        const float d  = jmin (b.getWidth(), b.getHeight()) - 4.0f;
        const auto  c  = b.getCentre();
        const bool  on = btn.getToggleState();
        const Colour blue (0xff3d8bff);

        // découpe dans la façade
        g.setColour (Colours::white.withAlpha (0.8f));
        g.fillEllipse (Rectangle<float> (d + 2.0f, d + 2.0f).withCentre (c.translated (0.0f, 1.0f)));
        g.setColour (Colours::black.withAlpha (0.45f));
        g.fillEllipse (Rectangle<float> (d + 2.0f, d + 2.0f).withCentre (c));

        // anneau
        g.setColour (Colour (0xff15171a));
        g.fillEllipse (Rectangle<float> (d, d).withCentre (c));
        if (on)
        {
            g.setGradientFill (ColourGradient (blue.withAlpha (0.0f), c.x, c.y, blue.withAlpha (0.9f),
                                               c.x + d * 0.5f, c.y, true));
            g.fillEllipse (Rectangle<float> (d, d).withCentre (c));
        }
        g.setColour (on ? blue.brighter (0.4f) : Colour (0xff3a3e44));
        g.drawEllipse (Rectangle<float> (d * 0.86f, d * 0.86f).withCentre (c), on ? 2.4f : 1.6f);

        // capuchon en aluminium
        const float cd = d * 0.74f;
        auto cap = Rectangle<float> (cd, cd).withCentre (down ? c.translated (0.0f, 0.6f) : c);
        g.setColour (Colours::black.withAlpha (0.45f));
        g.fillEllipse (cap.translated (0.8f, 1.6f));
        g.setGradientFill (ColourGradient (Colour (0xfffbfcfd), cap.getX() + cd * 0.25f, cap.getY() + cd * 0.2f,
                                           Colour (0xff9da3aa), cap.getRight(), cap.getBottom(), true));
        g.fillEllipse (cap);
        g.setColour (Colours::black.withAlpha (0.35f));
        g.drawEllipse (cap, 0.8f);

        drawEngraved (g, on ? "ON" : "OFF", cap, makeFont ("Helvetica Neue", 11.0f, Font::bold),
                      Justification::centred, highlighted ? Colour (0xff111316) : kInk);
        return;
    }

    const auto b = btn.getLocalBounds().toFloat();
    const float d = jlimit (8.0f, 17.0f, std::floor (b.getHeight() * 0.52f));
    auto lens = Rectangle<float> (d, d).withCentre ({ b.getX() + d * 0.5f + d * 0.3f + 3.0f, b.getCentreY() - 1.0f });

    drawLamp (g, lens, btn.findColour (ToggleButton::tickColourId), btn.getToggleState() ? 1.0f : 0.0f, down);

    auto tr = b.withTrimmedLeft (d * 1.6f + 8.0f);
    drawEngraved (g, btn.getButtonText(), tr, makeFont ("Helvetica Neue", 12.5f, Font::bold),
                  Justification::centredLeft, highlighted ? Colour (0xff111316) : kInk);
}

// type de filtre : petite fenêtre sombre encastrée, texte ambré
void ArpDriveLookAndFeel::drawComboBox (Graphics& g, int width, int height, bool,
                                     int, int, int, int, ComboBox& box)
{
    auto r = Rectangle<float> (0, 0, (float) width, (float) height).reduced (1.0f);

    g.setColour (Colours::white.withAlpha (0.8f));
    g.fillRoundedRectangle (r.translated (0.0f, 1.0f), 4.0f);
    g.setGradientFill (ColourGradient (Colour (0xff121417), 0, r.getY(), Colour (0xff2a2e34), 0, r.getBottom(), false));
    g.fillRoundedRectangle (r, 4.0f);

    g.setGradientFill (ColourGradient (Colours::black.withAlpha (0.5f), 0, r.getY(),
                                       Colours::transparentBlack, 0, r.getY() + 7.0f, false));
    g.fillRoundedRectangle (r, 4.0f);

    g.setColour (Colours::black.withAlpha (0.6f));
    g.drawRoundedRectangle (r, 4.0f, 1.0f);

    const float ax = (float) width - 16.0f, ay = (float) height * 0.5f;
    Path arrow;
    arrow.addTriangle (ax - 4.5f, ay - 2.5f, ax + 4.5f, ay - 2.5f, ax, ay + 3.0f);
    g.setColour (box.findColour (ComboBox::arrowColourId).withAlpha (box.isEnabled() ? 1.0f : 0.4f));
    g.fillPath (arrow);
}

Font ArpDriveLookAndFeel::getComboBoxFont (ComboBox&)
{
    return makeFont ("Helvetica Neue", 13.5f, Font::bold);
}

void ArpDriveLookAndFeel::positionComboBoxText (ComboBox& box, Label& label)
{
    label.setBounds (8, 1, box.getWidth() - 28, box.getHeight() - 2);
    label.setFont (getComboBoxFont (box));
}

// petite fenêtre noire encastrée (même style que la case du type de filtre)
namespace
{
    void drawInsetWindow (Graphics& g, Rectangle<float> r, float corner)
    {
        g.setColour (Colours::white.withAlpha (0.8f));
        g.fillRoundedRectangle (r.translated (0.0f, 1.0f), corner);
        g.setGradientFill (ColourGradient (Colour (0xff121417), 0, r.getY(), Colour (0xff2a2e34), 0, r.getBottom(), false));
        g.fillRoundedRectangle (r, corner);
        g.setGradientFill (ColourGradient (Colours::black.withAlpha (0.5f), 0, r.getY(),
                                           Colours::transparentBlack, 0, r.getY() + 6.0f, false));
        g.fillRoundedRectangle (r, corner);
        g.setColour (Colours::black.withAlpha (0.6f));
        g.drawRoundedRectangle (r, corner, 1.0f);
    }
}

Font ArpDriveLookAndFeel::getLabelFont (Label& l)
{
    if (dynamic_cast<Slider*> (l.getParentComponent()) != nullptr)
        return makeFont ("Helvetica Neue", 12.5f, Font::bold);
    return LookAndFeel_V4::getLabelFont (l);
}

void ArpDriveLookAndFeel::drawLabel (Graphics& g, Label& l)
{
    // valeurs sous les boutons : case noire, texte ambré bien lisible
    if (dynamic_cast<Slider*> (l.getParentComponent()) != nullptr)
    {
        auto r = l.getLocalBounds().toFloat().reduced (1.0f, 1.0f);
        drawInsetWindow (g, r, 4.0f);

        if (! l.isBeingEdited())
        {
            g.setColour (kAccentHi.withMultipliedAlpha (l.isEnabled() ? 1.0f : 0.5f));
            g.setFont (getLabelFont (l));
            g.drawText (l.getText(), r.reduced (4.0f, 0.0f), Justification::centred, false);
        }
        return;
    }

    LookAndFeel_V4::drawLabel (g, l);
}

Label* ArpDriveLookAndFeel::createSliderTextBox (Slider& s)
{
    auto* l = LookAndFeel_V4::createSliderTextBox (s);
    l->setFont (makeFont ("Helvetica Neue", 12.5f, Font::bold));
    l->setColour (Label::textColourId, kAccentHi);
    l->setColour (Label::backgroundColourId, Colours::transparentBlack);
    l->setColour (Label::outlineColourId, Colours::transparentBlack);
    return l;
}

// ───────────────────────── composants gravés ─────────────────────────

void EngravedLabel::paint (Graphics& g)
{
    drawEngraved (g, text, getLocalBounds().toFloat(), makeFont ("Helvetica Neue", 12.5f, Font::bold),
                  Justification::centred);
}

void SatSelector::setIndex (int i)
{
    i = jlimit (0, 1, i);
    if (i != index)
    {
        index = i;
        repaint();
    }
}

void SatSelector::paint (Graphics& g)
{
    const auto b  = getLocalBounds().toFloat();
    const auto c  = b.getCentre();
    const auto f  = makeFont ("Helvetica Neue", 12.0f, Font::bold);

    // fente de l'inverseur
    auto slot = Rectangle<float> (34.0f, 13.0f).withCentre (c);
    g.setColour (Colours::white.withAlpha (0.8f));
    g.fillRoundedRectangle (slot.translated (0.0f, 1.0f).expanded (0.6f), 6.5f);
    g.setGradientFill (ColourGradient (Colour (0xff1b1d21), 0, slot.getY(), Colour (0xff3a3e44), 0, slot.getBottom(), false));
    g.fillRoundedRectangle (slot, 6.0f);
    g.setColour (Colours::black.withAlpha (0.6f));
    g.drawRoundedRectangle (slot, 6.0f, 0.8f);

    // manette métallique (glisse à gauche = TUBE, à droite = CONSOLE)
    auto thumb = Rectangle<float> (17.0f, 15.0f).withCentre ({ index == 0 ? slot.getX() + 8.0f : slot.getRight() - 8.0f, c.y });
    g.setColour (Colours::black.withAlpha (0.35f));
    g.fillRoundedRectangle (thumb.translated (0.8f, 1.5f), 4.0f);
    g.setGradientFill (ColourGradient (Colour (0xfffbfcfd), thumb.getX(), thumb.getY(),
                                       Colour (0xff8e949b), thumb.getRight(), thumb.getBottom(), false));
    g.fillRoundedRectangle (thumb, 4.0f);
    g.setColour (Colours::black.withAlpha (0.4f));
    g.drawRoundedRectangle (thumb, 4.0f, 0.7f);
    for (int k = -1; k <= 1; ++k)   // stries de préhension
    {
        const float x = thumb.getCentreX() + (float) k * 3.2f;
        g.setColour (Colours::black.withAlpha (0.30f));
        g.drawLine (x, thumb.getY() + 3.5f, x, thumb.getBottom() - 3.5f, 0.9f);
        g.setColour (Colours::white.withAlpha (0.8f));
        g.drawLine (x + 0.9f, thumb.getY() + 3.5f, x + 0.9f, thumb.getBottom() - 3.5f, 0.7f);
    }

    // libellés gravés : la position choisie est foncée, l'autre estompée
    const Colour active = hover && isEnabled() ? Colour (0xff111316) : kInk;
    drawEngraved (g, "TUBE", Rectangle<float> (b.getX(), b.getY(), slot.getX() - 7.0f - b.getX(), b.getHeight()), f,
                  Justification::centredRight, index == 0 ? active : kInk, index == 0 ? 1.0f : 0.38f);
    drawEngraved (g, "CONSOLE", Rectangle<float> (slot.getRight() + 7.0f, b.getY(), b.getRight() - slot.getRight() - 7.0f, b.getHeight()), f,
                  Justification::centredLeft, index == 1 ? active : kInk, index == 1 ? 1.0f : 0.38f);
}

void SatSelector::mouseDown (const MouseEvent& e)
{
    if (! isEnabled())
        return;

    // clic sur un libellé : cette position ; clic sur l'inverseur : on bascule
    const float cx = (float) getWidth() * 0.5f;
    int next = 1 - index;
    if (e.position.x < cx - 18.0f) next = 0;
    else if (e.position.x > cx + 18.0f) next = 1;

    if (next != index && onPick)
        onPick (next);
}

// ───────────────────────── VU-mètres à LED ─────────────────────────

namespace
{
    const std::vector<float>& ledTable()
    {
        // de haut en bas : 0,5 dB jusqu'à -12, 1 dB jusqu'à -30, 2 dB jusqu'à -58 (57 LED)
        static const std::vector<float> table = []
        {
            std::vector<float> t;
            for (int i = 0; i < 24; ++i) t.push_back (-0.5f * (float) i);
            for (int i = 12; i < 30; ++i) t.push_back (-(float) i);
            for (int i = 30; i <= 58; i += 2) t.push_back (-(float) i);
            std::reverse (t.begin(), t.end());   // de bas en haut
            return t;
        }();
        return table;
    }

    Colour ledColour (float thr)
    {
        if (thr > -0.26f)  return Colour (0xffff3b2f);   // rouge : uniquement 0 dBFS
        if (thr > -12.01f) return Colour (0xffffc93a);   // jaune
        return Colour (0xff2f8dff);                       // bleu
    }

    void drawLed (Graphics& g, Rectangle<float> r, Colour col, bool lit)
    {
        if (lit)
        {
            g.setColour (col.withAlpha (0.30f));
            g.fillRoundedRectangle (r.expanded (1.8f, 1.4f), 1.8f);
            g.setGradientFill (ColourGradient (col.brighter (0.55f), r.getCentreX(), r.getY(),
                                               col, r.getCentreX(), r.getBottom(), false));
            g.fillRoundedRectangle (r, 0.8f);
            g.setColour (Colours::white.withAlpha (0.35f));
            g.fillRect (r.withHeight (jmax (0.6f, r.getHeight() * 0.28f)).reduced (1.0f, 0.0f));
        }
        else
        {
            g.setColour (col.withAlpha (0.11f));
            g.fillRoundedRectangle (r, 0.8f);
            g.setColour (Colours::white.withAlpha (0.03f));
            g.fillRect (r.withHeight (jmax (0.6f, r.getHeight() * 0.3f)));
        }
    }
}

int   LedMeter::numLeds()            { return (int) ledTable().size(); }
float LedMeter::ledThreshold (int i) { return ledTable()[(size_t) jlimit (0, numLeds() - 1, i)]; }

LedMeter::LedMeter (const String& t) : title (t)
{
    setInterceptsMouseClicks (false, false);
    setOpaque (false);
}

void LedMeter::setLevels (const float* l, const float* h, const int* o)
{
    for (int c = 0; c < 2; ++c)
    {
        level[c] = l[c];
        hold[c]  = h[c];
        over[c]  = o[c];
    }
    repaint();
}

void LedMeter::paint (Graphics& g)
{
    const auto b = getLocalBounds().toFloat();

    // fenêtre noire
    g.setGradientFill (ColourGradient (Colour (0xff0a0c0f), 0, 0, Colour (0xff15181c), 0, b.getBottom(), false));
    g.fillRoundedRectangle (b, 6.0f);
    g.setGradientFill (ColourGradient (Colours::black.withAlpha (0.6f), 0, 0, Colours::transparentBlack, 0, 14.0f, false));
    g.fillRoundedRectangle (b, 6.0f);

    const int   n      = numLeds();
    const float top    = 26.0f;
    const float bottom = b.getHeight() - 40.0f;
    const float pitch  = (bottom - top) / (float) n;
    const float ledH   = pitch * 0.70f;
    const float colX[2] = { 11.0f, b.getWidth() - 25.0f };
    const float colW   = 14.0f;

    auto ledY = [&] (int i) { return bottom - pitch * (float) (i + 1) + (pitch - ledH) * 0.5f; };

    // voyants de dépassement
    for (int c = 0; c < 2; ++c)
        drawLed (g, { colX[c], 9.0f, colW, 7.0f }, over[c] == 1 ? kAccent : Colour (0xffff2a1f), over[c] > 0);
    g.setColour (Colour (0xff8a9098));
    g.setFont (makeFont ("Helvetica Neue", 8.0f, Font::bold));
    g.drawText ("OVER", Rectangle<float> (colX[0] + colW, 7.0f, colX[1] - colX[0] - colW, 11.0f), Justification::centred, false);

    // colonnes de LED
    for (int c = 0; c < 2; ++c)
    {
        int holdIdx = -1;
        for (int i = 0; i < n; ++i)
            if (hold[c] >= ledThreshold (i))
                holdIdx = i;

        for (int i = 0; i < n; ++i)
        {
            const float thr = ledThreshold (i);
            const bool lit = level[c] >= thr || (i == holdIdx && hold[c] > -60.0f);
            drawLed (g, { colX[c], ledY (i), colW, ledH }, ledColour (thr), lit);
        }
    }

    // graduations
    static const int marks[] = { 0, -3, -6, -9, -12, -18, -24, -30, -40, -50 };
    g.setFont (makeFont ("Helvetica Neue", 8.5f, Font::bold));
    for (int m : marks)
    {
        for (int i = 0; i < n; ++i)
        {
            if (std::abs (ledThreshold (i) - (float) m) < 0.01f)
            {
                const float y = ledY (i) + ledH * 0.5f;
                g.setColour (Colour (0xff9aa1a9));
                g.drawText (m == 0 ? "0" : String (m), Rectangle<float> (colX[0] + colW, y - 5.5f, colX[1] - colX[0] - colW, 11.0f),
                            Justification::centred, false);
                g.setColour (Colours::white.withAlpha (0.10f));
                g.drawLine (colX[0] - 3.0f, y, colX[0] - 1.0f, y, 1.0f);
                g.drawLine (colX[1] + colW + 1.0f, y, colX[1] + colW + 3.0f, y, 1.0f);
                break;
            }
        }
    }

    // L / R et titre
    g.setColour (Colour (0xff9aa1a9));
    g.setFont (makeFont ("Helvetica Neue", 9.5f, Font::bold));
    g.drawText ("L", Rectangle<float> (colX[0], bottom + 4.0f, colW, 12.0f), Justification::centred, false);
    g.drawText ("R", Rectangle<float> (colX[1], bottom + 4.0f, colW, 12.0f), Justification::centred, false);
    g.setColour (Colour (0xffd6dbe0));
    g.setFont (makeFont ("Helvetica Neue", 11.0f, Font::bold));
    g.drawText (title, Rectangle<float> (0.0f, bottom + 17.0f, b.getWidth(), 16.0f), Justification::centred, false);
    g.setColour (Colour (0xff6c727a));
    g.setFont (makeFont ("Helvetica Neue", 8.0f));
    g.drawText ("dBFS", Rectangle<float> (colX[0] + colW, bottom + 4.0f, colX[1] - colX[0] - colW, 12.0f), Justification::centred, false);

    // reflet de la vitre
    g.setGradientFill (ColourGradient (Colours::white.withAlpha (0.06f), 0, 0,
                                       Colours::white.withAlpha (0.0f), b.getWidth() * 0.8f, b.getHeight() * 0.6f, false));
    g.fillRoundedRectangle (b, 6.0f);
}

// ───────────────────────── Éditeur ─────────────────────────

ArpDriveEqEditor::ArpDriveEqEditor (ArpDriveEqProcessor& p)
    : AudioProcessorEditor (&p), proc (p)
{
    setLookAndFeel (&lnf);

    setupKnob (inputKnob,  "INPUT");
    setupKnob (freqKnob,   "FREQ");
    setupKnob (gainKnob,   "GAIN");
    setupKnob (qKnob,      "Q");
    setupKnob (driveKnob,  "DRIVE", false);
    setupKnob (outputKnob, "OUTPUT");

    satSelector.onPick = [this] (int i)
    {
        if (satAtt != nullptr)
            satAtt->setValueAsCompleteGesture ((float) i);
    };
    satSelector.setMouseCursor (MouseCursor::PointingHandCursor);
    addAndMakeVisible (satSelector);

    driveOnButton.setButtonText ("ON");
    driveOnButton.setColour (ToggleButton::tickColourId, kAccent);
    driveOnButton.setMouseCursor (MouseCursor::PointingHandCursor);
    addAndMakeVisible (driveOnButton);

    typeBox.addItemList (StringArray { "Bell", "Low Shelf", "High Shelf", "Low Cut", "High Cut", "Notch" }, 1);
    addAndMakeVisible (typeBox);

    // ON/OFF (bypass) : allumé = plug-in actif
    powerButton.getProperties().set ("power", true);
    powerButton.setClickingTogglesState (true);
    powerButton.setMouseCursor (MouseCursor::PointingHandCursor);
    addAndMakeVisible (powerButton);
    if (proc.bypassParam != nullptr)
    {
        powerAtt = std::make_unique<ParameterAttachment> (*proc.bypassParam, [this] (float v)
        {
            powerButton.setToggleState (v < 0.5f, dontSendNotification);
        });
        powerAtt->sendInitialUpdate();
        powerButton.onClick = [this]
        {
            if (powerAtt != nullptr)
                powerAtt->setValueAsCompleteGesture (powerButton.getToggleState() ? 0.0f : 1.0f);
        };
    }

    clipButton.setButtonText ("CLIP -0.3");
    clipButton.setColour (ToggleButton::tickColourId, Colour (0xffff3b2f));
    clipButton.setTooltip (String::fromUTF8 ("Clipper de sortie à genou doux, plafond -0,3 dBFS"));
    addAndMakeVisible (clipButton);
    clipAtt = std::make_unique<AudioProcessorValueTreeState::ButtonAttachment> (proc.apvts, "clip", clipButton);

    addAndMakeVisible (inMeter);
    addAndMakeVisible (outMeter);

    for (int i = 0; i < arpdeq::kNumBands; ++i)
    {
        auto& btn = bandButtons[i];
        btn.setButtonText (String (i + 1));
        btn.setClickingTogglesState (false);
        btn.setColour (TextButton::buttonOnColourId, bandColour (i));
        btn.setMouseCursor (MouseCursor::PointingHandCursor);
        btn.onClick = [this, i] { bandButtonClicked (i); };
        addAndMakeVisible (btn);
    }

    outputAtt = std::make_unique<AudioProcessorValueTreeState::SliderAttachment> (proc.apvts, "output", outputKnob.slider);
    inputAtt  = std::make_unique<AudioProcessorValueTreeState::SliderAttachment> (proc.apvts, "input",  inputKnob.slider);
    lastMeterMs = Time::getMillisecondCounter();

    specDb.assign ((size_t) graphRect.getWidth(), -120.0f);

    setSize (W, H);
    renderBackground();
    selectBand (0);
    startTimerHz (40);
}

ArpDriveEqEditor::~ArpDriveEqEditor()
{
    stopTimer();
    PopupMenu::dismissAllActiveMenus();
    satAtt.reset();
    clipAtt.reset();
    driveOnAtt.reset();
    powerAtt.reset();
    setLookAndFeel (nullptr);
}

void ArpDriveEqEditor::setupKnob (Knob& k, const String& name, bool withLabel)
{
    k.slider.setSliderStyle (Slider::RotaryHorizontalVerticalDrag);
    k.slider.setTextBoxStyle (Slider::TextBoxBelow, false, 78, 21);
    k.slider.setRotaryParameters (MathConstants<float>::pi * 1.2f, MathConstants<float>::pi * 2.8f, true);
    k.slider.setVelocityBasedMode (false);
    addAndMakeVisible (k.slider);

    k.label.setText (name);
    k.label.setInterceptsMouseClicks (false, false);
    if (withLabel)
        addAndMakeVisible (k.label);
}

void ArpDriveEqEditor::selectBand (int index)
{
    selected = jlimit (0, arpdeq::kNumBands - 1, index);

    freqAtt.reset();  gainAtt.reset();  qAtt.reset();
    driveAtt.reset(); typeAtt.reset(); driveOnAtt.reset();
    satAtt.reset();

    using SA = AudioProcessorValueTreeState::SliderAttachment;
    freqAtt  = std::make_unique<SA> (proc.apvts, ArpDriveEqProcessor::bandId (selected, "freq"),  freqKnob.slider);
    gainAtt  = std::make_unique<SA> (proc.apvts, ArpDriveEqProcessor::bandId (selected, "gain"),  gainKnob.slider);
    qAtt     = std::make_unique<SA> (proc.apvts, ArpDriveEqProcessor::bandId (selected, "q"),     qKnob.slider);
    driveAtt = std::make_unique<SA> (proc.apvts, ArpDriveEqProcessor::bandId (selected, "drive"), driveKnob.slider);
    driveOnAtt = std::make_unique<AudioProcessorValueTreeState::ButtonAttachment> (
                     proc.apvts, ArpDriveEqProcessor::bandId (selected, "drvon"), driveOnButton);
    typeAtt  = std::make_unique<AudioProcessorValueTreeState::ComboBoxAttachment> (
                   proc.apvts, ArpDriveEqProcessor::bandId (selected, "type"), typeBox);

    if (auto* sp = param (selected, "sat"))
    {
        satAtt = std::make_unique<ParameterAttachment> (*sp, [this] (float v) { satSelector.setIndex (roundToInt (v)); });
        satAtt->sendInitialUpdate();
    }

    for (int i = 0; i < arpdeq::kNumBands; ++i)
        bandButtons[i].setToggleState (i == selected, dontSendNotification);
    lastType = -1;
    repaint();
}

// ── disposition ──
namespace
{
    constexpr int kRowY    = 406;   // touches de bande, type de filtre, CLIP
    constexpr int kKnobY   = 446;   // haut des boutons
    constexpr int kKnobH   = 126;   // bouton + valeur
    constexpr int kNameY   = 574;   // noms gravés
    constexpr int kCellW   = 130;
    constexpr int kInX     = 26,  kFreqX = 196, kGainX = 330, kQX = 464, kDriveX = 630, kOutX = 876;
}

// touche numérotée : une bande éteinte s'allume (et devient la bande sélectionnée),
// une bande allumée s'éteint. Pour passer d'une bande à l'autre : clic sur son point dans l'écran.
void ArpDriveEqEditor::bandButtonClicked (int i)
{
    const bool on = proc.bands[i].enabled->load() > 0.5f;
    setParam (i, "on", on ? 0.0f : 1.0f);

    if (! on)
        selectBand (i);
    else
        repaint();
}

void ArpDriveEqEditor::resized()
{
    for (int i = 0; i < arpdeq::kNumBands; ++i)
        bandButtons[i].setBounds (104 + i * 38, kRowY - 2, 36, 34);

    typeBox.setBounds (424, kRowY + 1, 150, 26);
    powerButton.setBounds (16, 9, 46, 46);

    inMeter.setBounds (inMeterRect);
    outMeter.setBounds (outMeterRect);
    clipButton.setBounds (outMeterRect.getX() - 4, kRowY, outMeterRect.getWidth() + 14, 30);

    auto place = [] (Knob& k, int x)
    {
        k.slider.setBounds (x, kKnobY, kCellW, kKnobH);
        k.label.setBounds (x, kNameY, kCellW, 20);
    };

    place (inputKnob,  kInX);
    place (freqKnob,   kFreqX);
    place (gainKnob,   kGainX);
    place (qKnob,      kQX);
    place (driveKnob,  kDriveX);
    place (outputKnob, kOutX);

    satSelector.setBounds (kDriveX - 30, kNameY - 2, kCellW + 60, 24);
    driveOnButton.setBounds (kDriveX - 26, 452, 52, 26);
}

// ───────────────────────── conversions ─────────────────────────

float ArpDriveEqEditor::freqToX (float f) const
{
    return graphRect.getX() + graphRect.getWidth() * std::log (f / 20.0f) / std::log (1000.0f);
}

float ArpDriveEqEditor::xToFreq (float x) const
{
    const float p = jlimit (0.0f, 1.0f, (x - graphRect.getX()) / graphRect.getWidth());
    return 20.0f * std::pow (1000.0f, p);
}

float ArpDriveEqEditor::gainToY (float g) const
{
    return graphRect.getCentreY() - g / 24.0f * graphRect.getHeight() * 0.5f;
}

float ArpDriveEqEditor::yToGain (float y) const
{
    return jlimit (-24.0f, 24.0f, (graphRect.getCentreY() - y) / (graphRect.getHeight() * 0.5f) * 24.0f);
}

arpdeq::BandSettings ArpDriveEqEditor::readBand (int b) const
{
    const auto& p = proc.bands[b];
    arpdeq::BandSettings s;
    s.enabled = p.enabled->load() > 0.5f;
    s.type    = jlimit (0, (int) arpdeq::NumBandTypes - 1, (int) std::lround (p.type->load()));
    s.freq    = p.freq->load();
    s.gain    = p.gain->load();
    s.q       = p.q->load();
    s.drive   = p.drive->load();
    s.sat     = arpdeq::satFromChoice ((int) std::lround (p.sat->load()));
    s.satOn   = p.satOn->load() > 0.5f;
    return s;
}

Point<float> ArpDriveEqEditor::nodePos (int, const arpdeq::BandSettings& s) const
{
    return { freqToX (s.freq), gainToY (arpdeq::typeHasGain (s.type) ? s.gain : 0.0f) };
}

int ArpDriveEqEditor::hitTestNode (Point<float> p) const
{
    int best = -1;
    float bestD = 14.0f;

    for (int b = 0; b < arpdeq::kNumBands; ++b)
    {
        const auto s = readBand (b);
        if (! s.enabled)
            continue;

        const float d = nodePos (b, s).getDistanceFrom (p);
        if (d < bestD)
        {
            bestD = d;
            best = b;
        }
    }
    return best;
}

// ───────────────────────── paramètres ─────────────────────────

RangedAudioParameter* ArpDriveEqEditor::param (int band, const char* name) const
{
    return proc.apvts.getParameter (ArpDriveEqProcessor::bandId (band, name));
}

void ArpDriveEqEditor::setParam (int band, const char* name, float plain)
{
    if (auto* p = param (band, name))
    {
        p->beginChangeGesture();
        p->setValueNotifyingHost (jlimit (0.0f, 1.0f, p->convertTo0to1 (plain)));
        p->endChangeGesture();
    }
}

void ArpDriveEqEditor::addBandAt (Point<float> pos)
{
    for (int b = 0; b < arpdeq::kNumBands; ++b)
    {
        if (proc.bands[b].enabled->load() < 0.5f)
        {
            setParam (b, "type", (float) arpdeq::Bell);
            setParam (b, "freq", xToFreq (pos.x));
            setParam (b, "gain", yToGain (pos.y));
            setParam (b, "q", 1.0f);
            setParam (b, "drive", 0.0f);
            setParam (b, "on", 1.0f);
            selectBand (b);
            return;
        }
    }
}

void ArpDriveEqEditor::showBandMenu (int band)
{
    PopupMenu m;
    m.addItem (1, "Bell");
    m.addItem (2, "Low Shelf");
    m.addItem (3, "High Shelf");
    m.addItem (4, "Low Cut");
    m.addItem (5, "High Cut");
    m.addItem (6, "Notch");
    m.addSeparator();
    m.addItem (100, "Delete band");
    m.setLookAndFeel (&lnf);

    Component::SafePointer<ArpDriveEqEditor> safe (this);
    m.showMenuAsync (PopupMenu::Options(), [safe, band] (int result)
    {
        if (safe == nullptr || result == 0)
            return;

        if (result == 100)
            safe->setParam (band, "on", 0.0f);
        else
            safe->setParam (band, "type", (float) (result - 1));
    });
}

// ───────────────────────── souris ─────────────────────────

void ArpDriveEqEditor::mouseDown (const MouseEvent& e)
{
    dragBand = -1;
    if (! graphRect.contains (e.position))
        return;

    const int hit = hitTestNode (e.position);

    if (e.mods.isPopupMenu())
    {
        if (hit >= 0)
        {
            selectBand (hit);
            showBandMenu (hit);
        }
        return;
    }

    if (hit >= 0)
    {
        selectBand (hit);
        dragBand = hit;
        if (auto* pf = param (hit, "freq")) pf->beginChangeGesture();
        if (auto* pg = param (hit, "gain")) pg->beginChangeGesture();
    }
}

void ArpDriveEqEditor::mouseDrag (const MouseEvent& e)
{
    if (dragBand < 0)
        return;

    if (auto* pf = param (dragBand, "freq"))
        pf->setValueNotifyingHost (jlimit (0.0f, 1.0f, pf->convertTo0to1 (xToFreq (e.position.x))));

    if (arpdeq::typeHasGain (readBand (dragBand).type))
        if (auto* pg = param (dragBand, "gain"))
            pg->setValueNotifyingHost (jlimit (0.0f, 1.0f, pg->convertTo0to1 (yToGain (e.position.y))));
}

void ArpDriveEqEditor::mouseUp (const MouseEvent&)
{
    if (dragBand >= 0)
    {
        if (auto* pf = param (dragBand, "freq")) pf->endChangeGesture();
        if (auto* pg = param (dragBand, "gain")) pg->endChangeGesture();
        dragBand = -1;
    }
}

void ArpDriveEqEditor::mouseMove (const MouseEvent& e)
{
    const int h = graphRect.contains (e.position) ? hitTestNode (e.position) : -1;
    if (h != hoverBand)
    {
        hoverBand = h;
        setMouseCursor (h >= 0 ? MouseCursor::PointingHandCursor : MouseCursor::NormalCursor);
    }
}

void ArpDriveEqEditor::mouseExit (const MouseEvent&)
{
    hoverBand = -1;
}

void ArpDriveEqEditor::mouseDoubleClick (const MouseEvent& e)
{
    if (! graphRect.contains (e.position))
        return;

    const int hit = hitTestNode (e.position);
    if (hit >= 0)
        setParam (hit, "on", 0.0f);
    else
        addBandAt (e.position);
}

void ArpDriveEqEditor::mouseWheelMove (const MouseEvent& e, const MouseWheelDetails& w)
{
    if (! graphRect.contains (e.position))
        return;

    int b = hitTestNode (e.position);
    if (b < 0 && proc.bands[selected].enabled->load() > 0.5f)
        b = selected;
    if (b < 0)
        return;

    const float q = proc.bands[b].q->load();
    setParam (b, "q", jlimit (0.1f, 18.0f, q * std::exp (w.deltaY * 2.5f)));
}

// ───────────────────────── façade statique ─────────────────────────

void ArpDriveEqEditor::renderBackground()
{
    const int s = 2;   // rendu @2x pour les écrans Retina
    const int iw = W * s, ih = H * s;
    background = Image (Image::ARGB, iw, ih, true);

    // 1. aluminium brossé, calculé pixel par pixel
    {
        std::vector<uint8_t> rgb;
        metal::renderBrushedAluminium (iw, ih, rgb);

        Image::BitmapData bd (background, Image::BitmapData::writeOnly);
        for (int y = 0; y < ih; ++y)
            for (int x = 0; x < iw; ++x)
            {
                const uint8_t* p = &rgb[((size_t) y * (size_t) iw + (size_t) x) * 3];
                bd.setPixelColour (x, y, Colour (p[0], p[1], p[2]));
            }
    }

    Graphics g (background);
    g.addTransform (AffineTransform::scale ((float) s));

    const float fw = (float) W, fh = (float) H;

    // 2. chanfrein de la façade
    g.setColour (Colours::black.withAlpha (0.55f));
    g.drawRect (0.0f, 0.0f, fw, fh, 1.0f);
    g.setColour (Colours::white.withAlpha (0.85f));
    g.drawLine (1.5f, 1.5f, fw - 1.5f, 1.5f, 1.2f);
    g.drawLine (1.5f, 1.5f, 1.5f, fh - 1.5f, 1.2f);
    g.setColour (Colours::black.withAlpha (0.25f));
    g.drawLine (1.5f, fh - 1.5f, fw - 1.5f, fh - 1.5f, 1.5f);
    g.drawLine (fw - 1.5f, 1.5f, fw - 1.5f, fh - 1.5f, 1.5f);

    // léger vignettage
    g.setGradientFill (ColourGradient (Colours::transparentBlack, fw * 0.5f, fh * 0.45f,
                                       Colours::black.withAlpha (0.16f), 0.0f, 0.0f, true));
    g.fillRect (0.0f, 0.0f, fw, fh);

    // 3. vis
    drawScrew (g, 16, fh - 16.f, 0.8f);   drawScrew (g, fw - 16.f, fh - 16.f, 0.15f);

    // 4. titre gravé
    // en-tête ARP : bouton ON/OFF à gauche (composant), puis "ARP" en gras et le nom du plug-in
    {
        const auto fArp  = makeFont ("Helvetica Neue", 23.0f, Font::bold);
        const auto fName = makeFont ("Helvetica Neue", 23.0f);
        GlyphArrangement ga;
        ga.addLineOfText (fArp, "ARP", 0.0f, 0.0f);
        const float wArp = ga.getBoundingBox (0, -1, true).getWidth();

        drawEngraved (g, "ARP", { 76, 17, wArp + 4.0f, 30 }, fArp, Justification::centredLeft, Colour (0xff1f2328));
        drawEngraved (g, "DRIVE EQ", { 76 + wArp + 9.0f, 17, 220, 30 }, fName, Justification::centredLeft, Colour (0xff5d636b));
    }
    drawEngraved (g, "P E R - B A N D   S A T U R A T I O N   E Q U A L I Z E R",
                  { fw - 560.f, 24, 520, 24 }, makeFont ("Helvetica Neue", 11.5f, Font::bold),
                  Justification::centredRight, kInkSoft);

    drawGrooveH (g, 62.0f, 32.0f, fw - 32.0f);

    // 5. découpes des VU-mètres (la fenêtre noire est dessinée par le composant)
    for (auto mr : { inMeterRect.toFloat(), outMeterRect.toFloat() })
    {
        auto frame = mr.expanded (6.0f);
        g.setGradientFill (ColourGradient (Colour (0xff6c7179), 0, frame.getY(),
                                           Colour (0xfff7f8f9), 0, frame.getBottom(), false));
        g.fillRoundedRectangle (frame, 9.0f);
        g.setColour (Colours::black.withAlpha (0.35f));
        g.drawRoundedRectangle (frame, 9.0f, 0.8f);
        g.setColour (Colour (0xff0a0c0f));
        g.fillRoundedRectangle (mr, 6.0f);
    }

    // 6. écran encastré
    {
        auto frame = graphRect.expanded (7.0f);
        // chanfrein du découpage : sombre en haut (dans l'ombre), clair en bas (reçoit la lumière)
        g.setGradientFill (ColourGradient (Colour (0xff6c7179), 0, frame.getY(),
                                           Colour (0xfff7f8f9), 0, frame.getBottom(), false));
        g.fillRoundedRectangle (frame, 9.0f);
        g.setColour (Colours::black.withAlpha (0.35f));
        g.drawRoundedRectangle (frame, 9.0f, 0.8f);

        g.setGradientFill (ColourGradient (kScreenTop, 0, graphRect.getY(), kScreenBot, 0, graphRect.getBottom(), false));
        g.fillRoundedRectangle (graphRect, 6.0f);

        Path clip;
        clip.addRoundedRectangle (graphRect, 6.0f);
        Graphics::ScopedSaveState ss (g);
        g.reduceClipRegion (clip);

        // ombre intérieure en haut et à gauche
        g.setGradientFill (ColourGradient (Colours::black.withAlpha (0.6f), 0, graphRect.getY(),
                                           Colours::transparentBlack, 0, graphRect.getY() + 16.0f, false));
        g.fillRect (graphRect);
        g.setGradientFill (ColourGradient (Colours::black.withAlpha (0.35f), graphRect.getX(), 0,
                                           Colours::transparentBlack, graphRect.getX() + 10.0f, 0, false));
        g.fillRect (graphRect);

        // grille
        const float gx = graphRect.getX(), gr = graphRect.getRight();
        const float gy = graphRect.getY(), gb = graphRect.getBottom();

        static const float freqs[] = { 50.f, 100.f, 200.f, 500.f, 1000.f, 2000.f, 5000.f, 10000.f };
        static const char* freqNames[] = { "50", "100", "200", "500", "1k", "2k", "5k", "10k" };

        g.setFont (makeFont ("Helvetica Neue", 10.0f));
        for (int i = 0; i < 8; ++i)
        {
            const float x = freqToX (freqs[i]);
            g.setColour (Colours::white.withAlpha (0.06f));
            g.drawLine (x, gy, x, gb, 1.0f);
            g.setColour (Colour (0xff8d939b).withAlpha (0.75f));
            g.drawText (freqNames[i], Rectangle<float> (x + 3, gb - 16, 34, 14), Justification::centredLeft, false);
        }

        for (int d = -18; d <= 18; d += 6)
        {
            const float y = gainToY ((float) d);
            g.setColour (Colours::white.withAlpha (d == 0 ? 0.20f : 0.06f));
            g.drawLine (gx, y, gr, y, d == 0 ? 1.3f : 1.0f);
            g.setColour (Colour (0xff8d939b).withAlpha (0.75f));
            g.drawText ((d > 0 ? "+" : "") + String (d), Rectangle<float> (gx + 5, y - 14, 34, 13),
                        Justification::centredLeft, false);
        }
    }

    // 7. zone de commandes
    drawGrooveH (g, 397.0f, 24.0f, fw - 24.0f);
    drawGrooveH (g, 440.0f, 24.0f, fw - 24.0f);

    // encadré gravé autour du Drive (réglage de saturation propre à la bande)
    {
        auto box = Rectangle<float> ((float) kDriveX - 30.0f, 448.0f, (float) kCellW + 60.0f, 154.0f);
        g.setColour (Colours::black.withAlpha (0.28f));
        g.drawRoundedRectangle (box, 7.0f, 1.0f);
        g.setColour (Colours::white.withAlpha (0.75f));
        g.drawRoundedRectangle (box.translated (0.8f, 1.0f), 7.0f, 1.0f);

    }

    drawGrooveV (g, 178.0f, 452.0f, 600.0f);
    drawGrooveV (g, 832.0f, 452.0f, 600.0f);


}

// ───────────────────────── analyseur ─────────────────────────

void ArpDriveEqEditor::updateSpectrum()
{
    int got = proc.pullAnalyserSamples (pullBuf.data(), (int) pullBuf.size());

    if (got == 0)   // à l'arrêt : on fait retomber le spectre
    {
        got = 512;
        std::fill (pullBuf.begin(), pullBuf.begin() + got, 0.0f);
    }

    if (got >= kFFT)
    {
        std::copy (pullBuf.begin() + (got - kFFT), pullBuf.begin() + got, ring.begin());
    }
    else
    {
        std::copy (ring.begin() + got, ring.end(), ring.begin());
        std::copy (pullBuf.begin(), pullBuf.begin() + got, ring.end() - got);
    }

    std::copy (ring.begin(), ring.end(), fftData.begin());
    std::fill (fftData.begin() + kFFT, fftData.end(), 0.0f);
    window.multiplyWithWindowingTable (fftData.data(), (size_t) kFFT);
    fft.performFrequencyOnlyForwardTransform (fftData.data());

    const float binHz = (float) (proc.sampleRateAtomic.load() / (double) kFFT);
    const int cols = (int) specDb.size();

    for (int i = 0; i < cols; ++i)
    {
        const float f0 = xToFreq (graphRect.getX() + (float) i - 0.5f);
        const float f1 = xToFreq (graphRect.getX() + (float) i + 0.5f);
        const float b0 = f0 / binHz, b1 = f1 / binHz;

        float mag = 0.0f;
        if (b1 - b0 < 1.0f)
        {
            const float bc = 0.5f * (b0 + b1);
            const int k = jlimit (0, kFFT / 2 - 2, (int) bc);
            const float fr = bc - (float) k;
            mag = fftData[(size_t) k] * (1.0f - fr) + fftData[(size_t) k + 1] * fr;
        }
        else
        {
            const int k0 = jmax (1, (int) std::ceil (b0));
            const int k1 = jmin (kFFT / 2 - 1, (int) std::floor (b1));
            for (int k = k0; k <= k1; ++k)
                mag = jmax (mag, fftData[(size_t) k]);
        }

        const float dB = Decibels::gainToDecibels (mag / ((float) kFFT * 0.25f), -120.0f);
        float& s = specDb[(size_t) i];
        s += (dB - s) * (dB > s ? 0.6f : 0.12f);
    }
}

void ArpDriveEqEditor::updateMeters()
{
    const uint32 now = Time::getMillisecondCounter();
    const float dt = jlimit (0.001f, 0.2f, (float) (now - lastMeterMs) * 0.001f);
    lastMeterMs = now;

    for (int m = 0; m < 2; ++m)
    {
        auto& st = meterState[m];
        int over[2];
        const bool clipOn = proc.clipPtr->load() > 0.5f;

        for (int c = 0; c < 2; ++c)
        {
            const float pk = proc.readAndResetMeter (m == 0 ? proc.meterIn[c] : proc.meterOut[c]);
            const float db = Decibels::gainToDecibels (pk, -100.0f);

            st.level[c] = jmax (db, st.level[c] - 26.0f * dt);   // retombée 26 dB/s

            if (db >= st.hold[c]) { st.hold[c] = db; st.holdTime[c] = 1.5f; }
            else if ((st.holdTime[c] -= dt) <= 0.0f) st.hold[c] -= 30.0f * dt;

            // rouge : 0 dBFS atteint ; ambre (sortie) : le clipper travaille (plafond -0,3 dBFS atteint)
            int kind = 0;
            if (pk >= 0.9999f) kind = 2;
            else if (m == 1 && clipOn && pk >= ArpDriveEqProcessor::kClipCeiling * 0.998f) kind = 1;

            if (kind > 0 && (kind >= st.overKind[c] || st.overTime[c] <= 0.0f))
            {
                st.overKind[c] = kind;
                st.overTime[c] = 1.2f;
            }
            else
            {
                st.overTime[c] = jmax (0.0f, st.overTime[c] - dt);
            }
            over[c] = st.overTime[c] > 0.0f ? st.overKind[c] : 0;
        }

        (m == 0 ? inMeter : outMeter).setLevels (st.level, st.hold, over);
    }
}

void ArpDriveEqEditor::timerCallback()
{
    updateSpectrum();
    updateMeters();

    // état des sélecteurs de bande (allumés à moitié si la bande est active)
    for (int i = 0; i < arpdeq::kNumBands; ++i)
    {
        const int en = proc.bands[i].enabled->load() > 0.5f ? 1 : 0;
        if (en != lastEnabled[i])
        {
            lastEnabled[i] = en;
            bandButtons[i].getProperties().set ("bandOn", en == 1);
            bandButtons[i].repaint();
        }
    }

    // gain / drive indisponibles selon le type de filtre
    const int t = jlimit (0, (int) arpdeq::NumBandTypes - 1, (int) std::lround (proc.bands[selected].type->load()));
    if (t != lastType)
    {
        lastType = t;
        const bool hasGain = arpdeq::typeHasGain (t), hasDrive = arpdeq::typeHasDrive (t);
        gainKnob.slider.setEnabled (hasGain);   gainKnob.slider.setAlpha (hasGain ? 1.0f : 0.35f);
        gainKnob.label.setAlpha (hasGain ? 1.0f : 0.35f);
        driveKnob.slider.setEnabled (hasDrive); driveKnob.slider.setAlpha (hasDrive ? 1.0f : 0.35f);
        satSelector.setEnabled (hasDrive);      satSelector.setAlpha (hasDrive ? 1.0f : 0.35f);
        driveOnButton.setEnabled (hasDrive);    driveOnButton.setAlpha (hasDrive ? 1.0f : 0.35f);
    }

    repaint (graphRect.getSmallestIntegerContainer().expanded (2));
}

// ───────────────────────── graphique dynamique ─────────────────────────

void ArpDriveEqEditor::drawGraph (Graphics& g)
{
    Graphics::ScopedSaveState ss (g);
    Path clip;
    clip.addRoundedRectangle (graphRect, 6.0f);
    g.reduceClipRegion (clip);

    const float gx = graphRect.getX(), gr = graphRect.getRight();
    const float gy = graphRect.getY(), gb = graphRect.getBottom();
    const float zeroY = gainToY (0.0f);

    // 1. spectre
    {
        Path sp;
        sp.startNewSubPath (gx, gb);
        for (size_t i = 0; i < specDb.size(); ++i)
        {
            const float v = jlimit (0.0f, 1.0f, (specDb[i] + 96.0f) / 90.0f);
            sp.lineTo (gx + (float) i, gb - v * graphRect.getHeight());
        }
        sp.lineTo (gr, gb);
        sp.closeSubPath();

        g.setGradientFill (ColourGradient (kAccent.withAlpha (0.30f), 0, gy,
                                           kAccent.withAlpha (0.03f), 0, gb, false));
        g.fillPath (sp);
    }

    // 2. courbes de réponse (calculées à la fréquence du moteur, suréchantillonnée)
    const double fs = proc.sampleRateAtomic.load() * (double) proc.osFactorAtomic.load();
    arpdeq::BandSettings st[arpdeq::kNumBands];
    arpdeq::Coeffs co[arpdeq::kNumBands];
    bool any = false;

    for (int b = 0; b < arpdeq::kNumBands; ++b)
    {
        st[b] = readBand (b);
        if (st[b].enabled)
        {
            any = true;
            co[b] = arpdeq::designBand (st[b].type, fs, st[b].freq, st[b].gain, st[b].q);
        }
    }

    if (any)
    {
        const int steps = (int) (graphRect.getWidth() / 2.0f);
        Path total, selPath;

        for (int i = 0; i <= steps; ++i)
        {
            const float x = gx + graphRect.getWidth() * (float) i / (float) steps;
            const double f = (double) xToFreq (x);

            double db = 0.0;
            for (int b = 0; b < arpdeq::kNumBands; ++b)
                if (st[b].enabled)
                    db += 10.0 * std::log10 (arpdeq::magnitudeSq (co[b], f, fs));

            const float y = jlimit (gy - 20.0f, gb + 20.0f, gainToY ((float) db));
            if (i == 0) total.startNewSubPath (x, y); else total.lineTo (x, y);

            if (st[selected].enabled)
            {
                const double sdb = 10.0 * std::log10 (arpdeq::magnitudeSq (co[selected], f, fs));
                const float sy = jlimit (gy - 20.0f, gb + 20.0f, gainToY ((float) sdb));
                if (i == 0) selPath.startNewSubPath (x, sy); else selPath.lineTo (x, sy);
            }
        }

        if (st[selected].enabled)
        {
            Path sf = selPath;
            sf.lineTo (gr, zeroY);
            sf.lineTo (gx, zeroY);
            sf.closeSubPath();
            g.setColour (bandColour (selected).withAlpha (0.20f));
            g.fillPath (sf);
        }

        Path fillP = total;
        fillP.lineTo (gr, zeroY);
        fillP.lineTo (gx, zeroY);
        fillP.closeSubPath();
        g.setGradientFill (ColourGradient (kAccentHi.withAlpha (0.14f), 0, gy,
                                           kAccentHi.withAlpha (0.03f), 0, gb, false));
        g.fillPath (fillP);

        g.setColour (kAccent.withAlpha (0.25f));
        g.strokePath (total, PathStrokeType (6.0f, PathStrokeType::curved));
        g.setColour (kAccentHi);
        g.strokePath (total, PathStrokeType (2.0f, PathStrokeType::curved));
    }
    else
    {
        g.setColour (Colour (0xff8d939b));
        g.setFont (makeFont ("Georgia", 16.0f));
        g.drawText ("Double-cliquez dans le graphique pour ajouter une bande",
                    graphRect, Justification::centred, false);
    }

    // 3. points de bande
    for (int b = 0; b < arpdeq::kNumBands; ++b)
    {
        if (! st[b].enabled)
            continue;

        const auto pos = nodePos (b, st[b]);
        const bool sel = (b == selected), hov = (b == hoverBand);
        const float r = (sel || hov) ? 10.5f : 9.0f;
        const auto col = bandColour (b);

        if (arpdeq::typeHasDrive (st[b].type) && st[b].satOn && st[b].drive > 0.01f)
        {
            const float d = st[b].drive;
            g.setColour (kDrive.withAlpha (0.10f + 0.25f * d));
            g.fillEllipse (pos.x - r - 10.0f, pos.y - r - 10.0f, (r + 10.0f) * 2.0f, (r + 10.0f) * 2.0f);

            Path arc;
            arc.addCentredArc (pos.x, pos.y, r + 5.0f, r + 5.0f, 0.0f, 0.0f,
                               jmax (0.05f, d) * MathConstants<float>::twoPi, true);
            g.setColour (kDrive);
            g.strokePath (arc, PathStrokeType (3.0f, PathStrokeType::curved, PathStrokeType::rounded));

            // type de saturation sous le point
            g.setColour (kAccentHi.withAlpha (0.85f));
            g.setFont (makeFont ("Helvetica Neue", 9.5f, Font::bold));
            g.drawText (String (arpdeq::satName (st[b].sat)).toUpperCase(),
                        Rectangle<float> (pos.x - 45.0f, pos.y + r + 9.0f, 90.0f, 12.0f),
                        Justification::centred, false);
        }

        g.setColour (Colours::black.withAlpha (0.5f));
        g.fillEllipse (pos.x - r + 1.0f, pos.y - r + 2.0f, r * 2, r * 2);
        g.setGradientFill (ColourGradient (col.brighter (0.4f), pos.x - r * 0.3f, pos.y - r * 0.4f,
                                           col.darker (0.5f), pos.x + r, pos.y + r, true));
        g.fillEllipse (pos.x - r, pos.y - r, r * 2, r * 2);

        g.setColour (sel ? Colours::white : Colours::black.withAlpha (0.6f));
        g.drawEllipse (pos.x - r, pos.y - r, r * 2, r * 2, sel ? 2.0f : 1.0f);

        g.setColour (Colours::black.withAlpha (0.85f));
        g.setFont (makeFont ("Helvetica Neue", 11.0f, Font::bold));
        g.drawText (String (b + 1), Rectangle<float> (pos.x - r, pos.y - r, r * 2, r * 2),
                    Justification::centred, false);
    }

    // 4. reflet de la vitre
    g.setGradientFill (ColourGradient (Colours::white.withAlpha (0.055f), gx, gy,
                                       Colours::white.withAlpha (0.0f), gx + graphRect.getWidth() * 0.35f,
                                       gy + graphRect.getHeight() * 0.9f, false));
    g.fillRect (graphRect);
}

void ArpDriveEqEditor::paint (Graphics& g)
{
    g.drawImage (background, getLocalBounds().toFloat());
    drawGraph (g);
}
