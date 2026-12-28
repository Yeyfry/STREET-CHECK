#include "Skin.h"
#include "BinaryData.h"

namespace street
{
using namespace juce;

static Image shrink (Image im, int w, int h)
{
    while (im.getWidth() >= w * 2) im = im.rescaled (im.getWidth() / 2, im.getHeight() / 2, Graphics::mediumResamplingQuality);
    return im.getWidth() > w ? im.rescaled (w, h, Graphics::highResamplingQuality) : im;
}

Skin::Skin()
{
    original[0] = ImageFileFormat::loadFrom (BinaryData::bg_a_jpg, (size_t) BinaryData::bg_a_jpgSize);
    original[1] = ImageFileFormat::loadFrom (BinaryData::bg_b_jpg, (size_t) BinaryData::bg_b_jpgSize);
    faces[0] = Typeface::createSystemTypefaceFor (BinaryData::StreetPanelRegular_ttf, BinaryData::StreetPanelRegular_ttfSize);
    faces[1] = Typeface::createSystemTypefaceFor (BinaryData::StreetPanelMedium_ttf,  BinaryData::StreetPanelMedium_ttfSize);
    faces[2] = Typeface::createSystemTypefaceFor (BinaryData::StreetPanelBold_ttf,    BinaryData::StreetPanelBold_ttfSize);
    prepare (1.0f);
}

void Skin::prepare (float s)
{
    s = jlimit (0.25f, 4.0f, s);
    if (std::abs (s - scale) < 0.001f) return;
    scale = s;
    for (size_t i = 0; i < 2; ++i) fitted[i] = shrink (original[i], roundToInt ((float) W * s), roundToInt ((float) H * s));
    scenes.fill ({});
}

const Image& Skin::scene (int d)
{
    auto& im = scenes[(size_t) jlimit (0, kDevices - 1, d)];
    if (im.isNull())
    {
        static const std::array<std::pair<const char*, int>, kDevices> files {{ { BinaryData::dev0_jpg, BinaryData::dev0_jpgSize }, { BinaryData::dev1_jpg, BinaryData::dev1_jpgSize },
            { BinaryData::dev2_jpg, BinaryData::dev2_jpgSize }, { BinaryData::dev3_jpg, BinaryData::dev3_jpgSize }, { BinaryData::dev4_jpg, BinaryData::dev4_jpgSize },
            { BinaryData::dev5_jpg, BinaryData::dev5_jpgSize }, { BinaryData::dev6_jpg, BinaryData::dev6_jpgSize } }};
        const auto& f = files[(size_t) jlimit (0, kDevices - 1, d)];
        im = shrink (ImageFileFormat::loadFrom (f.first, (size_t) f.second), roundToInt (800.0f * scale), roundToInt (214.0f * scale));
    }
    return im;
}

Font Skin::font (float px, Weight w) const { return Font (FontOptions (faces[(size_t) w]).withPointHeight (px)); }
float Skin::width (const String& s, float px, Weight w) const { return GlyphArrangement::getStringWidth (font (px, w), s); }

void Skin::text (Graphics& g, const String& s, float x, float y, float px, Colour c, Justification just, Weight w) const
{
    const auto f = font (px, w);
    GlyphArrangement ga;
    ga.addLineOfText (f, s, 0.0f, 0.0f);
    const float len = GlyphArrangement::getStringWidth (f, s);
    if (just.testFlags (Justification::right))                    x -= len;
    else if (just.testFlags (Justification::horizontallyCentred)) x -= len * 0.5f;
    g.setColour (c);
    ga.draw (g, AffineTransform::translation (x, y + px * 0.355f));
}

float Skin::run (Graphics& g, float x, float y, float px, std::initializer_list<std::tuple<String, Colour, Weight>> parts) const
{
    for (const auto& [s, c, w] : parts) { text (g, s, x, y, px, c, Justification::left, w); x += width (s, px, w); }
    return x;
}

void Skin::button (Graphics& g, Rectangle<float> r, bool lit, bool hover, bool down, Colour tint)
{
    constexpr float rad = 4.0f;
    const auto base = tint.isTransparent() ? Colour (0xffff9ec0) : tint;
    if (lit) for (float e : { 6.0f, 4.0f, 2.0f }) { g.setColour (base.withAlpha (0.10f)); g.fillRoundedRectangle (r.expanded (e), rad + e); }
    g.setColour (Colour (0xff0d1115).withAlpha (0.8f));
    g.fillRoundedRectangle (r.expanded (1.6f), rad + 1.6f);
    auto a = lit ? base.brighter (0.45f) : Colour (0xff414a54), b = lit ? base : Colour (0xff2b323a);
    if (hover) { a = a.brighter (0.12f); b = b.brighter (0.12f); }
    if (down)  { a = a.darker (0.2f);    b = b.darker (0.2f); }
    g.setGradientFill (ColourGradient (a, 0, r.getY(), b, 0, r.getBottom(), false));
    g.fillRoundedRectangle (r, rad);
    g.setColour (lit ? Colours::white.withAlpha (0.35f) : Colour (0xff59636e).withAlpha (0.8f));
    g.drawRoundedRectangle (r.reduced (0.5f), rad, 1.0f);
}

void Skin::glow (Graphics& g, const Path& p, Colour c, float w, float k)
{
    for (const auto& [e, al] : { std::pair (5.2f, 0.07f), std::pair (3.4f, 0.12f), std::pair (2.0f, 0.22f) })
    {
        g.setColour (c.withMultipliedAlpha (al * k));
        g.strokePath (p, PathStrokeType (w * e, PathStrokeType::curved, PathStrokeType::rounded));
    }
    g.setColour (c);
    g.strokePath (p, PathStrokeType (w, PathStrokeType::curved, PathStrokeType::rounded));
}
} // namespace street
