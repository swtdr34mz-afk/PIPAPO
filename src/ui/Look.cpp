/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 swtdr34mz (PEEK) */
#include "Look.h"
#include "BinaryData.h"
#include <map>
#include "../../common/SwtdPicture.h"

namespace pkui
{
/* the fonts and the tag: plain pointers, made when first drawn and freed when the last editor closes. Never function
 * statics: those are freed while the host unloads the DLL, under Windows' loader lock (PROPHET 67's lesson) */
struct Store
{
    juce::Typeface::Ptr t[4];
    juce::Image tag;
    std::map<juce::String, std::vector<juce::Image>> parts;   /* the rendered parts (tools/parts), each with its halves for small sizes */
    std::map<int, juce::Image> coat;     /* the powder coat's tile, per pixel density */
};
static Store *store = nullptr;
static Store &get()
{
    if (store == nullptr)
    {
        store = new Store();
        store->t[0] = juce::Typeface::createSystemTypefaceFor(BinaryData::FiraSansSemiBold_ttf, BinaryData::FiraSansSemiBold_ttfSize);
        store->t[1] = juce::Typeface::createSystemTypefaceFor(BinaryData::FiraSansBold_ttf, BinaryData::FiraSansBold_ttfSize);
        store->t[2] = juce::Typeface::createSystemTypefaceFor(BinaryData::FiraSansExtraBold_ttf, BinaryData::FiraSansExtraBold_ttfSize);
        store->t[3] = juce::Typeface::createSystemTypefaceFor(BinaryData::AnonymousProBold_ttf, BinaryData::AnonymousProBold_ttfSize);
        store->tag = swtd::soft(juce::ImageFileFormat::loadFrom(BinaryData::swtdr34mztag_png, BinaryData::swtdr34mztag_pngSize));
    }
    return *store;
}
UiResources::~UiResources()
{
    /* (the last editor closed: the fonts, the coat and the tag let go here, on the message thread, never when the
     * host unloads the plugin: on Windows that runs under the loader's lock, and freeing fonts there hung FL Studio) */
    delete store;
    store = nullptr;
    juce::Typeface::clearTypefaceCache();
    juce::ImageCache::releaseUnusedImages();
}

juce::Font font(Face f, float height) { return juce::Font(juce::FontOptions(get().t[(int)f]).withHeight(height)); }

float textWidth(const juce::Font &f, const juce::String &t)
{
    juce::GlyphArrangement ga;
    ga.addLineOfText(f, t, 0.0f, 0.0f);
    return ga.getBoundingBox(0, -1, true).getWidth();
}

Look::Look()
{
    using namespace juce;
    setColour(ResizableWindow::backgroundColourId, col::panel);
    setColour(PopupMenu::backgroundColourId, Colour(0xff1b1d20));
    setColour(PopupMenu::textColourId, col::legend);
    setColour(PopupMenu::highlightedBackgroundColourId, Colour(0xff1f7fb8));
    setColour(PopupMenu::highlightedTextColourId, Colours::white);
    setColour(PopupMenu::headerTextColourId, col::dim);
    setColour(AlertWindow::backgroundColourId, Colour(0xff1b1d20));
    setColour(AlertWindow::textColourId, col::legend);
    setColour(TextEditor::backgroundColourId, Colour(0xff0b0b0c));
    setColour(TextEditor::textColourId, col::legend);
    setColour(TextButton::buttonColourId, Colour(0xff2a2b2e));
}

juce::Typeface::Ptr Look::getTypefaceForFont(const juce::Font &) { return get().t[0]; }

void Look::drawPopupMenuBackground(juce::Graphics &g, int w, int h)
{
    g.fillAll(findColour(juce::PopupMenu::backgroundColourId));
    g.setColour(col::blue.withAlpha(0.7f));
    g.drawRect(0, 0, w, h, 1);
}

/* ------------------------------------------------------------------------------ the parts --- */
/* Knobs, keys, LEDs, slider caps and the wooden cheeks are pictures of real objects: modelled and lit by one lamp in
 * tools/parts/render_parts.py (Blender), with their own shadow in the picture's alpha. Drawn from the half nearest
 * above the wanted size: scaled down in one step their grain would flicker. */
static const juce::Image &part(const juce::String &name, float pixels)
{
    using namespace juce;
    auto &v = get().parts[name];
    if (v.empty()) {
        int n = 0;
        const char *d = BinaryData::getNamedResource((name + (name.startsWith("cheek") ? "_jpg" : "_png")).toRawUTF8(), n);
        Image im = d != nullptr ? swtd::soft(ImageFileFormat::loadFrom(d, (size_t)n)) : Image();
        if (im.isNull())
            im = swtd::picture(Image::ARGB, 2, 2, true);
        im = SoftwareImageType().convert(im.convertedToFormat(Image::ARGB));
        v.push_back(im);
        while (v.back().getWidth() > 24) {
            const Image src = v.back();
            const int w = src.getWidth() / 2, h = src.getHeight() / 2;
            Image half(Image::ARGB, w, h, true, SoftwareImageType());
            {
                const Image::BitmapData a(src, Image::BitmapData::readOnly);
                Image::BitmapData o(half, Image::BitmapData::writeOnly);
                for (int y = 0; y < h; y++)
                    for (int x = 0; x < w; x++) {
                        const PixelARGB *t = (const PixelARGB *)a.getPixelPointer(x * 2, y * 2), *u = (const PixelARGB *)a.getPixelPointer(x * 2, y * 2 + 1);
                        auto m = [&](auto f) { return (uint8)((f(t[0]) + f(t[1]) + f(u[0]) + f(u[1]) + 2) / 4); };   /* (premultiplied: right as it is) */
                        *(PixelARGB *)o.getPixelPointer(x, y) = PixelARGB(m([](const PixelARGB &q) { return (int)q.getAlpha(); }), m([](const PixelARGB &q) { return (int)q.getRed(); }),
                                                                          m([](const PixelARGB &q) { return (int)q.getGreen(); }), m([](const PixelARGB &q) { return (int)q.getBlue(); }));
                    }
            }
            v.push_back(half);
        }
    }
    size_t k = 0;
    while (k + 1 < v.size() && (float)v[k + 1].getWidth() >= pixels * 0.92f)
        k++;
    return v[k];
}
static void drawPart(juce::Graphics &g, const juce::String &name, juce::Rectangle<float> r, float alpha = 1.0f)
{
    const auto &im = part(name, r.getWidth() * g.getInternalContext().getPhysicalPixelScaleFactor());
    juce::Graphics::ScopedSaveState ss(g);
    g.setImageResamplingQuality(juce::Graphics::highResamplingQuality);
    g.setOpacity(alpha);
    g.drawImage(im, r, juce::RectanglePlacement::stretchToFit);
}

/* a hash of a place: each knob and key a little its own, the same every time */
static juce::Random placed(juce::Rectangle<float> r, int salt)
{
    return juce::Random((juce::int64)(r.getCentreX() * 13.0f) * 7919 + (juce::int64)(r.getCentreY() * 17.0f) * 104729 + salt);
}

/* ------------------------------------------------------------------------------- the knob --- */
/* r: 64 units a side for the usual knob (its rubber foot's own size; the dots and the shadow reach further out), 83 for
 * FREQUENCY. The rubber's flutes turn with the knob (six pictures within one flute), the light on it stays; the cap's
 * slot is drawn here */
void drawKnob(juce::Graphics &g, juce::Rectangle<float> r, bool bipolar, bool endless, bool big, float pos, int seed)
{
    using namespace juce;
    const float d = jmin(r.getWidth(), r.getHeight()), u = d / (big ? 83.0f : 64.0f);     /* one panel unit */
    const Point<float> c = r.getCentre();
    if (!endless) {                      /* the dots; a bipolar knob's middle: a bar */
        g.setColour(col::legend.withAlpha(0.95f));
        const float rd = (big ? 48.5f : 38.6f) * u;
        for (int i = 0; i < 11; i++) {
            const float a = -2.45f + 4.9f * (float)i / 10.0f;
            if (bipolar && i == 5)
                g.fillRoundedRectangle(Rectangle<float>(2.7f * u, 6.6f * u).withCentre(c.translated(0.0f, -rd - 1.2f * u)), 1.2f * u);
            else
                g.fillEllipse(Rectangle<float>(3.5f * u, 3.5f * u).withCentre(c.getPointOnCircumference(rd, a)));
        }
    }
    Random rnd = Random(seed * 7919 + 13);
    const float ang = (endless ? pos * MathConstants<float>::twoPi : -2.45f + jlimit(0.0f, 1.0f, pos) * 4.9f);
    /* the body: the picture's flutes nearest to the angle */
    const float flute = MathConstants<float>::twoPi / (big ? 34.0f : 24.0f);
    float ph = (ang + rnd.nextFloat() * flute) / flute;
    ph -= std::floor(ph);
    const int k = jlimit(0, 5, (int)(ph * 6.0f));
    const float w = (big ? 41.5f : 32.0f) * 3.4f * u;
    const Point<float> cap = c.translated(0.0f, -2.2f * u);        /* (the camera looks a little from the front: the cap sits above the foot) */
    drawPart(g, (big ? "freq" : "knob") + String(k), Rectangle<float>(w, w).withCentre(cap.translated(w * 0.06f, w * 0.06f)));
    /* the cap: its own shade, a thumb's trace, the slot */
    const float rc = (big ? 27.0f : 17.8f) * u;
    auto disc = Rectangle<float>(rc * 2.0f, rc * 2.0f).withCentre(cap).reduced(0.5f * u);
    g.setColour((rnd.nextBool() ? Colours::white : Colours::black).withAlpha(0.05f * rnd.nextFloat()));
    g.fillEllipse(disc);
    {
        const Point<float> t = cap.getPointOnCircumference(rc * (0.15f + 0.35f * rnd.nextFloat()), rnd.nextFloat() * 6.28f);
        const float tr = rc * (0.35f + 0.25f * rnd.nextFloat());
        g.setGradientFill(ColourGradient(Colours::black.withAlpha(0.07f), t.x, t.y, Colours::transparentBlack, t.x + tr, t.y, true));
        g.fillEllipse(Rectangle<float>(tr * 2.0f, tr * 2.0f).withCentre(t).getIntersection(disc));
    }
    for (int i = 0; i < 3; i++) {        /* hair scratches */
        const Point<float> q = cap.getPointOnCircumference(rc * 0.75f * rnd.nextFloat(), rnd.nextFloat() * 6.28f);
        const float l = rc * (0.12f + 0.25f * rnd.nextFloat()), a = rnd.nextFloat() * 3.14f;
        g.setColour(Colours::black.withAlpha(0.05f + 0.08f * rnd.nextFloat()));
        g.drawLine(Line<float>(q, q.getPointOnCircumference(l, a)).withShortenedEnd(0.0f), 0.45f * u);
    }
    {
        const float a = ang + (rnd.nextFloat() - 0.5f) * 0.02f, sw = (big ? 3.9f : 2.9f) * u;
        Path slot;
        slot.addRoundedRectangle(-sw * 0.5f, -rc - 0.1f * u, sw, rc * 0.62f, sw * 0.48f);
        slot.applyTransform(AffineTransform::rotation(a).translated(cap.x, cap.y));
        g.setColour(Colours::white.withAlpha(0.55f));               /* (the slot's lit lip) */
        g.fillPath(slot, AffineTransform::translation(0.35f * u, 0.45f * u));
        g.setColour(Colour(0xff0c0c0d));
        g.fillPath(slot);
        Path in;
        in.addRoundedRectangle(-sw * 0.27f, -rc + 0.6f * u, sw * 0.54f, rc * 0.62f - 1.5f * u, sw * 0.26f);
        in.applyTransform(AffineTransform::rotation(a).translated(cap.x, cap.y));
        g.setColour(Colour(0xff2b2c2e));
        g.fillPath(in);
    }
    for (int i = 0; i < 4; i++) {        /* a grain of dust or two caught in the rubber */
        const Point<float> q = cap.getPointOnCircumference(rc * (1.18f + 0.5f * rnd.nextFloat()), rnd.nextFloat() * 6.28f);
        const float sz = (0.35f + 0.45f * rnd.nextFloat()) * u;
        g.setColour(Colour(0xffb9b6ae).withAlpha(0.10f + 0.22f * rnd.nextFloat()));
        g.fillEllipse(Rectangle<float>(sz, sz).withCentre(q));
    }
}

/* ---------------------------------------------------------------------------- the button --- */
/* a soft light round a lit part, ending within `reach` of its edge */
static void drawSpill(juce::Graphics &g, juce::Rectangle<float> r, float reach, float level)
{
    using namespace juce;
    reach *= spill;
    if (spill < 0.5f)                    /* (a cut-out picture has no room for it to end softly) */
        return;
    const int n = 16;
    for (int i = 0; i < n; i++) {
        const float t = (float)(i + 1) / (float)n;                   /* from far to near: the light adds up toward the edge */
        const float e = reach * (1.0f - t * 0.96f);
        g.setColour(Colour(0xff14c4ee).withAlpha(level * 0.105f * t * t));
        g.fillRoundedRectangle(r.expanded(e), e + 2.0f);
    }
}

/* r: the black frame round the key */
void drawButton(juce::Graphics &g, juce::Rectangle<float> r, BtnStyle s, bool on, bool down, bool over)
{
    using namespace juce;
    const bool pad = r.getHeight() > r.getWidth() * 0.7f, small = !pad && r.getWidth() < r.getHeight() * 2.35f && s == BtnStyle::rubber;
    const bool lit = on;
    const float nw = pad ? 50.0f : (small && !lit) ? 38.0f : (s == BtnStyle::pale || lit) ? 53.0f : 51.0f,
                nh = pad ? 44.0f : (small && !lit) ? 16.0f : (s == BtnStyle::pale || lit) ? 23.0f : 22.5f;
    const String name = pad ? (lit ? "pad_lit" : "pad_pale") : lit ? "key_lit" : s == BtnStyle::pale ? "key_pale" : small ? "small_dark" : "key_dark";
    const float sx = r.getWidth() / nw, sy = r.getHeight() / nh;
    Random rnd = placed(r, 5);
    if (lit)
        drawSpill(g, r, 13.0f * jmin(sx, sy), 1.0f);
    {   /* (each key a hair turned in its frame) */
        Graphics::ScopedSaveState ss(g);
        g.addTransform(AffineTransform::rotation((rnd.nextFloat() - 0.5f) * 0.007f, r.getCentreX(), r.getCentreY()));
        drawPart(g, name, Rectangle<float>((nw + 28.0f) * sx, (nh + 28.0f) * sy).withCentre(r.getCentre().translated(0.0f, down ? 0.5f : 0.0f)));
    }
    auto cap = r.reduced(2.9f * sx, 2.6f * sy).translated(-0.5f * sx, -0.5f * sy);
    if (!lit) {                          /* worn smooth in the middle, a little grime low down */
        const bool pale = s == BtnStyle::pale;
        const float a = (pale ? 0.05f : 0.035f) * (0.4f + rnd.nextFloat());
        const Point<float> q(cap.getCentreX() + (rnd.nextFloat() - 0.5f) * cap.getWidth() * 0.4f, cap.getCentreY() + (rnd.nextFloat() - 0.5f) * cap.getHeight() * 0.3f);
        Graphics::ScopedSaveState ss(g);
        Path clip;
        clip.addRoundedRectangle(cap, 1.5f * sx);
        g.reduceClipRegion(clip);
        g.setGradientFill(ColourGradient((pale ? Colour(0xff6a5f50) : Colours::white).withAlpha(a), q.x, q.y, Colours::transparentBlack, q.x + cap.getWidth() * 0.35f, q.y, true));
        g.fillRect(cap);
        g.setGradientFill(ColourGradient(Colours::transparentBlack, 0.0f, cap.getCentreY(), Colours::black.withAlpha(pale ? 0.07f : 0.12f), 0.0f, cap.getBottom(), false));
        g.fillRect(cap);
    }
    {   /* hair scratches and a grain or two, each key its own */
        const bool light = s == BtnStyle::pale || lit;
        for (int i = 0; i < 5; i++) {
            const Point<float> q(cap.getX() + cap.getWidth() * (0.08f + 0.84f * rnd.nextFloat()), cap.getY() + cap.getHeight() * (0.12f + 0.76f * rnd.nextFloat()));
            const float l = (1.5f + 7.0f * rnd.nextFloat() * rnd.nextFloat()) * sx, a = (rnd.nextFloat() - 0.5f) * 1.6f + 1.57f;
            Graphics::ScopedSaveState ss(g);
            g.reduceClipRegion(cap.toNearestInt());
            g.setColour((light ? Colour(0xff3a3834) : Colour(0xffd8d5cc)).withAlpha(0.05f + 0.13f * rnd.nextFloat()));
            g.drawLine(Line<float>(q, q.getPointOnCircumference(l, a)), 0.45f * sx);
        }
        for (int i = 0; i < 2; i++) {
            const float sz = (0.4f + 0.5f * rnd.nextFloat()) * sx;
            g.setColour((light ? Colour(0xff4a463e) : Colour(0xffc9c5bb)).withAlpha(0.12f + 0.2f * rnd.nextFloat()));
            g.fillEllipse(cap.getX() + cap.getWidth() * (0.06f + 0.86f * rnd.nextFloat()), cap.getY() + cap.getHeight() * (0.1f + 0.75f * rnd.nextFloat()), sz, sz);
        }
    }
    if (down || over) {
        g.setColour(down ? Colours::black.withAlpha(0.20f) : Colours::white.withAlpha(0.05f));
        g.fillRoundedRectangle(cap, 1.5f * sx);
    }
}

/* a pill LED, w wide */
void drawLed(juce::Graphics &g, juce::Point<float> c, float w, float level)
{
    using namespace juce;
    level = jlimit(0.0f, 1.0f, level);
    const float u = w / 21.0f * 1.06f;
    const auto r = Rectangle<float>(36.0f * u, 24.0f * u).withCentre(c);
    if (level > 0.02f)
        drawSpill(g, Rectangle<float>(15.0f * u, 5.0f * u).withCentre(c), 10.5f * u, 1.25f * level);
    drawPart(g, "led0", r);
    if (level > 0.02f)
        drawPart(g, "led1", r, level);
}

/* ---------------------------------------------------------------------------- the slider --- */
/* r: 60 wide, as high as the slot; the travel ends 11 short of it at either end */
constexpr float FADER_END = 11.0f;
void drawSliderBack(juce::Graphics &g, juce::Rectangle<float> r)
{
    using namespace juce;
    const float u = r.getWidth() / 60.0f, cx = r.getCentreX(), top = r.getY() + FADER_END * u, bot = r.getBottom() - FADER_END * u;
    g.setColour(col::legend.withAlpha(0.95f));       /* the scale's lines either side */
    for (int i = 0; i < 11; i++) {
        const float y = top + (bot - top) * (float)i / 10.0f, h = (i == 0 || i == 10 ? 2.6f : 1.3f) * u;
        g.fillRect(Rectangle<float>(cx - 26.0f * u, y - h * 0.5f, 15.5f * u, h));
        g.fillRect(Rectangle<float>(cx + 10.5f * u, y - h * 0.5f, 15.5f * u, h));
    }
    auto slot = Rectangle<float>(14.5f * u, r.getHeight()).withCentre(r.getCentre());
    g.setColour(Colours::black.withAlpha(0.45f));
    g.fillRoundedRectangle(slot.expanded(0.7f * u), 1.8f * u);
    g.setColour(Colours::white.withAlpha(0.10f));    /* (the cut edge catching the lamp) */
    g.fillRect(Rectangle<float>(slot.getX() + 1.0f * u, slot.getBottom(), slot.getWidth() - 2.0f * u, 0.7f * u));
    g.fillRect(Rectangle<float>(slot.getRight(), slot.getY() + 1.0f * u, 0.7f * u, slot.getHeight() - 2.0f * u));
    g.setGradientFill(ColourGradient(Colour(0xff020202), slot.getX(), 0.0f, Colour(0xff0d0d0e), slot.getRight(), 0.0f, false));
    g.fillRoundedRectangle(slot, 1.2f * u);
    /* the two felt lips that keep the dust out, meeting in the middle, frayed */
    Random rnd = placed(r, 3);
    g.setColour(Colours::black);
    g.fillRect(Rectangle<float>(1.0f * u, slot.getHeight()).withCentre(slot.getCentre()));
    for (int i = 0; i < 90; i++) {
        const float y = slot.getY() + slot.getHeight() * rnd.nextFloat();
        const bool left = rnd.nextBool();
        const float l = (1.0f + 3.5f * rnd.nextFloat()) * u, x = left ? cx - 0.6f * u - l : cx + 0.6f * u;
        g.setColour(Colour(0xff6d6a66).withAlpha(0.06f + 0.16f * rnd.nextFloat()));
        g.fillRect(Rectangle<float>(x, y, l, 0.45f * u));
    }
    for (int i = 0; i < 14; i++) {
        const float sz = (0.4f + 0.5f * rnd.nextFloat()) * u;
        g.setColour(Colour(0xffc8c4bb).withAlpha(0.15f + 0.3f * rnd.nextFloat()));
        g.fillEllipse(slot.getX() + slot.getWidth() * rnd.nextFloat() * 0.95f, slot.getY() + slot.getHeight() * rnd.nextFloat() * 0.99f, sz, sz);
    }
}
void drawSliderCap(juce::Graphics &g, juce::Rectangle<float> r, float pos)
{
    using namespace juce;
    const float u = r.getWidth() / 60.0f, top = r.getY() + FADER_END * u, bot = r.getBottom() - FADER_END * u;
    const float y = bot - (bot - top) * jlimit(0.0f, 1.0f, pos);
    Random rnd = placed(r, 9);
    Graphics::ScopedSaveState ss(g);
    g.addTransform(AffineTransform::rotation((rnd.nextFloat() - 0.5f) * 0.02f, r.getCentreX(), y));
    drawPart(g, "fader", Rectangle<float>(75.0f * u, 67.0f * u).withCentre({r.getCentreX() + 2.0f * u, y + 1.4f * u}));
}

/* ------------------------------------------------------------------- sections and the face --- */
void drawLegend(juce::Graphics &g, const juce::String &t, juce::Rectangle<float> r, float size, juce::Justification j)
{
    g.setColour(col::legend);
    g.setFont(font(Face::label, size));
    g.drawFittedText(t, r.toNearestInt(), j, 2, 0.8f);
}

void drawSection(juce::Graphics &g, juce::Rectangle<float> r, const juce::String &title, bool arrow, bool zoom)
{
    using namespace juce;
    /* a field printed darker than the coat: what is left between the fields are the Peak's grey dividing lines */
    g.setColour(Colours::black.withAlpha(0.36f));
    g.fillRect(r);
    g.setColour(col::blue);
    g.fillRect(r.withHeight(5.0f));
    g.setColour(col::legend);
    g.setFont(font(Face::title, 15.6f));
    g.drawText(title, r.withTrimmedTop(6.0f).withTrimmedLeft(7.0f).withHeight(20.0f), Justification::centredLeft, false);
    if (arrow) {
        Path p;
        float x = r.getRight() - 16.0f, y = r.getY() + 9.0f;
        p.addTriangle(x, y, x, y + 12.0f, x + 10.0f, y + 6.0f);
        g.setColour(col::blue);
        g.fillPath(p);
    }
    if (zoom && title.isNotEmpty()) {   /* a small magnifier after the name: a click on either shows the section large */
        auto t = sectionTab(r, title);
        const Point<float> c(t.getRight() - 8.0f, t.getCentreY() - 1.0f);
        g.setColour(col::legend.withAlpha(0.55f));
        g.drawEllipse(Rectangle<float>(8.0f, 8.0f).withCentre(c), 1.5f);
        g.drawLine(c.x + 2.9f, c.y + 2.9f, c.x + 5.6f, c.y + 5.6f, 2.0f);
    }
}

juce::Rectangle<float> sectionTab(juce::Rectangle<float> r, const juce::String &title)
{
    using namespace juce;
    GlyphArrangement ga;
    ga.addLineOfText(font(Face::title, 15.6f), title, 0.0f, 0.0f);
    float w = ga.getBoundingBox(0, -1, true).getWidth();
    auto t = Rectangle<float>(r.getX() + 3.0f, r.getY() + 5.0f, w + 30.0f, 22.0f);
    if (t.getRight() > r.getRight() - 2.0f)   /* (a narrow section: the magnifier in its corner, under the name) */
        t = Rectangle<float>(r.getX() + 3.0f, r.getY() + 5.0f, r.getWidth() - 5.0f, 42.0f);
    return t;
}

/* ---------------------------------------------------------------------------------- the coat --- */
/* The panel's finish (SOLARIS-23's): a black textured powder coat on steel, a dense, even field of tiny round bumps,
 * each about a panel unit across and lit from the upper left (a bright crown, a dark foot), the pigment's own grain
 * between them: at arm's length a soft matte black metal, close up a fine pebbling. Made at the pixel density it is
 * shown at (an 8K screen gets its own), kept per density, tiling seamlessly. */
static juce::Image makeCoat(float sc)
{
    using namespace juce;
    const int T = 512;
    std::vector<float> h((size_t)(T * T), 0.0f);
    Random rnd(7719);
    const float spacing = jmax(1.7f, 0.92f * sc);
    const int n = (int)((float)T / spacing);
    const float cell = (float)T / (float)n;
    for (int gy = 0; gy < n; gy++)
        for (int gx = 0; gx < n; gx++) {
            float cx = ((float)gx + 0.2f + 0.6f * rnd.nextFloat()) * cell, cy = ((float)gy + 0.2f + 0.6f * rnd.nextFloat()) * cell;
            float rad = cell * (0.42f + 0.18f * rnd.nextFloat()), amp = 0.7f + 0.5f * rnd.nextFloat();
            int x0 = (int)std::floor(cx - rad * 1.8f), x1 = (int)std::ceil(cx + rad * 1.8f);
            int y0 = (int)std::floor(cy - rad * 1.8f), y1 = (int)std::ceil(cy + rad * 1.8f);
            for (int y = y0; y <= y1; y++)
                for (int x = x0; x <= x1; x++) {
                    float dx = ((float)x - cx) / rad, dy = ((float)y - cy) / rad, e = dx * dx + dy * dy;
                    if (e < 3.2f)
                        h[(size_t)(((y % T + T) % T) * T + ((x % T + T) % T))] += amp * std::exp(-e);
                }
        }
    Image im(Image::ARGB, T, T, true, SoftwareImageType());
    Image::BitmapData bd(im, Image::BitmapData::writeOnly);
    const float LX = -0.55f, LY = -0.68f, LZ = 0.48f, ln = std::sqrt(LX * LX + LY * LY + LZ * LZ);
    const float lx = LX / ln, ly = LY / ln, lz = LZ / ln, k = 0.9f;
    const float soft = jlimit(0.55f, 1.0f, sc * 0.5f);   /* (at one pixel a unit the bumps are pixels: quieter) */
    for (int y = 0; y < T; y++)
        for (int x = 0; x < T; x++) {
            float dx = h[(size_t)(y * T + (x + 1) % T)] - h[(size_t)(y * T + (x + T - 1) % T)];
            float dy = h[(size_t)(((y + 1) % T) * T + x)] - h[(size_t)(((y + T - 1) % T) * T + x)];
            float nx = -dx * k, ny = -dy * k, nl = std::sqrt(nx * nx + ny * ny + 1.0f);
            float v = (nx * lx + ny * ly + lz) / nl - lz + (rnd.nextFloat() - 0.5f) * 0.05f;
            Colour c = v > 0.0f ? Colour(0xffe8e6e0).withAlpha(soft * jmin(0.055f, v * 0.10f)) : Colours::black.withAlpha(soft * jmin(0.20f, -v * 0.27f));
            bd.setPixelColour(x, y, c);
        }
    return im;
}

void drawPanelFace(juce::Graphics &g, juce::Rectangle<float> r, float sc)
{
    using namespace juce;
    /* the steel's black, a little warmer and cooler in large soft patches (the coat thicker and thinner) */
    g.setColour(Colour(0xff393c3f));
    g.fillRect(r);
    Random rnd(1923);
    for (int i = 0; i < (int)(r.getWidth() * r.getHeight() / 30000.0f); i++) {
        float x = r.getX() + rnd.nextFloat() * r.getWidth(), y = r.getY() + rnd.nextFloat() * r.getHeight();
        float s = 40.0f + rnd.nextFloat() * 180.0f;
        Colour c = rnd.nextFloat() < 0.5f ? Colour(0xff55585c) : Colour(0xff1c1d1f);
        ColourGradient cg(c.withAlpha(0.08f), x, y, c.withAlpha(0.0f), x + s, y, true);
        g.setGradientFill(cg);
        g.fillEllipse(x - s, y - s, s * 2.0f, s * 2.0f);
    }
    /* the coat, at this density */
    {
        auto &cache = get().coat;
        int key = jlimit(4, 32, (int)std::lround(sc * 4.0f));
        auto it = cache.find(key);
        if (it == cache.end())
            it = cache.emplace(key, makeCoat((float)key / 4.0f)).first;
        Graphics::ScopedSaveState ss(g);
        g.reduceClipRegion(r.toNearestInt());
        float k = 4.0f / (float)key;
        g.setFillType(FillType(it->second, AffineTransform::scale(k).translated(r.getX(), r.getY())));
        g.fillRect(r);
    }
    /* the light across the sheet: brighter at the upper left, a soft sheen across the middle */
    g.setGradientFill(ColourGradient(Colours::white.withAlpha(0.035f), r.getX(), r.getY(), Colours::black.withAlpha(0.16f), r.getRight(),
                                     r.getBottom(), false));
    g.fillRect(r);
    ColourGradient sheen(Colours::white.withAlpha(0.0f), r.getX(), r.getY() + r.getHeight() * 0.1f, Colours::white.withAlpha(0.0f),
                         r.getRight(), r.getBottom(), false);
    sheen.addColour(0.42, Colours::white.withAlpha(0.025f));
    g.setGradientFill(sheen);
    g.fillRect(r);
}

/* A few years of use, over the print: gentle. */
/* A few years of use, over the print: the coat rubbed glossy round the knobs played most, light scuffs, fine
 * scratches (most along the hand's way across the panel), a few chips at the edges, the print worn thin in pin-holes.
 * Gentle: a cared-for instrument, not a relic. px: one screen pixel in panel units (hairlines a pixel wide). Fixed
 * seeds: the same panel every time. */
void drawWear(juce::Graphics &g, juce::Rectangle<float> r, float px, const std::vector<juce::Point<float>> &played)
{
    using namespace juce;
    Random rnd(4242);
    auto P = [&](float mx, float my) { return Point<float>(r.getX() + mx * r.getWidth(), r.getY() + my * r.getHeight()); };
    /* round the knobs played most: the coat polished in a ring, fine circular scratches from the fingers */
    for (auto c : played) {
        float rr = 30.0f + rnd.nextFloat() * 8.0f;
        ColourGradient cg(Colours::white.withAlpha(0.0f), c.x, c.y, Colours::white.withAlpha(0.0f), c.x + rr * 1.6f, c.y, true);
        cg.addColour(0.62, Colours::white.withAlpha(0.035f + 0.02f * rnd.nextFloat()));
        g.setGradientFill(cg);
        g.fillEllipse(Rectangle<float>(rr * 3.2f, rr * 3.2f).withCentre(c));
        for (int k = 0; k < 26; k++) {
            float a0 = rnd.nextFloat() * 6.283f, len = 0.3f + rnd.nextFloat() * 1.1f, rad = rr * (0.85f + rnd.nextFloat() * 0.6f);
            Path p;
            p.addCentredArc(c.x, c.y, rad, rad, 0.0f, a0, a0 + len, true);
            g.setColour(Colour(0xffcfccc4).withAlpha(0.05f + 0.07f * rnd.nextFloat()));
            g.strokePath(p, PathStrokeType(px));
        }
    }
    /* light scuffs */
    for (int i = 0; i < 9; i++) {
        auto c = P(rnd.nextFloat(), rnd.nextFloat());
        float w = 30.0f + rnd.nextFloat() * 120.0f, h = w * (0.2f + rnd.nextFloat() * 0.3f), ang = rnd.nextFloat() * 3.14f;
        Graphics::ScopedSaveState s(g);
        g.addTransform(AffineTransform::rotation(ang, c.x, c.y));
        float a = 0.025f + 0.04f * rnd.nextFloat();
        g.setGradientFill(ColourGradient(Colour(0xff8a8780).withAlpha(a), c.x, c.y, Colour(0xff8a8780).withAlpha(0.0f), c.x + w * 0.5f, c.y, true));
        g.fillEllipse(c.x - w * 0.5f, c.y - h * 0.5f, w, h);
        for (int k = 0; k < 10; k++) {
            float yy = c.y + (rnd.nextFloat() - 0.5f) * h * 0.8f, xx = c.x + (rnd.nextFloat() - 0.5f) * w * 0.6f;
            g.setColour(Colour(0xff9a968c).withAlpha(a * 0.9f));
            g.drawLine(xx - w * 0.2f, yy, xx + w * 0.2f, yy, px);
        }
    }
    /* fine scratches: a groove's shadow and its lit lip */
    for (int i = 0; i < 46; i++) {
        auto a = P(rnd.nextFloat(), rnd.nextFloat());
        float len = rnd.nextFloat() < 0.9f ? 3.0f + rnd.nextFloat() * 20.0f : 20.0f + rnd.nextFloat() * 25.0f;
        float ang = rnd.nextFloat() < 0.6f ? -0.3f + rnd.nextFloat() * 0.6f : rnd.nextFloat() * 3.14f;
        auto b = a + Point<float>(std::cos(ang), std::sin(ang)) * len;
        Path p;
        p.startNewSubPath(a);
        p.quadraticTo((a + b) * 0.5f + Point<float>(rnd.nextFloat() - 0.5f, rnd.nextFloat() - 0.5f) * len * 0.15f, b);
        float w = px * (1.0f + rnd.nextFloat() * 0.6f);
        PathStrokeType st(w, PathStrokeType::curved, PathStrokeType::rounded);
        g.setColour(Colours::black.withAlpha(0.25f));
        g.strokePath(p, st, AffineTransform::translation(w * 0.7f, w * 0.7f));
        g.setColour(Colour(0xffc4c1b8).withAlpha(len > 50.0f ? 0.035f + 0.04f * rnd.nextFloat() : 0.05f + 0.1f * rnd.nextFloat()));
        g.strokePath(p, st);
    }
    /* a few chips at the edges, bare steel with a dark lip */
    for (int i = 0; i < 5; i++) {
        float t = rnd.nextFloat();
        int side = rnd.nextInt(2);
        Point<float> c = side == 0 ? P(t, 0.0f) : P(t, 1.0f);
        c.y += (side == 0 ? 1.0f : -1.0f) * rnd.nextFloat() * 3.0f;
        Path chip;
        int n = 7 + rnd.nextInt(4);
        float s = 0.8f + rnd.nextFloat() * rnd.nextFloat() * 3.5f;
        for (int k = 0; k < n; k++) {
            float a = (float)k / (float)n * 6.283f;
            auto q = c + Point<float>(std::cos(a), std::sin(a)) * s * (0.45f + rnd.nextFloat() * 0.7f);
            if (k)
                chip.lineTo(q);
            else
                chip.startNewSubPath(q);
        }
        chip.closeSubPath();
        g.setColour(Colours::black.withAlpha(0.5f));
        g.strokePath(chip, PathStrokeType(px * 1.4f));
        g.setGradientFill(ColourGradient(Colour(0xffc8c9c4), c.x - s, c.y - s, Colour(0xff626360), c.x + s, c.y + s, false));
        g.fillPath(chip);
    }
    /* dust, fine and sparse, more toward the edges of the fields */
    for (int i = 0; i < (int)(r.getWidth() * r.getHeight() / 2600.0f); i++) {
        auto c = P(rnd.nextFloat(), rnd.nextFloat());
        const float s = 0.35f + 0.55f * rnd.nextFloat() * rnd.nextFloat();
        g.setColour(Colour(0xffc9c5bb).withAlpha(0.06f + 0.24f * rnd.nextFloat() * rnd.nextFloat()));
        g.fillEllipse(c.x, c.y, s, s * (0.7f + 0.6f * rnd.nextFloat()));
    }
    /* the print worn: pin-holes of the coat over it */
    const int n = (int)(r.getWidth() * r.getHeight() * 0.0004f / jmax(0.25f, px));
    for (int i = 0; i < n; i++) {
        auto c = P(rnd.nextFloat(), rnd.nextFloat());
        float s = px * (0.8f + rnd.nextFloat() * 1.4f);
        g.setColour(Colour(0xff26282a).withAlpha(0.25f + 0.45f * rnd.nextFloat()));
        g.fillEllipse(c.x, c.y, s, s * (0.6f + rnd.nextFloat() * 0.8f));
    }
}

void drawWood(juce::Graphics &g, juce::Rectangle<float> r, int seed)
{
    drawPart(g, "cheek" + juce::String(seed & 1), r);
}

void drawTag(juce::Graphics &g, juce::Rectangle<float> r)
{
    const juce::Image &tag = get().tag;
    if (tag.isNull())
        return;
    auto fit = juce::RectanglePlacement(juce::RectanglePlacement::centred).appliedTo(tag.getBounds().toFloat(), r);
    g.setColour(col::legend);
    g.drawImage(tag, fit, juce::RectanglePlacement::stretchToFit, true);
}

void drawSym(juce::Graphics &g, Sym s, juce::Rectangle<float> r, float thick)
{
    using namespace juce;
    Path p;
    float x0 = r.getX(), x1 = r.getRight(), y0 = r.getY(), y1 = r.getBottom(), ym = r.getCentreY(), w = r.getWidth();
    switch (s) {
    case Sym::sine:
        p.startNewSubPath(x0, ym);
        for (int i = 1; i <= 16; i++)
            p.lineTo(x0 + w * (float)i / 16.0f, ym - (y1 - y0) * 0.5f * std::sin((float)i / 16.0f * 6.2832f));
        break;
    case Sym::tri:
        p.startNewSubPath(x0, y1);
        p.lineTo(x0 + w * 0.5f, y0);
        p.lineTo(x1, y1);
        break;
    case Sym::saw:
        p.startNewSubPath(x0, y1);
        p.lineTo(x1, y0);
        p.lineTo(x1, y1);
        break;
    case Sym::rampDown:
        p.startNewSubPath(x0, y1);
        p.lineTo(x0, y0);
        p.lineTo(x1, y1);
        break;
    case Sym::square:
        p.startNewSubPath(x0, y1);
        p.lineTo(x0, y0);
        p.lineTo(x0 + w * 0.5f, y0);
        p.lineTo(x0 + w * 0.5f, y1);
        p.lineTo(x1, y1);
        p.lineTo(x1, y0);
        break;
    case Sym::sh:
        p.startNewSubPath(x0, ym);
        p.lineTo(x0 + w * 0.25f, ym);
        p.lineTo(x0 + w * 0.25f, y0);
        p.lineTo(x0 + w * 0.5f, y0);
        p.lineTo(x0 + w * 0.5f, y1);
        p.lineTo(x0 + w * 0.75f, y1);
        p.lineTo(x0 + w * 0.75f, ym);
        p.lineTo(x1, ym);
        break;
    }
    g.setColour(col::legend);
    g.strokePath(p, PathStrokeType(thick, PathStrokeType::mitered, PathStrokeType::square));
}

} // namespace pkui
