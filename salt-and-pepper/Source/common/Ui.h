#pragma once
#include "Suite.h"
#include "BinaryData.h"

namespace shx
{
using juce::Graphics; using juce::Colour; using juce::Rectangle; using juce::Justification; using juce::Path; using juce::Component;
using RF = Rectangle<float>;

//==============================================================================
struct Fonts
{
    juce::Typeface::Ptr nunito = juce::Typeface::createSystemTypefaceFor (BinaryData::Nunito_ttf, BinaryData::Nunito_ttfSize),
                        script = juce::Typeface::createSystemTypefaceFor (BinaryData::Script_ttf, BinaryData::Script_ttfSize),
                        fredoka = juce::Typeface::createSystemTypefaceFor (BinaryData::Fredoka_ttf, BinaryData::Fredoka_ttfSize);
};
inline Fonts& fonts() { static juce::SharedResourcePointer<Fonts> f; return *f; }
inline juce::Font sans (float h) { return juce::Font (fonts().nunito).withHeight (h); }
inline juce::Font round_ (float h) { return juce::Font (fonts().fredoka).withHeight (h); }
inline juce::Font script (float h) { return juce::Font (fonts().script).withHeight (h); }

namespace col
{
    const Colour navy (0xff1a2c4a), ink (0xff16233b), ice (0xffdfeafa), sky (0xff8fb2e0), mid (0xff5f86bd), deep (0xff2d4a75), cream (0xfffbeed3), gold (0xfff6cf74), amber (0xffe59a3c), white (0xffffffff);
    const Colour orange (0xfff26f27), orangeDk (0xffb8460f), yellow (0xfffec31d), choc (0xff231512), lilac (0xffb57bf5), pinkCat (0xffe58be0), catBlue (0xff1c97d8);
    const Colour pink (0xffff5fae), pinkSoft (0xffffb3d5), black (0xff120d11), panel (0xff1b1419), pinkDk (0xff6d2a4b);
}
inline void text (Graphics& g, const String& s, RF r, const juce::Font& f, Colour c, Justification j = Justification::centred) { g.setFont (f); g.setColour (c); g.drawText (s, r, j, false); }
inline Path arc (float cx, float cy, float r, float a0, float a1) { Path p; p.addCentredArc (cx, cy, r, r, 0, a0, a1, true); return p; }
inline void neon (Graphics& g, const Path& p, Colour c, float w) { g.setColour (c.withAlpha (0.14f)); g.strokePath (p, juce::PathStrokeType (w * 5, juce::PathStrokeType::curved, juce::PathStrokeType::rounded)); g.setColour (c.withAlpha (0.28f)); g.strokePath (p, juce::PathStrokeType (w * 2.5f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded)); g.setColour (c); g.strokePath (p, juce::PathStrokeType (w, juce::PathStrokeType::curved, juce::PathStrokeType::rounded)); }
inline void stitched (Graphics& g, RF r, float rad, Colour fill, Colour thread)
{
    g.setColour (juce::Colours::black.withAlpha (0.18f)); g.fillRoundedRectangle (r.translated (0, 4), rad);
    g.setGradientFill ({ fill.brighter (0.12f), r.getX(), r.getY(), fill.darker (0.06f), r.getX(), r.getBottom(), false }); g.fillRoundedRectangle (r, rad);
    Path p, d; p.addRoundedRectangle (r.reduced (6), rad - 5); const float dash[] { 6, 5 }; juce::PathStrokeType (1.8f).createDashedStroke (d, p, dash, 2); g.setColour (thread); g.fillPath (d);
}
/** Pale moulded panel used by all the baby-blue plugins. */
inline void icePanel (Graphics& g, RF r, float rad = 16)
{
    g.setColour (juce::Colours::black.withAlpha (0.14f)); g.fillRoundedRectangle (r.translated (0, 3), rad);
    g.setGradientFill ({ Colour (0xffcfe0f6), r.getX(), r.getY(), Colour (0xffa9c5ea), r.getX(), r.getBottom(), false }); g.fillRoundedRectangle (r, rad);
    g.setColour (juce::Colours::white.withAlpha (0.55f)); g.drawRoundedRectangle (r.reduced (1.5f), rad, 2); g.setColour (col::mid.withAlpha (0.6f)); g.drawRoundedRectangle (r, rad, 1.2f);
}
inline void darkScreen (Graphics& g, RF r, float rad = 12)
{
    g.setGradientFill ({ Colour (0xff0f1a2c), r.getX(), r.getY(), Colour (0xff223a59), r.getX(), r.getBottom(), false }); g.fillRoundedRectangle (r, rad);
    g.setColour (Colour (0xff0b1423)); g.drawRoundedRectangle (r, rad, 2.5f);
}

//==============================================================================
enum class Look { BabyKnob, BabyRing, BabyBox, BabyFader, MetalFader, BabySlider, CatDial, CatSlider, PinkKnob, PinkSlider, VynoKnob, VynoSlider, SkinKnob, SkinBox, SkinFader, GhostKnob, GhostBox };

/** One slider class that wears every skin. Double-click types a value, Alt-click resets. */
class Knob : public juce::Slider
{
public:
    Knob (SuiteProcessor& pr, const String& id, Look l) : proc (pr), look (l)
    {
        const bool horiz = l == Look::BabySlider || l == Look::CatSlider || l == Look::PinkSlider || l == Look::VynoSlider, vert = l == Look::SkinFader || l == Look::BabyFader || l == Look::MetalFader || l == Look::BabyRing;
        setSliderStyle (horiz ? LinearHorizontal : vert ? LinearVertical : l == Look::BabyBox || l == Look::SkinBox || l == Look::GhostBox ? LinearBarVertical : RotaryHorizontalVerticalDrag);
        if (l == Look::BabyBox || l == Look::SkinBox || l == Look::GhostBox) setSliderStyle (RotaryHorizontalVerticalDrag);
        setTextBoxStyle (NoTextBox, true, 0, 0); setMouseDragSensitivity (220); setPopupMenuEnabled (false); setDoubleClickReturnValue (false, 0); setRotaryParameters (juce::degreesToRadians (225.0f), juce::degreesToRadians (495.0f), true);
        setMouseCursor (juce::MouseCursor::PointingHandCursor); if (id.isNotEmpty()) attach (id);
    }
    void attach (const String& id) { if (id == pid) return; att.reset(); pid = id; att = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (proc.apvts, id, *this); if (auto* p = proc.apvts.getParameter (id)) { setTooltip (p->getName (64)); setTitle (p->getName (64)); } }
    String pid, caption, suffix; bool large = false, royal = false; Colour tint = col::amber; std::function<String (double)> fmt;
    String shown() { if (fmt) return fmt (getValue()); return getTextFromValue (getValue()).upToFirstOccurrenceOf (" ", false, false); }
    float prop() { return (float) valueToProportionOfLength (getValue()); }

    void mouseDown (const juce::MouseEvent& e) override
    {
        proc.undo.beginNewTransaction();
        if (e.mods.isAltDown()) { reset(); return; }
        Slider::mouseDown (e);
    }
    void mouseDoubleClick (const juce::MouseEvent&) override
    {
        ed = std::make_unique<juce::TextEditor>(); auto r = getLocalBounds().withSizeKeepingCentre (jmax (54, jmin (getWidth(), 90)), 26); addAndMakeVisible (*ed); ed->setBounds (r); ed->setFont (sans (17)); ed->setJustification (Justification::centred); ed->setText (shown(), false); ed->selectAll(); ed->grabKeyboardFocus();
        auto done = [this] (bool take) { if (ed == nullptr) return; const auto t = ed->getText(); juce::MessageManager::callAsync ([s = juce::Component::SafePointer<Knob> (this)] { if (s) s->ed.reset(); }); if (take && t.containsAnyOf ("0123456789")) setValue (getValueFromText (t), juce::sendNotificationSync); };
        ed->onReturnKey = [done] { done (true); }; ed->onEscapeKey = [done] { done (false); }; ed->onFocusLost = [done] { done (true); };
    }
    void reset() { if (auto* p = proc.apvts.getParameter (pid)) { p->beginChangeGesture(); p->setValueNotifyingHost (p->getDefaultValue()); p->endChangeGesture(); } }
    void mouseEnter (const juce::MouseEvent& e) override { Slider::mouseEnter (e); repaint(); }
    void mouseExit (const juce::MouseEvent& e) override { Slider::mouseExit (e); repaint(); }

    void paint (Graphics& g) override
    {
        auto b = getLocalBounds().toFloat(); const float p = prop(); const bool hot = isMouseOverOrDragging(); if (! isEnabled()) g.setOpacity (0.5f);
        const float a0 = juce::degreesToRadians (-135.0f), a1 = juce::degreesToRadians (135.0f), ang = a0 + (a1 - a0) * p;
        switch (look)
        {
            case Look::BabyKnob:
            {
                auto c = b.withSizeKeepingCentre (jmin (b.getWidth(), b.getHeight()), jmin (b.getWidth(), b.getHeight())).reduced (4); const float cx = c.getCentreX(), cy = c.getCentreY(), r = c.getWidth() / 2;
                for (int i = 0; i <= 10; ++i) { const float a = a0 + (a1 - a0) * (float) i / 10; g.setColour (col::deep.withAlpha (0.75f)); g.drawLine (cx + std::sin (a) * r * 0.93f, cy - std::cos (a) * r * 0.93f, cx + std::sin (a) * r, cy - std::cos (a) * r, 2); }
                g.setColour (juce::Colours::black.withAlpha (0.25f)); g.fillEllipse (c.reduced (r * 0.14f).translated (0, 4));
                g.setGradientFill ({ Colour (0xfff2f7ff), cx, cy - r, Colour (0xff6f93c6), cx, cy + r, false }); g.fillEllipse (c.reduced (r * 0.12f)); g.setColour (col::deep); g.drawEllipse (c.reduced (r * 0.12f), 1.5f);
                g.setGradientFill ({ Colour (0xff89a9d6), cx, cy - r * .7f, Colour (0xffdbe8fa), cx, cy + r * .7f, false }); g.fillEllipse (c.reduced (r * 0.22f));
                g.setGradientFill ({ Colour (0xfff7fbff), cx - r * .3f, cy - r * .5f, Colour (0xffb4cbec), cx + r * .3f, cy + r * .6f, false }); g.fillEllipse (c.reduced (r * 0.29f));
                g.setColour (hot ? col::amber : col::navy); g.drawLine (cx + std::sin (ang) * r * 0.62f, cy - std::cos (ang) * r * 0.62f, cx + std::sin (ang) * r * 0.86f, cy - std::cos (ang) * r * 0.86f, 4);
                if (! large) text (g, shown(), c.reduced (r * 0.3f, r * .5f).expanded (6, 0), sans (jmin (22.0f, r * 0.46f)), col::navy);
                break;
            }
            case Look::GhostKnob:
            {
                const float d = jmin (b.getWidth(), b.getHeight()), r = d / 2 - 3, cx = b.getCentreX(), cy = b.getCentreY(); RF c (cx - r, cy - r, r * 2, r * 2); const bool two = getMinimum() < 0 && getMaximum() > 0; const float z = two ? a0 + (a1 - a0) * (float) valueToProportionOfLength (0) : a0;
                for (int i = 0; i <= 20; ++i) { const float a = a0 + (a1 - a0) * (float) i / 20, o = i % 5 == 0 ? r * .84f : r * .9f; g.setColour (Colour (0xffb9b4c0).withAlpha (i % 5 == 0 ? .95f : .5f)); g.drawLine (cx + std::sin (a) * o, cy - std::cos (a) * o, cx + std::sin (a) * r, cy - std::cos (a) * r, i % 5 == 0 ? 2.2f : 1.4f); }
                g.setColour (Colour (0xff2b2830)); g.strokePath (arc (cx, cy, r * .76f, a0, a1), juce::PathStrokeType (r * .07f)); g.setColour (hot ? Colour (0xffffffff) : Colour (0xffd9d2e6)); if (std::abs (ang - z) > .01f) g.strokePath (arc (cx, cy, r * .76f, jmin (z, ang), jmax (z, ang)), juce::PathStrokeType (r * .07f));
                g.setColour (juce::Colours::black.withAlpha (.55f)); g.fillEllipse (c.reduced (r * .3f).translated (0, r * .08f)); g.setGradientFill ({ Colour (0xff55505c), cx - r * .3f, cy - r * .6f, Colour (0xff111014), cx + r * .2f, cy + r * .6f, false }); g.fillEllipse (c.reduced (r * .32f)); g.setColour (Colour (0xffa29cab)); g.drawEllipse (c.reduced (r * .32f), 1.6f);
                g.setColour (juce::Colours::white); g.drawLine (cx + std::sin (ang) * r * .3f, cy - std::cos (ang) * r * .3f, cx + std::sin (ang) * r * .64f, cy - std::cos (ang) * r * .64f, r * .075f + 1); if (isMouseOverOrDragging()) bubble (g, { cx - 46, cy - 14, 92, 28 }); break;
            }
            case Look::GhostBox:
                g.setColour (Colour (0xff0b0a0d)); g.fillRoundedRectangle (b.reduced (1.5f), 6); g.setColour (hot ? juce::Colours::white : Colour (0xff857e8f)); g.drawRoundedRectangle (b.reduced (1.5f), 6, 1.5f); text (g, shown() + suffix, b.reduced (6, 0), sans (jmin (19.0f, b.getHeight() * .62f)), juce::Colours::white); break;
            case Look::BabyRing:
            {
                const float cx = b.getCentreX(), top = 24, bot = b.getHeight() - 24; RF tr (cx - 5, top - 14, 10, bot - top + 28); g.setColour (col::ink); g.fillRoundedRectangle (tr, 5); g.setColour (juce::Colours::white.withAlpha (0.4f)); g.drawRoundedRectangle (tr, 5, 1.2f);
                thumb (g, cx, getPositionOfValue (getValue()), 20, hot); break;
            }
            case Look::BabySlider:
            {
                const float cy = b.getCentreY(), x = getPositionOfValue (getValue()); g.setColour (col::mid); g.fillRoundedRectangle (14, cy - 2.5f, b.getWidth() - 28, 5, 2.5f); g.setColour (col::amber); g.fillRoundedRectangle (14, cy - 2.5f, jmax (0.0f, x - 14), 5, 2.5f); thumb (g, x, cy, 15, hot); break;
            }
            case Look::BabyBox:
            {
                auto r = b.reduced (1.5f); g.setGradientFill ({ Colour (0xff1d3152), 0, 0, Colour (0xff3c5c8b), 0, b.getHeight(), false }); g.fillRoundedRectangle (r, 5); g.setColour (hot ? col::gold : Colour (0xffb9d0ef)); g.drawRoundedRectangle (r, 5, 1.6f);
                text (g, shown(), r, sans (jmin (19.0f, b.getHeight() * 0.68f)), col::white); break;
            }
            case Look::BabyFader: case Look::MetalFader:
            {
                const bool metal = look == Look::MetalFader; const float cx = b.getCentreX(), y = getPositionOfValue (getValue()), hw = metal ? 19.0f : jmin (17.0f, b.getWidth() / 2 - 2), hh = metal ? 28.0f : 13.0f;
                g.setColour (col::ink); g.fillRoundedRectangle (cx - 4, 6, 8, b.getHeight() - 12, 4); g.setColour (juce::Colours::white.withAlpha (0.35f)); g.drawRoundedRectangle (cx - 4, 6, 8, b.getHeight() - 12, 4, 1);
                RF t (cx - hw, y - hh, hw * 2, hh * 2); g.setColour (juce::Colours::black.withAlpha (0.35f)); g.fillRoundedRectangle (t.translated (0, 5), 6);
                juce::ColourGradient gr (metal ? Colour (0xfff4f6f8) : Colour (0xffe6f0ff), cx, t.getY(), metal ? Colour (0xff8b9199) : Colour (0xff5b82b8), cx, t.getBottom(), false); gr.addColour (0.46, metal ? Colour (0xffaab0b8) : Colour (0xff9dbce6)); gr.addColour (0.54, metal ? Colour (0xffe9ecef) : Colour (0xffc3d8f5)); g.setGradientFill (gr); g.fillRoundedRectangle (t, 6);
                g.setColour (hot ? col::amber : col::ink); g.fillRect (cx - hw + 3, y - 1.5f, hw * 2 - 6, 3.0f); g.setColour (col::ink.withAlpha (0.8f)); g.drawRoundedRectangle (t, 6, 1.4f); break;
            }
            case Look::CatDial:
            {
                const float r = jmin (b.getWidth(), b.getHeight()) / 2, cx = b.getCentreX(), cy = b.getCentreY(); g.setColour (Colour (0xff17100f)); g.fillEllipse (cx - r, cy - r, r * 2, r * 2); g.setColour (juce::Colours::black); g.drawEllipse (cx - r + 2, cy - r + 2, r * 2 - 4, r * 2 - 4, 4);
                const float w = r * 0.13f, rr = r - w * 1.15f; g.setColour (Colour (0xff3a2a33)); g.strokePath (arc (cx, cy, rr, a0, a1), juce::PathStrokeType (w, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
                g.setGradientFill ({ col::lilac, cx, cy - r, col::pinkCat, cx, cy + r, false }); if (p > 0.002f) g.strokePath (arc (cx, cy, rr, a0, ang), juce::PathStrokeType (w, juce::PathStrokeType::curved, juce::PathStrokeType::rounded)); if (hot) { g.setColour (juce::Colours::white.withAlpha (0.25f)); g.drawEllipse (cx - rr + w, cy - rr + w, (rr - w) * 2, (rr - w) * 2, 1.5f); }
                text (g, shown(), { cx - r, cy - r * 0.36f, r * 2, r * 0.45f }, round_ (r * 0.42f), col::white); text (g, caption, { cx - r, cy + r * 0.1f, r * 2, r * 0.3f }, round_ (r * 0.25f), col::white.withAlpha (0.9f)); break;
            }
            case Look::CatSlider:
            {
                auto r = b.reduced (1); g.setColour (Colour (0xff17100f)); g.fillRoundedRectangle (r, r.getHeight() / 2); const float x = getPositionOfValue (getValue()); g.setGradientFill ({ Colour (0xff8d55c9), 0, 0, col::lilac, b.getWidth(), 0, false }); auto f = r.reduced (4); f.setRight (jmax (f.getX() + 6, x)); if (! large) g.fillRoundedRectangle (f, f.getHeight() / 2);
                g.setColour (hot ? col::white : Colour (0xffe9dcff)); g.fillRoundedRectangle (jlimit (4.0f, b.getWidth() - 11, x - 3.5f), 4, 7, b.getHeight() - 8, 3.5f); break;
            }
            case Look::PinkKnob: case Look::VynoKnob:
            {
                const bool v = look == Look::VynoKnob; const float r = jmin (b.getWidth(), b.getHeight()) / 2 - 7, cx = b.getCentreX(), cy = b.getCentreY(); const Colour c = v ? tint : col::pink; const auto lo = getMinimum() < 0 ? (a0 + a1) / 2 : a0;
                g.setColour (Colour (0xff463540)); g.strokePath (arc (cx, cy, r, a0, a1), juce::PathStrokeType (3)); if (std::abs (ang - lo) > 0.01f) neon (g, arc (cx, cy, r, jmin (ang, lo), jmax (ang, lo)), c, hot ? 4.5f : 3.5f);
                for (int i = 0; i <= 10; ++i) { const float a = a0 + (a1 - a0) * (float) i / 10; g.setColour (juce::Colours::white.withAlpha (0.35f)); g.drawLine (cx + std::sin (a) * (r + 3), cy - std::cos (a) * (r + 3), cx + std::sin (a) * (r + 6), cy - std::cos (a) * (r + 6), 1.2f); }
                const float k = r * 0.77f; g.setColour (juce::Colours::black.withAlpha (0.6f)); g.fillEllipse (cx - k, cy - k + 4, k * 2, k * 2); g.setGradientFill ({ v ? Colour (0xff6d5a86) : Colour (0xff8a8587), cx - k, cy - k, v ? Colour (0xff221730) : Colour (0xff252023), cx + k * .6f, cy + k, false }); g.fillEllipse (cx - k, cy - k, k * 2, k * 2);
                for (float q = 0.92f; q > 0.2f; q -= 0.12f) { g.setColour (juce::Colours::white.withAlpha (0.045f)); g.drawEllipse (cx - k * q, cy - k * q, k * q * 2, k * q * 2, 1); } g.setColour (juce::Colours::black); g.drawEllipse (cx - k, cy - k, k * 2, k * 2, 2);
                g.setColour (juce::Colours::white); g.drawLine (cx + std::sin (ang) * k * 0.55f, cy - std::cos (ang) * k * 0.55f, cx + std::sin (ang) * k * 0.88f, cy - std::cos (ang) * k * 0.88f, 3.2f); break;
            }
            case Look::VynoSlider:
            {
                const float cy = b.getCentreY(), x = getPositionOfValue (getValue()), h = jmin (13.0f, b.getHeight() * 0.42f), z = getMinimum() < 0 ? getPositionOfValue (0) : 6.0f; g.setColour (Colour (0xff17101f)); g.fillRoundedRectangle (4, cy - h / 2, b.getWidth() - 8, h, h / 2); g.setColour (Colour (0xff5a4a70)); g.drawRoundedRectangle (4, cy - h / 2, b.getWidth() - 8, h, h / 2, 1.2f);
                g.setGradientFill ({ Colour (0xff8a35e8), 0, 0, Colour (0xffd08bff), b.getWidth(), 0, false }); g.fillRoundedRectangle (jmin (x, z), cy - h / 2 + 1.5f, jmax (2.0f, std::abs (x - z)), h - 3, h / 2 - 1.5f);
                const float r = b.getHeight() * 0.42f; g.setColour (Colour (0xffc070ff).withAlpha (hot ? 0.6f : 0.3f)); g.fillEllipse (x - r - 2.5f, cy - r - 2.5f, r * 2 + 5, r * 2 + 5); g.setGradientFill ({ Colour (0xfffdf6ff), x, cy - r, Colour (0xffc7a2ea), x, cy + r, false }); g.fillEllipse (x - r, cy - r, r * 2, r * 2); break;
            }
            case Look::SkinBox:
            {
                auto r = b.reduced (1.5f); g.setGradientFill ({ Colour (0xff0d0911), 0, 0, Colour (0xff221a2b), 0, b.getHeight(), false }); g.fillRoundedRectangle (r, 6); g.setColour (hot ? Colour (0xffd9a8ff) : royal ? Colour (0xffb58a4a) : Colour (0xff5c5268)); g.drawRoundedRectangle (r, 6, 1.4f); text (g, shown() + suffix, r, sans (jmin (22.0f, b.getHeight() * 0.62f)), col::white); break;
            }
            case Look::SkinFader:
            {
                const float cx = b.getCentreX(), y = getPositionOfValue (getValue()), top = 22, bot = b.getHeight() - 22; for (int i = 0; i <= 20; ++i) { const float ty = top + (bot - top) * (float) i / 20, w = i % 5 ? 11.0f : 18.0f; g.setColour (Colour (0xff8d829c).withAlpha (i % 5 ? 0.45f : 0.8f)); g.fillRect (cx - 8 - w, ty, w, 1.5f); g.fillRect (cx + 8, ty, w, 1.5f); }
                g.setColour (juce::Colours::black); g.fillRoundedRectangle (cx - 5, top - 6, 10, bot - top + 12, 5); const float z = getMinimum() < 0 ? getPositionOfValue (0) : bot; Path q; q.startNewSubPath (cx, jmin (z, y)); q.lineTo (cx, jmax (z, y) + 0.1f); neon (g, q, Colour (0xffa63cff), 4);
                RF t (cx - 24, y - 20, 48, 40); g.setColour (juce::Colours::black.withAlpha (0.5f)); g.fillRoundedRectangle (t.translated (0, 5), 5); juce::ColourGradient gr (Colour (0xffd9d2e0), cx, t.getY(), Colour (0xff6e6478), cx, t.getBottom(), false); gr.addColour (0.48, Colour (0xff8a8094)); gr.addColour (0.54, Colour (0xffc7bed0)); g.setGradientFill (gr); g.fillRoundedRectangle (t, 5); g.setColour (hot ? Colour (0xffb04aff) : Colour (0xff17101f)); g.fillRect (cx - 22, y - 1.5f, 44.0f, 3.0f); g.setColour (Colour (0xff120d17)); g.drawRoundedRectangle (t, 5, 1.6f);
                if (hot) bubble (g, { cx - 40, jlimit (0.0f, b.getHeight() - 24, y - 48), 80, 24 }); break;
            }
            case Look::SkinKnob:
            {
                const float r = jmin (b.getWidth(), b.getHeight()) / 2 - 3, cx = b.getCentreX(), cy = b.getCentreY(), k = r * 0.82f; const float lo = getMinimum() < 0 ? (a0 + a1) / 2 : a0; g.setColour (Colour (0xff0b080e)); g.fillEllipse (cx - r, cy - r, r * 2, r * 2);
                const float w = jmax (2.5f, r * 0.09f); g.setColour (Colour (0xff4a3f57)); g.strokePath (arc (cx, cy, r - w, a0, a1), juce::PathStrokeType (w)); if (std::abs (ang - lo) > 0.01f) neon (g, arc (cx, cy, r - w, jmin (ang, lo), jmax (ang, lo)), Colour (0xffab45ff), w);
                g.setColour (juce::Colours::black.withAlpha (0.5f)); g.fillEllipse (cx - k, cy - k + r * 0.08f, k * 2, k * 2);
                if (royal) { g.setGradientFill ({ Colour (0xfff3e9ff), cx - k * .5f, cy - k, Colour (0xff8c72b0), cx + k * .4f, cy + k, false }); g.fillEllipse (cx - k, cy - k, k * 2, k * 2); g.setColour (Colour (0xffd9ab5c)); g.drawEllipse (cx - k, cy - k, k * 2, k * 2, jmax (1.4f, r * 0.05f)); g.setGradientFill ({ Colour (0xffcdb9e6), cx, cy - k * .7f, Colour (0xfff1e7ff), cx, cy + k * .7f, false }); g.fillEllipse (cx - k * .72f, cy - k * .72f, k * 1.44f, k * 1.44f); }
                else { g.setColour (Colour (0xff8d8696)); g.fillEllipse (cx - k, cy - k, k * 2, k * 2); for (int i = 0; i < 40; ++i) { const float a = (float) i * 0.157080f, v = 0.5f + 0.5f * std::cos (a * 2 - 1.2f) ; Path s; s.addPieSegment (cx - k, cy - k, k * 2, k * 2, a, a + 0.17f, 0); g.setColour (Colour (0xff4c4555).interpolatedWith (Colour (0xffe6e0ec), v * v)); g.fillPath (s); } g.setColour (Colour (0xff1b1521)); g.drawEllipse (cx - k, cy - k, k * 2, k * 2, 1.6f); }
                g.setColour (royal ? Colour (0xff3a2068) : Colour (0xff17101f)); g.drawLine (cx + std::sin (ang) * k * .35f, cy - std::cos (ang) * k * .35f, cx + std::sin (ang) * k * .92f, cy - std::cos (ang) * k * .92f, jmax (2.2f, r * 0.09f)); if (hot && ! large) bubble (g, { cx - jmax (r, 30.0f), cy - 12, jmax (r, 30.0f) * 2, 24 }); break;
            }
            case Look::PinkSlider:
            {
                const float cy = b.getCentreY(), x = getPositionOfValue (getValue()); g.setColour (Colour (0xff4a3a43)); g.fillRoundedRectangle (8, cy - 2, b.getWidth() - 16, 4, 2); Path p2; p2.startNewSubPath (9, cy); p2.lineTo (jmax (9.5f, x), cy); neon (g, p2, col::pink, 3.5f); g.setGradientFill ({ Colour (0xffffa7d1), x - 6, cy - 6, Colour (0xffe03f92), x + 6, cy + 8, false }); g.fillEllipse (x - 8.5f, cy - 8.5f, 17, 17); if (hot) { g.setColour (juce::Colours::white); g.drawEllipse (x - 8.5f, cy - 8.5f, 17, 17, 1.4f); } break;
            }
        }
    }
    int getThumb() const { return 16; }
    void bubble (Graphics& g, RF r) { g.setColour (Colour (0xee120b1a)); g.fillRoundedRectangle (r, 8); text (g, shown() + suffix, r, sans (16), juce::Colours::white); }
private:
    static void thumb (Graphics& g, float x, float y, float r, bool hot)
    {
        g.setColour (juce::Colours::black.withAlpha (0.25f)); g.fillEllipse (x - r, y - r + 3, r * 2, r * 2); g.setColour (hot ? Colour (0xffffb04a) : col::amber); g.fillEllipse (x - r, y - r, r * 2, r * 2); g.setGradientFill ({ Colour (0xfffffdf6), x, y - r, Colour (0xffe9dcc4), x, y + r, false }); g.fillEllipse (x - r + 4, y - r + 4, r * 2 - 8, r * 2 - 8); g.setColour (Colour (0xffb9a889)); g.drawLine (x - r * .45f, y, x + r * .45f, y, 1.8f);
    }
    struct LF : juce::LookAndFeel_V4 { int getSliderThumbRadius (juce::Slider& s) override { auto l = static_cast<Knob&> (s).look; return l == Look::MetalFader ? 34 : l == Look::BabyRing ? 24 : l == Look::BabyFader ? 16 : l == Look::CatSlider ? 7 : l == Look::SkinFader ? 24 : l == Look::VynoSlider ? juce::jmax (6, s.getHeight() / 2 - 3) : 14; } };
    juce::SharedResourcePointer<LF> lf; SuiteProcessor& proc; Look look; std::unique_ptr<juce::TextEditor> ed; std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> att;
public:
    void useLook() { setLookAndFeel (&*lf); }
    ~Knob() override { setLookAndFeel (nullptr); }
};

//==============================================================================
/** Clickable area with a custom painter: paint(g, bounds, hot). */
class Pad : public Component, public juce::SettableTooltipClient
{
public:
    std::function<void (Graphics&, RF, bool)> draw; std::function<void()> click; std::function<void (const juce::MouseEvent&)> down, drag; std::function<void (const juce::MouseEvent&, float)> wheel; std::function<void (const juce::MouseEvent&)> dbl;
    Pad() { setMouseCursor (juce::MouseCursor::PointingHandCursor); }
    void paint (Graphics& g) override { if (draw) draw (g, getLocalBounds().toFloat(), isMouseOver()); }
    void mouseEnter (const juce::MouseEvent&) override { repaint(); }
    void mouseExit (const juce::MouseEvent&) override { repaint(); }
    void mouseDown (const juce::MouseEvent& e) override { if (down) down (e); }
    void mouseDrag (const juce::MouseEvent& e) override { if (drag) drag (e); }
    void mouseDoubleClick (const juce::MouseEvent& e) override { if (dbl) dbl (e); }
    void mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& w) override { if (wheel) wheel (e, w.deltaY); }
    void mouseUp (const juce::MouseEvent& e) override { if (click && getLocalBounds().contains (e.getPosition()) && ! e.mouseWasDraggedSinceMouseDown()) click(); }
};

inline void babyButton (Graphics& g, RF r, const String& s, bool on, bool hot, float fs = 18, bool warm = false)
{
    r = r.reduced (1.5f); const float rad = jmin (8.0f, r.getHeight() / 2); g.setColour (juce::Colours::black.withAlpha (0.2f)); g.fillRoundedRectangle (r.translated (0, 2), rad);
    const Colour a = on ? (warm ? Colour (0xffffe7a8) : Colour (0xfff7fbff)) : Colour (0xff8fb1e0), b = on ? (warm ? Colour (0xffeebb52) : Colour (0xffc4d9f6)) : Colour (0xff5f88c2);
    g.setGradientFill ({ a, 0, r.getY(), b, 0, r.getBottom(), false }); g.fillRoundedRectangle (r, rad); g.setColour (hot ? col::amber : col::deep); g.drawRoundedRectangle (r, rad, hot ? 2.0f : 1.4f); text (g, s, r, sans (fs), on ? col::navy : col::white);
}
inline void creamPill (Graphics& g, RF r, const String& s, bool on, bool hot) { r = r.reduced (3); stitched (g, r, r.getHeight() / 2, on ? col::cream : Colour (0xffbcd3f2), on ? Colour (0xffd8b67c) : Colour (0xff7d9ed0)); if (hot) { g.setColour (col::amber); g.drawRoundedRectangle (r, r.getHeight() / 2, 2); } text (g, s, r, sans (21), col::navy); }
inline void catPill (Graphics& g, RF r, const String& s, Colour fill, Colour ink, bool hot, float fs = 21) { r = r.reduced (2); g.setColour (juce::Colours::black.withAlpha (0.45f)); g.fillRoundedRectangle (r.translated (0, 3), r.getHeight() / 2); g.setGradientFill ({ fill.brighter (0.15f), 0, r.getY(), fill.darker (0.12f), 0, r.getBottom(), false }); g.fillRoundedRectangle (r, r.getHeight() / 2); g.setColour (hot ? juce::Colours::white : Colour (0xff17100f)); g.drawRoundedRectangle (r, r.getHeight() / 2, 2); text (g, s, r, round_ (fs), ink); }
inline void pinkButton (Graphics& g, RF r, const String& s, bool on, bool hot, float fs = 20)
{
    r = r.reduced (2); g.setColour (on ? col::pink.withAlpha (0.25f) : juce::Colours::transparentBlack); g.fillRoundedRectangle (r.expanded (2), 10); if (on) g.setGradientFill ({ Colour (0xffff8cc6), 0, r.getY(), Colour (0xffe8559f), 0, r.getBottom(), false }); else g.setColour (Colour (0xff1c151a)); g.fillRoundedRectangle (r, 8); g.setColour (hot ? col::pinkSoft : on ? col::pinkSoft : Colour (0xff8a5a72)); g.drawRoundedRectangle (r, 8, 1.6f); text (g, s, r, sans (fs), on ? Colour (0xff2a0f1d) : Colour (0xfff3dfe9));
}
/** The Vyno.ai button: same mark in every plugin. */
inline void vynoButton (Graphics& g, RF r, bool hot)
{
    r = r.reduced (2); const float rad = r.getHeight() / 2; g.setGradientFill ({ Colour (0xff7a4dff), r.getX(), 0, Colour (0xffff5fae), r.getRight(), 0, false }); g.fillRoundedRectangle (r, rad); g.setColour (juce::Colours::white.withAlpha (hot ? 0.95f : 0.5f)); g.drawRoundedRectangle (r, rad, hot ? 2.2f : 1.3f);
    const float h = r.getHeight(); Path s; const float cx = r.getX() + h * 0.62f, cy = r.getCentreY(); s.addStar ({ cx, cy }, 4, h * 0.11f, h * 0.32f, 0); g.setColour (juce::Colours::white); g.fillPath (s); text (g, "Vyno.ai", r.withTrimmedLeft (h * 0.85f).withTrimmedRight (h * 0.25f), sans (h * 0.62f), juce::Colours::white);
}

//==============================================================================
class MenuLook : public juce::LookAndFeel_V4 { public: MenuLook() { setColour (juce::PopupMenu::backgroundColourId, Colour (0xff18233a)); setColour (juce::PopupMenu::textColourId, juce::Colours::white); setColour (juce::PopupMenu::highlightedBackgroundColourId, Colour (0xff7a4dff)); } juce::Font getPopupMenuFont() override { return sans (17); } };

class SuiteEditor : public juce::AudioProcessorEditor, private juce::Timer
{
public:
    SuiteEditor (SuiteProcessor& p, int w, int h, float defaultScale) : AudioProcessorEditor (p), sp (p), W (w), H (h), back (*this), toast (*this)
    {
        addAndMakeVisible (canvas); canvas.addAndMakeVisible (back); back.setBounds (0, 0, W, H); back.setOpaque (true); back.setBufferedToImage (true); back.setInterceptsMouseClicks (false, false);
        canvas.addChildComponent (toast); toast.setAlwaysOnTop (true); scale0 = defaultScale; tips.setMillisecondsBeforeTipAppears (900);
    }
    /** Call at the end of the derived constructor. */
    void open() { setResizable (true, true); setResizeLimits (W * 2 / 5, H * 2 / 5, W * 2, H * 2); getConstrainer()->setFixedAspectRatio ((double) W / H); setSize ((int) ((float) W * scale0), (int) ((float) H * scale0)); toast.toFront (false); tick(); startTimerHz (30); }
    ~SuiteEditor() override { stopTimer(); }
    void resized() override { const float s = (float) getWidth() / (float) W; canvas.setTransform (juce::AffineTransform::scale (s)); canvas.setBounds (0, 0, W, H); }
    void paint (Graphics& g) override { g.fillAll (juce::Colours::black); }
    virtual void paintSkin (Graphics&) = 0;
    virtual void tick() {}

    //== builders (design coordinates)
    Knob& knob (const String& id, Look l, RF r, String cap = {}) { auto k = std::make_unique<Knob> (sp, id, l); auto& ref = *k; ref.caption = cap; ref.useLook(); canvas.addAndMakeVisible (ref); ref.setBounds (r.toNearestInt()); owned.push_back (std::move (k)); return ref; }
    Pad& pad (RF r, std::function<void (Graphics&, RF, bool)> d, std::function<void()> c = {}, String tip = {}) { auto k = std::make_unique<Pad>(); auto& ref = *k; ref.draw = std::move (d); ref.click = std::move (c); ref.setTooltip (tip); canvas.addAndMakeVisible (ref); ref.setBounds (r.toNearestInt()); owned.push_back (std::move (k)); return ref; }
    using Style = std::function<void (Graphics&, RF, const String&, bool on, bool hot)>;
    Pad& toggle (const String& id, RF r, const String& label, Style st) { auto* raw = sp.raw (id); auto& p = pad (r, [=] (Graphics& g, RF b, bool h) { st (g, b, label, raw->load() > 0.5f, h); }, [this, id] { sp.undo.beginNewTransaction(); sp.set (id, sp.get (id) > 0.5f ? 0.0f : 1.0f); }, sp.def (id).name); watch (p, raw); return p; }
    /** One segment of a choice parameter. */
    Pad& segment (const String& id, int value, RF r, const String& label, Style st) { auto* raw = sp.raw (id); auto& p = pad (r, [=] (Graphics& g, RF b, bool h) { st (g, b, label, (int) raw->load() == value, h); }, [this, id, value] { sp.undo.beginNewTransaction(); sp.set (id, (float) value); }, sp.def (id).name); watch (p, raw); return p; }
    /** Shows the current choice; click cycles or opens a menu when there are many. */
    Pad& chooser (const String& id, RF r, Style st) { auto* raw = sp.raw (id); auto ch = sp.def (id).choices; auto& p = pad (r, [=] (Graphics& g, RF b, bool h) { st (g, b, ch[(int) raw->load()], true, h); }, {}, sp.def (id).name); auto* pp = &p; p.click = [this, id, ch, pp] { sp.undo.beginNewTransaction(); if (ch.size() <= 3) { sp.set (id, (float) (((int) sp.get (id) + 1) % ch.size())); return; } juce::PopupMenu m; m.setLookAndFeel (&menuLook); for (int i = 0; i < ch.size(); ++i) m.addItem (i + 1, ch[i], true, i == (int) sp.get (id)); m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (pp), [this, id, s = safe()] (int x) { if (s && x > 0) sp.set (id, (float) (x - 1)); }); }; watch (p, raw); return p; }
    void watch (Component& c, std::atomic<float>* raw) { watched.push_back ({ &c, raw, raw->load() }); }
    Component::SafePointer<SuiteEditor> safe() { return this; }

    //== shared actions
    void presetMenu (Component* at)
    {
        juce::PopupMenu m; m.setLookAndFeel (&menuLook); auto e = sp.entries(); int id = 1; bool user = false;
        for (auto& x : e) { if (x.factoryIndex < 0 && ! user) { m.addSeparator(); m.addSectionHeader ("My presets"); user = true; } m.addItem (id++, x.name, true, x.name == sp.presetName); }
        m.addSeparator(); m.addItem (9999, "Save current settings...");
        m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (at), [this, e, s = safe()] (int r) { if (! s || r == 0) return; if (r == 9999) savePrompt(); else sp.loadEntry (e[(size_t) r - 1]); });
    }
    void savePrompt()
    {
        auto* w = new juce::AlertWindow ("Save preset", "Name this preset:", juce::MessageBoxIconType::NoIcon, this); w->addTextEditor ("n", sp.presetName == "Default" ? "My preset" : sp.presetName); w->addButton ("Save", 1, juce::KeyPress (juce::KeyPress::returnKey)); w->addButton ("Cancel", 0, juce::KeyPress (juce::KeyPress::escapeKey));
        w->enterModalState (true, juce::ModalCallbackFunction::create ([this, w, s = safe()] (int r) { if (s && r == 1 && w->getTextEditorContents ("n").trim().isNotEmpty()) sp.savePreset (w->getTextEditorContents ("n").trim()); }), true);
    }
    void vynoClick() { sp.runVyno(); toast.show (sp.vynoText); }
    /** Navy title bar shared by the baby-blue plugins. */
    void babyTitle()
    {
        const float w = (float) W; auto flat = [] (Graphics& g, RF r, const String& s, bool h) { r = r.reduced (1.5f); g.setColour (h ? Colour (0xff35527f) : Colour (0xff14233c)); g.fillRoundedRectangle (r, 5); g.setColour (Colour (0xff9db9e2)); g.drawRoundedRectangle (r, 5, 1.4f); text (g, s, r, sans (18), col::white); };
        float x = w - 10; auto add = [&] (float bw, String s, std::function<void()> c, String tip) -> Pad& { x -= bw; auto& p = pad ({ x, 7, bw - 4, 31 }, [=] (Graphics& g, RF r, bool h) { flat (g, r, s, h); }, c, tip); return p; };
        x -= 118; pad ({ x, 4, 116, 37 }, [] (Graphics& g, RF r, bool h) { vynoButton (g, r, h); }, [this] { vynoClick(); }, "Listen to the track and generate new settings. Click again for a different take."); 
        add (66, "Save", [this] { savePrompt(); }, "Save as my preset"); auto& ab = add (88, "", [this] { sp.toggleAB(); }, "Switch between setup A and B"); ab.draw = [=, this] (Graphics& g, RF r, bool h) { flat (g, r, sp.slotB ? "Setup B" : "Setup A", h); }; live.push_back (&ab);
        add (70, "A > B", [this] { sp.copyAB(); toast.show ("Copied this setup to the other slot."); }, "Copy this setup to the other slot");
        auto icon = [&] (float dir, std::function<void()> c, String tip) { x -= 40; pad ({ x, 7, 36, 31 }, [=] (Graphics& g, RF r, bool h) { flat (g, r, "", h); arrow (g, r.reduced (9, 8), dir, col::white); }, c, tip); };
        icon (1, [this] { sp.undo.redo(); }, "Redo"); icon (-1, [this] { sp.undo.undo(); }, "Undo");
        const float left = w * 0.27f, right = x - 8; auto& pm = pad ({ left + 34, 7, right - left - 68, 31 }, [this] (Graphics& g, RF r, bool h) { r = r.reduced (1.5f); g.setColour (Colour (0xff101c31)); g.fillRoundedRectangle (r, 5); g.setColour (h ? col::white : Colour (0xff6f8fbe)); g.drawRoundedRectangle (r, 5, 1.4f); text (g, sp.presetName, r.reduced (6, 0), sans (18), col::white); }, {}, "Presets"); pm.click = [this, &pm] { presetMenu (&pm); }; live.push_back (&pm);
        pad ({ left, 7, 32, 31 }, [=] (Graphics& g, RF r, bool h) { flat (g, r, "", h); tri (g, r.reduced (10, 8), true, col::white); }, [this] { sp.step (-1); }, "Previous preset"); pad ({ right - 32, 7, 32, 31 }, [=] (Graphics& g, RF r, bool h) { flat (g, r, "", h); tri (g, r.reduced (10, 8), false, col::white); }, [this] { sp.step (1); }, "Next preset");
    }
    static void paintBabyTitle (Graphics& g, float w, const String& name)
    {
        g.setGradientFill ({ Colour (0xff22375a), 0, 0, Colour (0xff0f1a2e), 0, 46, false }); g.fillRect (0.0f, 0.0f, w, 46.0f); g.setColour (Colour (0xff7f9fcf)); g.drawLine (0, 46, w, 46, 2);
        Path m; m.addEllipse (16, 10, 26, 26); g.setColour (col::sky); g.fillPath (m); g.setColour (Colour (0xff1a2c4a)); g.fillEllipse (24, 7, 22, 22); text (g, name, { 54, 4, w * 0.24f, 38 }, sans (22), col::white, Justification::centredLeft);
    }
    static void tri (Graphics& g, RF r, bool left, Colour c) { Path p; if (left) p.addTriangle (r.getRight(), r.getY(), r.getRight(), r.getBottom(), r.getX(), r.getCentreY()); else p.addTriangle (r.getX(), r.getY(), r.getX(), r.getBottom(), r.getRight(), r.getCentreY()); g.setColour (c); g.fillPath (p); }
    static void arrow (Graphics& g, RF r, float dir, Colour c) { Path p; const float x0 = dir < 0 ? r.getX() : r.getRight(), x1 = dir < 0 ? r.getRight() : r.getX(), y = r.getY() + r.getHeight() * 0.35f; p.startNewSubPath (x0, y); p.lineTo (x1 - dir * -4, y); p.quadraticTo (x1, y, x1, y + 5); p.quadraticTo (x1, r.getBottom(), x1 - (dir < 0 ? 6.0f : -6.0f), r.getBottom()); p.startNewSubPath (x0 + (dir < 0 ? 5.0f : -5.0f), y - 5); p.lineTo (x0, y); p.lineTo (x0 + (dir < 0 ? 5.0f : -5.0f), y + 5); g.setColour (c); g.strokePath (p, juce::PathStrokeType (2.4f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded)); }

    struct Canvas : Component {} ;
    struct Back : Component { SuiteEditor& o; Back (SuiteEditor& e) : o (e) {} void paint (Graphics& g) override { g.setImageResamplingQuality (Graphics::highResamplingQuality); o.paintSkin (g); } };
    struct Toast : Component
    {
        SuiteEditor& o; String s; int life = 0; explicit Toast (SuiteEditor& e) : o (e) {}
        void show (const String& t) { s = t; life = 30 * 12; juce::GlyphArrangement a; const float w = jmin (760.0f, (float) o.W - 60); a.addJustifiedText (sans (20), t, 0, 0, w - 60, Justification::left); const int h = (int) a.getBoundingBox (0, -1, true).getHeight() + 66; setBounds ((int) (((float) o.W - w) / 2), o.H - h - 16, (int) w, h); setVisible (true); toFront (false); repaint(); }
        void paint (Graphics& g) override { auto r = getLocalBounds().toFloat().reduced (3); g.setColour (Colour (0xf2151022)); g.fillRoundedRectangle (r, 16); g.setGradientFill ({ Colour (0xff7a4dff), 0, 0, Colour (0xffff5fae), r.getWidth(), 0, false }); g.drawRoundedRectangle (r, 16, 2.5f); text (g, "Vyno.ai", { 22, 8, 200, 26 }, sans (19), Colour (0xffff9ccb), Justification::centredLeft); text (g, "click to close", { r.getWidth() - 160, 8, 144, 26 }, sans (15), juce::Colours::white.withAlpha (0.5f), Justification::centredRight); g.setColour (juce::Colours::white); g.setFont (sans (20)); g.drawFittedText (s, getLocalBounds().withTrimmedTop (36).reduced (24, 8), Justification::topLeft, 8, 1.0f); }
        void mouseUp (const juce::MouseEvent&) override { setVisible (false); life = 0; }
    };
    SuiteProcessor& sp; const int W, H; float scale0; Canvas canvas; Back back; Toast toast; MenuLook menuLook; std::vector<Component*> live; juce::TooltipWindow tips { this };
    void frame() { for (auto& w : watched) if (w.raw->load() != w.last) { w.last = w.raw->load(); w.c->repaint(); } for (auto* c : live) c->repaint(); if (toast.life > 0 && --toast.life == 0) toast.setVisible (false); tick(); }
    struct Meter { float v = -100, hold = -100; int age = 0; void feed (float lin) { const float d = lin2db (lin); v = d > v ? d : jmax (d, v - 1.4f); if (d >= hold || ++age > 45) { hold = d; age = 0; } } };
private:
    struct W_ { Component* c; std::atomic<float>* raw; float last; }; std::vector<W_> watched; std::vector<std::unique_ptr<Component>> owned;
    void timerCallback() override { frame(); }
};
inline void vMeter (Graphics& g, RF r, float v, float lo, float hi, bool down = false, Colour a = Colour (0xff6fd08a), Colour b = Colour (0xfff06a5a))
{
    g.setColour (Colour (0xff14223a)); g.fillRoundedRectangle (r, 4); g.setColour (Colour (0xff6d8fc0)); g.drawRoundedRectangle (r, 4, 1.4f); r = r.reduced (4); const float p = jlimit (0.0f, 1.0f, (v - lo) / (hi - lo)); if (p <= 0) return;
    g.setGradientFill (down ? juce::ColourGradient (Colour (0xffffd070), 0, r.getY(), Colour (0xffff8a3a), 0, r.getBottom(), false) : juce::ColourGradient (b, 0, r.getY(), a, 0, r.getY() + r.getHeight() * 0.35f, false)); g.fillRoundedRectangle (down ? r.withHeight (r.getHeight() * p) : r.withTop (r.getBottom() - r.getHeight() * p), 3); g.setColour (Colour (0xff14223a)); for (float y = r.getY() + 5; y < r.getBottom(); y += 6) g.fillRect (r.getX(), y, r.getWidth(), 1.4f);
}
inline String dbs (float v) { return v < -90 ? "-Inf" : String (v, 1); }
/** Log-frequency / dB plot mapping. */
struct Plot { RF r; float f0 = 16, f1 = 21000, lo = -18, hi = 18; float x (float f) const { return r.getX() + r.getWidth() * std::log (f / f0) / std::log (f1 / f0); } float y (float d) const { return juce::jmap (jlimit (lo - 1, hi + 1, d), hi, lo, r.getY(), r.getBottom()); } float f (float px) const { return f0 * std::pow (f1 / f0, jlimit (0.0f, 1.0f, (px - r.getX()) / r.getWidth())); } float d (float py) const { return juce::jmap (py, r.getY(), r.getBottom(), hi, lo); }
    void grid (Graphics& g, float fs, float stepDb, Colour c = Colour (0xffcddcf2)) const { for (float q : { 16.f, 32.f, 63.f, 125.f, 250.f, 500.f, 1000.f, 2000.f, 4000.f, 8000.f, 16000.f }) { g.setColour (c.withAlpha (0.13f)); g.drawVerticalLine ((int) x (q), r.getY(), r.getBottom()); text (g, q >= 1000 ? String ((int) (q / 1000)) + "K" : String ((int) q), { x (q) - 30, r.getBottom() + 3, 60, 20 }, sans (fs), c); } for (float d2 = hi; d2 >= lo; d2 -= stepDb) { g.setColour (c.withAlpha (d2 == 0 ? 0.5f : 0.10f)); g.drawHorizontalLine ((int) y (d2), r.getX(), r.getRight()); text (g, String ((int) d2), { r.getX() - 46, y (d2) - 11, 38, 22 }, sans (fs), c, Justification::centredRight); } } };
/** Smoothed analyser trace in fractional-octave bands. */
struct Trace
{
    std::vector<float> v, hold; int per = 0;
    void feed (Scope& s, double sr, int perOct, float avg, bool keep)
    {
        if (per != perOct) { per = perOct; v.assign ((size_t) (perOct * 10.4f), -100); hold = v; }
        for (auto& x : v) x -= 0.25f; s.pull ([&] (const float* m, const float*) { for (size_t i = 0; i < v.size(); ++i) { const float f = 16 * std::pow (2.0f, (float) i / (float) per), w = std::pow (2.0f, 0.5f / (float) per); const float a = f / w * Scope::N / (float) sr, b = f * w * Scope::N / (float) sr; float e = 0; if (b - a < 1.5f) { const int k = jlimit (0, Scope::N / 2 - 2, (int) (f * Scope::N / sr)); const float t = (float) (f * Scope::N / sr) - (float) k; e = m[k] * (1 - t) + m[k + 1] * t; e *= e; } else for (int k = (int) a; k < (int) b && k < Scope::N / 2; ++k) e += m[k] * m[k]; const float d = 10 * std::log10 (e + 1e-12f) + 3 * std::log2 (f / 1000) * 0.6f; v[i] += (d - v[i]) * (d > v[i] ? jmin (1.0f, avg * 2.5f) : avg); if (v[i] > hold[i]) hold[i] = v[i]; } });
        if (! keep) hold = v;
    }
    void draw (Graphics& g, const Plot& p, float lo, float hi, Colour c, bool showHold) const
    {
        if (v.empty()) return; auto y = [&] (float d) { return juce::jmap (jlimit (lo, hi, d), lo, hi, p.r.getBottom(), p.r.getY()); }; auto line = [&] (const std::vector<float>& q) { Path a; a.startNewSubPath (p.r.getX(), y (q[0])); for (size_t i = 0; i < q.size(); ++i) { const float f = 16 * std::pow (2.0f, (float) i / (float) per); if (f > p.f1) break; a.lineTo (p.x (f), y (q[i])); } return a; };
        auto a = line (v); auto f = a; f.lineTo (f.getCurrentPosition().x, p.r.getBottom()); f.lineTo (p.r.getX(), p.r.getBottom()); f.closeSubPath(); g.setGradientFill ({ c.withAlpha (0.42f), 0, p.r.getY(), c.withAlpha (0.10f), 0, p.r.getBottom(), false }); g.fillPath (f); if (showHold) { g.setColour (c.withAlpha (0.6f)); g.strokePath (line (hold), juce::PathStrokeType (1.2f)); }
    }
};
inline juce::Image art (const char* data, int size) { return juce::ImageFileFormat::loadFrom (data, (size_t) size); }
} // namespace shx
