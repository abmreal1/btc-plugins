#pragma once
#include "BinaryData.h"
#include <juce_gui_basics/juce_gui_basics.h>
#include <map>

namespace look
{
using juce::Colour; using R = juce::Rectangle<float>;
const Colour ink { 0xfff6f1ec }, soft { 0xffcfc8c2 }, dim { 0xffa39b95 }, hot { 0xffffa04d }, orange { 0xffff8a1f }, line { 0xff5a5450 }, good { 0xff5fe07a }, warn { 0xffff9a3c }, dark { 0xff15120f };

struct Faces
{
    juce::Typeface::Ptr regular = juce::Typeface::createSystemTypefaceFor (BinaryData::FigtreeRegular_ttf, BinaryData::FigtreeRegular_ttfSize),
                        semi = juce::Typeface::createSystemTypefaceFor (BinaryData::FigtreeSemiBold_ttf, BinaryData::FigtreeSemiBold_ttfSize),
                        logo = juce::Typeface::createSystemTypefaceFor (BinaryData::MichromaRegular_ttf, BinaryData::MichromaRegular_ttfSize);
};

// Draws at a fixed design size, scaled to fit, and tracks which areas can be clicked or dragged.
class SceneView : public juce::Component, public juce::SettableTooltipClient, private juce::Timer
{
public:
    SceneView (float w, float h) : dw (w), dh (h) { setMouseClickGrabsKeyboardFocus (false); startTimerHz (20); }
    virtual void draw() = 0;

    void paint (juce::Graphics& gr) override
    {
        hits.clear(); g = &gr; const float s = scale(); drawBackdrop (gr, s);
        juce::Graphics::ScopedSaveState ss (gr); gr.addTransform (juce::AffineTransform::scale (s)); draw(); g = nullptr;
    }
    float scale() const { return (float) getWidth() / dw; }

    std::function<void()> actionAt (juce::Point<float> p) { for (size_t i = hits.size(); i-- > 0;) if (hits[i].area.contains (p) && hits[i].click) return hits[i].click; return {}; }
protected:
    struct Hit { R area; std::function<void()> click; std::function<void (float)> drag; std::function<void()> reset; };
    const float dw, dh; juce::Graphics* g = nullptr; std::vector<Hit> hits; juce::SharedResourcePointer<Faces> faces; juce::Point<float> mouse { -1, -1 };
    juce::Image backdrop, scaled; R source;
    enum Align { left = juce::Justification::centredLeft, mid = juce::Justification::centred, right = juce::Justification::centredRight };

    juce::Font font (float px, int w = 0) const { return juce::Font (w == 2 ? faces->logo : w == 1 ? faces->semi : faces->regular).withPointHeight (px); }
    float widthOf (const juce::String& s, float px, int w = 0) const { return font (px, w).getStringWidthFloat (s); }
    void text (const juce::String& s, R r, float px, Colour c, int w = 0, int a = left) { g->setColour (c); g->setFont (font (px, w)); g->drawFittedText (s, r.toNearestInt(), a, 1, .82f); }
    void box (R r, float rad, Colour fill, Colour stroke, float th = 1.2f) { g->setColour (fill); g->fillRoundedRectangle (r, rad); g->setColour (stroke); g->drawRoundedRectangle (r.reduced (th / 2), rad, th); }
    void glow (R r, float rad, Colour c, int spread) { for (int i = spread; i > 0; i -= 2) { g->setColour (c.withMultipliedAlpha (.09f)); g->fillRoundedRectangle (r.expanded ((float) i), rad + (float) i); } }
    void icon (const char* svg, R r, Colour c, float th = 1.7f)
    {
        auto it = icons.find (svg); if (it == icons.end()) it = icons.emplace (svg, juce::Drawable::parseSVGPath (svg)).first;
        g->setColour (c); g->strokePath (it->second, juce::PathStrokeType (th, juce::PathStrokeType::curved, juce::PathStrokeType::rounded), juce::AffineTransform::scale (r.getWidth() / 24.0f).translated (r.getX(), r.getY()));
    }
    bool over (R r) const { return r.contains (mouse); }
    void onClick (R r, std::function<void()> f) { hits.push_back ({ r, std::move (f), {}, {} }); }
    void onDrag (R r, std::function<void (float)> f, std::function<void()> reset = {}) { hits.push_back ({ r, {}, std::move (f), std::move (reset) }); }
    bool button (R r, const juce::String& s, bool on, float px, std::function<void()> f, bool enabled = true)
    {
        box (r, 10, on ? Colour (0xff6e320b) : Colour (0xff1b1715).brighter (enabled && over (r) ? .12f : 0), on ? orange : line); text (s, r, px, enabled ? ink : dim, 1, mid); if (enabled) onClick (r, std::move (f)); return on;
    }
    void bar (R r, float v, std::function<void (float)> f, std::function<void()> reset = {}, float centre = 0)
    {
        const auto t = r.withSizeKeepingCentre (r.getWidth(), 7); v = juce::jlimit (0.0f, 1.0f, v); const float x = t.getX() + t.getWidth() * v, c = t.getX() + t.getWidth() * centre;
        g->setColour (Colour (0xff3a3532)); g->fillRoundedRectangle (t, 3.5f); g->setColour (orange); g->fillRoundedRectangle ({ std::min (x, c), t.getY(), std::abs (x - c), 7 }, 3.5f);
        g->setColour (Colour (0xffffe2c4)); g->fillEllipse (x - 10, r.getCentreY() - 10, 20, 20); onDrag (r.expanded (10, 0), [r, f] (float mx) { f (juce::jlimit (0.0f, 1.0f, (mx - r.getX()) / r.getWidth())); }, std::move (reset));
    }
    void drawBackdrop (juce::Graphics& gr, float)
    {   // cached at the real pixel size of this display
        const float px = gr.getInternalContext().getPhysicalPixelScaleFactor(); const int w = juce::roundToInt ((float) getWidth() * px), h = juce::roundToInt ((float) getHeight() * px);
        if (w < 1 || h < 1) return;
        if (scaled.getWidth() != w || scaled.getHeight() != h)
        {
            scaled = juce::Image (juce::Image::RGB, w, h, true); juce::Graphics sg (scaled); sg.setImageResamplingQuality (juce::Graphics::highResamplingQuality);
            sg.drawImage (backdrop.getClippedImage (source.toNearestInt()), R (0, 0, (float) w, (float) h)); drawStatic (sg, (float) w / dw);
        }
        gr.drawImage (scaled, getLocalBounds().toFloat());
    }
    virtual void drawStatic (juce::Graphics&, float) {}

    void mouseMove (const juce::MouseEvent& e) override { mouse = e.position / scale(); bool any = false; for (auto& h : hits) if (h.area.contains (mouse)) any = true; setMouseCursor (any ? juce::MouseCursor::PointingHandCursor : juce::MouseCursor::NormalCursor); }
    void mouseExit (const juce::MouseEvent&) override { mouse = { -1, -1 }; }
    void mouseDown (const juce::MouseEvent& e) override
    {
        mouse = e.position / scale(); dragging = {};
        for (size_t i = hits.size(); i-- > 0;) if (hits[i].area.contains (mouse)) { auto h = hits[i]; if (h.drag) { dragging = h.drag; h.drag (mouse.x); } else if (h.click) h.click(); repaint(); return; }
    }
    void mouseDrag (const juce::MouseEvent& e) override { if (dragging) { dragging ((e.position / scale()).x); repaint(); } }
    void mouseUp (const juce::MouseEvent&) override { dragging = {}; }
    void mouseDoubleClick (const juce::MouseEvent& e) override { const auto p = e.position / scale(); for (auto& h : hits) if (h.area.contains (p) && h.reset) { h.reset(); repaint(); return; } }
private:
    std::function<void (float)> dragging; std::map<const char*, juce::Path> icons;
    void timerCallback() override { if (isShowing()) repaint(); }
};
}
