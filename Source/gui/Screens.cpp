#include "Screens.h"

namespace street
{
using namespace juce;
constexpr auto relaxed = std::memory_order_relaxed;

String hzText (float hz) { return hz >= 9950.0f ? String (roundToInt (hz / 1000.0f)) + "kHz" : hz >= 1000.0f ? String (hz / 1000.0f, 1) + "kHz" : String (roundToInt (hz)) + "Hz"; }
static String dbText (float v, int decimals = 1) { if (std::abs (v) < 0.05f) v = 0; return (v > 0 ? "+" : "") + String (v, decimals) + "dB"; }
/** Pendiente que se descuenta para que un balance normal se vea horizontal. */
static float tilt (float hz) { return 3.0f * std::log2 (hz / 1000.0f) + 9.7f; }

//============================================================================== MixModel
void MixModel::tick (Shared& ui, float dt)
{
    if ((wait -= dt) > 0) return;
    wait = 0.08f;
    auto& a = ui.proc.engine.analyzer;
    const double sr = ui.proc.getSampleRate() > 0 ? ui.proc.getSampleRate() : 48000.0;
    const auto s = ui.proc.readSettings();
    const bool was = ready;
    ready = a.ready();
    Curve post;
    for (int i = 0; i < kPoints; ++i)
    {
        const auto k = (size_t) i;
        pre[k] = a.spectrum[k].load (relaxed);
        eq[k] = s.eqOn ? eqDb (s.eq, pointHz (i), sr) : 0.0f;
        post[k] = pre[k] + eq[k];
    }
    const int target = ui.index (id::tone);
    const auto d = deviation (post, target);
    const float mixK = ready && was && target == lastTarget ? 0.35f : 1.0f;
    for (size_t i = 0; i < d.size(); ++i) dev[i] += mixK * (d[i] - dev[i]);
    lastTarget = target;
    match = matchPercent (d);
    shortTerm = a.shortTerm.load (relaxed);  integrated = a.integrated.load (relaxed);
    correlation = a.correlation.load (relaxed);  side = a.side.load (relaxed);  lowSide = a.lowSide.load (relaxed);
    judgement = ready ? judge (d, ui.device(), { side, correlation, lowSide }) : Judgement {};
    ++revision;
}

//============================================================================== Consejo
Advice describe (const Judgement& j, int device)
{
    static constexpr const char* place[] { "studio monitors", "the car", "phone speakers", "the TV", "the China Spk", "laptop speakers", "a club PA" };
    const String where = place[jlimit (0, kDevices - 1, device)];
    auto text = [&] (const Finding& f) -> Advice
    {
        const float over = std::abs (f.amount);
        const String amt = String (jmax (0.5f, over), 1) + "dB", fix = String (jlimit (1.0f, 6.0f, over * 0.75f), 1) + "dB", hz = hzText (f.hz);
        switch (f.issue)
        {
            case Issue::subHot:       return { "Sub-bass around " + hz + " is " + amt + " too hot; " + (device == club ? "the room will boom." : device == phone || device == laptop ? "it eats headroom you never hear on " + where + "." : where + " will distort."), "Cut about " + fix + " near " + hz + "." };
            case Issue::bassHot:      return { "Bass around " + hz + " is " + amt + " too loud for " + where + ".", "Cut about " + fix + " near " + hz + "." };
            case Issue::bassGone:     return { "The low end gets lost on " + where + ".", f.hz > 200.0f ? "Add harmonics or lift " + fix + " around " + hzText (f.hz * 1.5f) + "." : "Lift about " + fix + " around " + hzText (jmax (60.0f, f.hz * 1.5f)) + "." };
            case Issue::mud:          return { "Low-mids around " + hz + " are " + amt + " heavy and sound boxy on " + where + ".", "Cut about " + fix + " near " + hz + "." };
            case Issue::thinLowMid:   return { "Low-mids are thin on " + where + ".", "Lift about " + fix + " around " + hz + "." };
            case Issue::harsh:        return { "High-mids around " + hz + " are overly harsh on " + where + ".", "Soften about " + fix + " near " + hz + "." };
            case Issue::vocalsBuried: return { "Vocals sit too far back on " + where + ".", "Lift about " + fix + " around " + hz + "." };
            case Issue::airHot:       return { "Highs around " + hz + " are too bright.", "Cut about " + fix + " above " + hz + "." };
            case Issue::dull:         return { "The mix sounds dull on " + where + ".", "Lift about " + fix + " above 8kHz." };
            case Issue::monoLoss:     return { "Too much Side (" + String (roundToInt (f.amount)) + "%): parts fade when " + where + " sums to mono.", "Narrow the wide elements and check MONO." };
            case Issue::wideLows:     return { "Lows under 150Hz are not centered (" + String (roundToInt (f.amount)) + "% Side).", "Keep kick and bass in mono." };
            case Issue::none:         break;
        }
        return {};
    };
    if (j.verdict == Verdict::listening) return { "Play the loudest section of your song.", "The verdict needs a few seconds of audio." };
    if (j.verdict == Verdict::good) return { "Balance holds up on " + where + ".", j.first.severity > 0.8f ? "Small detail: " + text (j.first).action : String ("Low end and 2-4kHz are under control.") };
    auto a = text (j.first);
    if (j.second.issue != Issue::none)
    {
        const auto b = text (j.second);
        a.problem << " " << b.problem;  a.action << " " << b.action;
    }
    return a;
}

//============================================================================== Modo A
SimulationScreen::SimulationScreen (Shared& s, MixModel& m) : RackItem (s), mix (m)
{
    view = onlyA;
    place ({ 272, 147, 800, 300 });
    setTitle ("Device simulation");
}

void SimulationScreen::tick (float dt)
{
    if (! isVisible()) return;
    auto& e = ui.proc.engine;
    const int now = ui.device();
    if (now != device) { previous = device; device = now; blend = previous < 0 ? 1.0f : 0.0f; }
    const float out = jmax (e.meters.out[0].load (relaxed), e.meters.out[1].load (relaxed));
    level += (jmin (1.0f, out) - level) * jmin (1.0f, dt * (out > level ? 40.0f : 7.0f));
    if (level > bass + 0.16f && ring >= 1.0f) ring = 0;             // golpe: sale una onda del altavoz
    bass += (level - bass) * jmin (1.0f, dt * 2.5f);
    ring = jmin (1.0f, ring + dt * 2.2f);
    phase = std::fmod (phase + dt * 0.9f, 1.0f);
    blend = jmin (1.0f, blend + dt * 5.0f);
    live = approach (live, ui.on (id::sim) && ! ui.on (id::bypass) ? 1.0f : 0.0f, dt, 12.0f);
    const float k = jmin (1.0f, dt * 9.0f);
    for (int i = 0; i < kPoints; ++i)
    {
        const auto p = (size_t) i;
        const float r = ui.proc.deviceResponse (i);
        shown[p] += k * (r - shown[p]);
        heard[p] += k * ((mix.ready ? mix.dev[p] : 0.0f) + r - heard[p]);
    }
    if ((wait -= dt) > 0) return;
    wait = 1.0f / 31.0f;                                            // 30 cuadros bastan para esta pantalla
    repaint();
}

void SimulationScreen::paint (Graphics& g)
{
    toCanvas (g);
    Path clip;  clip.addRoundedRectangle (272.6f, 147.6f, 798.6f, 298.2f, 4.5f);
    g.reduceClipRegion (clip);
    paintScene (g);
    paintAnalysis (g);
}

void SimulationScreen::paintScene (Graphics& g)
{
    Graphics::ScopedSaveState ss (g);
    g.reduceClipRegion (scene.toNearestInt());
    auto image = [&] (int d, float alpha)
    {
        if (alpha < 0.004f || d < 0) return;
        g.setOpacity (alpha);
        g.drawImage (ui.skin.scene (d), scene, RectanglePlacement::stretchToFit);
    };
    if (blend < 1.0f) image (previous, 1.0f);
    image (device, blend);
    if (live < 1.0f) { g.setColour (Colour (0xff10161c).withAlpha (0.66f * (1.0f - live))); g.fillRect (scene); }

    // ondas que salen de los altavoces de cada equipo
    static const std::array<std::vector<std::array<float, 3>>, kDevices> cones {{
        { { 147, 118, 34 }, { 653, 118, 34 } }, { { 62, 172, 20 }, { 738, 172, 20 }, { 400, 150, 26 } }, { { 400, 72, 20 }, { 414, 222, 12 } },
        { { 262, 157, 18 }, { 538, 157, 18 } }, { { 290, 121, 23 }, { 510, 121, 23 } }, { { 232, 184, 14 }, { 568, 184, 14 } }, { { 69, 147, 29 }, { 731, 147, 29 } } }};
    const float energy = jlimit (0.0f, 1.0f, level * 1.3f) * live;
    if (energy > 0.02f)
        for (const auto& c : cones[(size_t) jlimit (0, kDevices - 1, device)])
        {
            const float x = scene.getX() + c[0], y = scene.getY() + c[1], r = c[2];
            ColourGradient halo (fade (col::hot, 0.34f * energy), x, y, fade (col::hot, 0.0f), x + r * 1.9f, y, true);
            g.setGradientFill (halo);  g.fillEllipse (x - r * 1.9f, y - r * 1.9f, r * 3.8f, r * 3.8f);
            if (ring < 1.0f) { const float q = r * (1.0f + 1.6f * ring); g.setColour (fade (col::pink, 0.55f * (1.0f - ring) * live)); g.drawEllipse (x - q, y - q, 2 * q, 2 * q, 1.4f); }
        }

    // respuesta del equipo (rosa) y tu mezcla escuchada en él (gris)
    auto curve = [&] (const Curve& c)
    {
        Path p;
        for (int i = 0; i < kPoints; ++i)
        {
            const float x = scene.getX() + scene.getWidth() * (float) i / (float) (kPoints - 1), y = jlimit (scene.getY() + 6.0f, scene.getBottom() + 12.0f, 300.0f - 2.7f * c[(size_t) i]);
            if (i == 0) p.startNewSubPath (x, y); else p.lineTo (x, y);
        }
        return p.createPathWithRoundedCorners (6.0f);
    };
    g.setColour (Colour (0xffb9c1c9).withAlpha (mix.ready ? 0.62f : 0.30f));
    g.strokePath (curve (heard), PathStrokeType (1.8f, PathStrokeType::curved));
    Skin::glow (g, curve (shown), Colour (0xffff7fb0).withMultipliedAlpha (0.35f + 0.65f * live), 2.0f, 0.55f + 0.75f * energy);

    // leyenda
    float x = 284;
    auto key = [&] (Colour c, const char* s) { g.setColour (c); g.fillRoundedRectangle (x, 350.6f, 14, 1.8f, 0.9f); ui.skin.text (g, s, x + 18.0f, 351.5f, 9.6f, Colour (0xffb9c1c9), Justification::left); x += 27.0f + ui.skin.width (s, 9.6f); };
    g.setColour (Colour (0xff0d1319).withAlpha (0.72f));  g.fillRoundedRectangle (279, 344, 226, 15, 3);
    key (col::pink, "DEVICE RESPONSE");  key (Colour (0xffb9c1c9), "YOUR MIX THROUGH IT");

    // etiqueta de estado
    const bool on = ui.simulationAudible(), reference = ! on && ui.on (id::sim) && device == studio;
    const String tag = ui.on (id::bypass) ? String ("PLUGIN BYPASSED") : (on ? "SIMULATION ACTIVE: " : reference ? "REFERENCE: " : "SIMULATION BYPASSED: ") + String (deviceScreenName (device));
    const float w = ui.skin.width (tag, 12.6f, Skin::medium) + 18.0f;
    const Rectangle<float> r (1060.0f - w, 159, w, 23);
    const float pulse = on ? 0.5f + 0.5f * std::cos (MathConstants<float>::twoPi * phase) : 0.0f;
    g.setColour (on ? Colour (0xff5b1733).interpolatedWith (Colour (0xffa3204f), pulse * 0.7f).withAlpha (0.92f) : Colour (0xff20272e).withAlpha (0.92f));  g.fillRoundedRectangle (r, 3.5f);
    g.setColour (on ? Colour (0xffff7fae) : col::faint);  g.drawRoundedRectangle (r, 3.5f, 1.1f);
    ui.skin.text (g, tag, r.getCentreX(), r.getCentreY(), 12.6f, on ? Colour (0xffffc3d8) : col::dim, Justification::centred, Skin::medium);

    // qué respuesta al impulso está cargada
    const auto user = ui.proc.userImpulseName (device);
    const String ir = user.isEmpty() ? String ("IR: FACTORY") : "IR: " + (user.length() > 26 ? user.substring (0, 25) + "…" : user);
    chip.setWidth (ui.skin.width (ir, 10.6f, Skin::medium) + 24.0f);
    g.setColour (Colour (0xff131a21).withAlpha (0.85f));  g.fillRoundedRectangle (chip, 3.0f);
    g.setColour (Colour (0xff66717c).withAlpha (0.8f));   g.drawRoundedRectangle (chip, 3.0f, 0.8f);
    ui.skin.text (g, ir, chip.getX() + 7.0f, chip.getCentreY(), 10.6f, user.isEmpty() ? col::dim : col::soft, Justification::left, Skin::medium);
    Path a;  a.addTriangle (chip.getRight() - 13.0f, chip.getCentreY() - 2.0f, chip.getRight() - 6.0f, chip.getCentreY() - 2.0f, chip.getRight() - 9.5f, chip.getCentreY() + 2.4f);
    g.setColour (col::dim);  g.fillPath (a);

    if (on) { g.setColour (fade (Colour (0xffff3f55), 0.25f + 0.35f * pulse)); g.drawRoundedRectangle (273.4f, 148.4f, 797.0f, 296.6f, 4.0f, 1.8f); }
}

void SimulationScreen::paintAnalysis (Graphics& g)
{
    g.setGradientFill (ColourGradient (Colour (0xff1b2129), 0, 361, Colour (0xff10151b), 0, 446, false));
    g.fillRect (272.0f, 361.0f, 800.0f, 86.0f);
    g.setColour (Colour (0xff4a545f));  g.fillRect (272.0f, 360.4f, 800.0f, 1.0f);
    const auto& sk = ui.skin;
    sk.text (g, "MIX TRANSLATION ANALYSIS", 286, 377, 13.4f, col::text, Justification::left, Skin::medium);

    const auto v = mix.judgement.verdict;
    const auto c = v == Verdict::good ? col::green : v == Verdict::close ? col::amber : v == Verdict::bad ? col::red : Colour (0xff8d97a2);
    const Rectangle<float> r (286, 390.5f, 118, 42);
    g.setColour (c.interpolatedWith (Colour (0xff12161b), 0.78f));  g.fillRoundedRectangle (r, 5.0f);
    for (float e : { 2.6f, 1.2f }) { g.setColour (fade (c, 0.12f)); g.drawRoundedRectangle (r.expanded (e * 0.5f), 5.0f, 1.4f + e); }
    g.setColour (c);  g.drawRoundedRectangle (r, 5.0f, 1.5f);
    const String word = v == Verdict::good ? "GOOD MIX" : v == Verdict::close ? "ALMOST" : v == Verdict::bad ? "BAD MIX" : "LISTENING";
    const float total = sk.width ("[ " + word + " ]", 14.0f, Skin::medium) + (v == Verdict::listening ? 0.0f : 19.0f);
    float x = r.getCentreX() - total * 0.5f;
    if (v == Verdict::good) { g.fillRoundedRectangle (x, 405.0f, 13.5f, 13.5f, 2.5f); Path t; t.startNewSubPath (x + 3.2f, 412.0f); t.lineTo (x + 5.9f, 414.9f); t.lineTo (x + 10.6f, 408.6f); g.setColour (Colour (0xff10231a)); g.strokePath (t, PathStrokeType (1.9f)); x += 19; }
    else if (v != Verdict::listening) { Path t; t.addTriangle (x + 7.5f, 404.2f, x + 15.0f, 418.4f, x, 418.4f); g.fillPath (t); g.setColour (Colour (0xff1c1013)); g.fillRoundedRectangle (x + 6.6f, 408.6f, 1.8f, 5.0f, 0.9f); g.fillEllipse (x + 6.4f, 414.6f, 2.2f, 2.2f); x += 19; }
    sk.text (g, "[ " + word + " ]", x, 412, 14.0f, c, Justification::left, Skin::medium);

    // recomendación en dos líneas como mucho
    const auto advice = describe (mix.judgement, device);
    const String head = v == Verdict::good ? "RESULT: " : v == Verdict::listening ? "ANALYZER: " : "RECOMMENDATION: ";
    constexpr float px = 12.0f, left = 416.0f, limit = 1058.0f;
    float cx = left, cy = 396.5f;  int line = 0;
    sk.text (g, head, cx, cy, px, v == Verdict::listening ? col::dim : c, Justification::left, Skin::medium);
    cx += sk.width (head, px, Skin::medium);
    for (const auto& w : StringArray::fromTokens (advice.problem + " " + advice.action, " ", ""))
    {
        const float len = sk.width (w, px);
        if (cx + len > limit) { if (++line > 1) { sk.text (g, "…", cx - 2.0f, cy, px, col::text, Justification::left); break; } cx = left; cy += 14.5f; }
        sk.text (g, w, cx, cy, px, col::text, Justification::left);
        cx += len + sk.width ("n", px) * 0.46f;
    }
    x = sk.run (g, left, 428.5f, px, { { "Target: ", col::dim, Skin::regular }, { "[ ", col::green, Skin::medium } });
    g.setColour (col::green);  g.fillRoundedRectangle (x, 422.8f, 11.0f, 11.0f, 2.0f);
    Path t;  t.startNewSubPath (x + 2.6f, 428.4f);  t.lineTo (x + 4.8f, 430.8f);  t.lineTo (x + 8.7f, 425.6f);  g.setColour (Colour (0xff10231a));  g.strokePath (t, PathStrokeType (1.6f));
    sk.run (g, x + 15.0f, 428.5f, px, { { "GOOD MIX ]", col::green, Skin::medium }, { "  (Balanced low-end & controlled 2-4kHz)", col::dim, Skin::regular } });
    if (mix.ready) sk.text (g, "TONAL MATCH " + String (roundToInt (mix.match)) + "%", 1058, 377, 11.6f, mix.match >= 80 ? col::green : mix.match >= 60 ? col::amber : col::red, Justification::right, Skin::medium);
}

void SimulationScreen::mouseMove (const MouseEvent& e)
{
    const bool over = chip.contains (canvas (e.position));
    setMouseCursor (over ? MouseCursor::PointingHandCursor : MouseCursor::NormalCursor);
    setTooltip (over ? "Load your own impulse response (.wav) for this device" : "");
}
void SimulationScreen::mouseDown (const MouseEvent& e) { if (chip.contains (canvas (e.position)) && menu) menu (device); }

//============================================================================== Modo B: pantalla
TonalScreen::TonalScreen (Shared& s, MixModel& m) : RackItem (s), mix (m)
{
    view = onlyB;
    place ({ 272, 147, 800, 283 });
    setTitle ("Tonal balance and EQ");
}
Band TonalScreen::band (int i) const { return { ui.proc.value (id::eqHz[i]), ui.proc.value (id::eqDb[i]), ui.proc.value (id::eqQ[i]) }; }
Point<float> TonalScreen::node (int i) const { const auto b = band (i); return { xFor (b.hz), jlimit (plot().getY() + 4.0f, plot().getBottom() - 4.0f, yFor (b.db)) }; }

int TonalScreen::hit (Point<float> p, bool* mini) const
{
    if (mini != nullptr) *mini = false;
    int best = -1;  float d = 15.0f;
    for (int i = 0; i < kBands; ++i) if (const float q = node (i).getDistanceFrom (p); q < d) { d = q; best = i; }
    if (best < 0 && p.y > 389.0f && p.y < 424.0f)
        for (int i = 0; i < kBands; ++i) if (p.x > miniX (i) - 17.0f && p.x < miniX (i) + 80.0f) { best = i; if (mini != nullptr) *mini = true; }
    return best;
}

void TonalScreen::tick (float)
{
    if (! isVisible()) return;
    String k (mix.revision);
    k << over << drag << (int) ui.on (id::eqOn) << ui.index (id::tone);
    for (int i = 0; i < kBands; ++i) { const auto b = band (i); k << "|" << b.hz << b.db << b.q; }
    if (k != lastKey) { lastKey = k; repaint(); }
}

void TonalScreen::paint (Graphics& g)
{
    toCanvas (g);
    const auto& sk = ui.skin;
    const auto r = plot();
    const int target = ui.index (id::tone);
    const bool eqOn = ui.on (id::eqOn);

    sk.text (g, "TONAL BALANCE & EQ CURVE", 287, 165, 13.6f, col::text, Justification::left, Skin::medium);
    {
        const auto c = targetChip();
        g.setColour (Colour (0xff171e26));  g.fillRoundedRectangle (c, 3.0f);
        g.setColour (Colour (0xff66717c).withAlpha (0.8f));  g.drawRoundedRectangle (c, 3.0f, 0.8f);
        sk.text (g, "TARGET: " + String (targetNames[jlimit (0, 2, target)]).toUpperCase(), c.getX() + 7.0f, c.getCentreY(), 10.4f, col::soft, Justification::left, Skin::medium);
    }
    auto legend = [&] (float x, Colour c, const char* s, bool dashed)
    {
        g.setColour (c);
        if (dashed) for (int i = 0; i < 3; ++i) g.fillRect (x + 10.0f * (float) i, 163.6f, 7.0f, 1.8f); else g.fillRect (x, 163.6f, 27.0f, 1.8f);
        sk.text (g, s, x + 33.0f, 164.8f, 12.0f, c, Justification::left);
    };
    legend (802, Colour (0xffff8fb8), "EQ", false);  legend (872, col::green, "TARGET", false);  legend (968, Colour (0xffff7aa8), "YOUR MIX", true);

    // rejilla
    for (int hz : { 30, 40, 50, 60, 70, 80, 90, 100, 200, 300, 400, 500, 600, 700, 800, 900, 1000, 2000, 3000, 4000, 5000, 6000, 7000, 8000, 9000, 10000 })
    { const bool major = hz == 100 || hz == 1000 || hz == 10000; g.setColour (Colour (0xff8a97a5).withAlpha (major ? 0.26f : 0.12f)); g.fillRect (xFor ((float) hz), r.getY(), 1.0f, r.getHeight()); }
    for (int db = -12; db <= 12; db += 6) { g.setColour (Colour (0xff8a97a5).withAlpha (db == 0 ? 0.30f : 0.13f)); g.fillRect (r.getX(), yFor ((float) db), r.getWidth(), 1.0f); }
    g.setColour (Colour (0xff59636e));  g.drawRect (r.withBottom (360.0f), 1.0f);

    {
        Graphics::ScopedSaveState ss (g);
        g.reduceClipRegion (r.reduced (1.0f).toNearestInt());
        auto x = [&] (int i) { return r.getX() + r.getWidth() * (float) i / (float) (kPoints - 1); };
        auto line = [&] (auto fn) { Path p; for (int i = 0; i < kPoints; ++i) { const float y = jlimit (r.getY() - 30.0f, r.getBottom() + 30.0f, yFor (fn (i))); if (i == 0) p.startNewSubPath (x (i), y); else p.lineTo (x (i), y); } return p; };
        auto want = [&] (int i) { const float f = pointHz (i); return targetDb (target, f) + tilt (f); };

        Path zone = line ([&] (int i) { return want (i) + toleranceDb (pointHz (i)); });
        for (int i = kPoints - 1; i >= 0; --i) zone.lineTo (x (i), jlimit (r.getY() - 30.0f, r.getBottom() + 30.0f, yFor (want (i) - toleranceDb (pointHz (i)))));
        zone.closeSubPath();
        g.setGradientFill (ColourGradient (Colour (0x66b0356a), 0, r.getY(), Colour (0x4a7a2350), 0, r.getBottom(), false));  g.fillPath (zone);
        g.setColour (Colour (0xffe0598f).withAlpha (0.55f));  g.strokePath (zone, PathStrokeType (1.0f));

        g.setColour (col::green.withAlpha (0.9f));  g.strokePath (line (want), PathStrokeType (1.7f, PathStrokeType::curved));
        if (mix.ready)
        {
            Path dashed;  const float pattern[] { 5.0f, 3.5f };
            PathStrokeType (1.7f, PathStrokeType::curved).createDashedStroke (dashed, line ([&] (int i) { return want (i) + mix.dev[(size_t) i]; }), pattern, 2);
            g.setColour (Colour (0xffff7aa8));  g.fillPath (dashed);
        }
        Skin::glow (g, line ([&] (int i) { return mix.eq[(size_t) i]; }), Colour (0xffff8fb8).withMultipliedAlpha (eqOn ? 1.0f : 0.35f), 2.1f, 0.7f);
    }
    sk.text (g, "TARGET ZONE", r.getX() + 9.0f, r.getY() + 12.0f, 11.0f, Colour (0xffff9cc0), Justification::left, Skin::medium);
    if (! mix.ready) sk.text (g, "Play your mix to see its balance", r.getRight() - 10.0f, r.getY() + 12.0f, 11.0f, col::dim, Justification::right);

    // bandas
    static const std::array<std::pair<float, const char*>, 6> names {{ { 60, "SUB" }, { 200, "BASS" }, { 500, "LOW-MID" }, { 2000, "MID" }, { 7000, "HIGH-MID" }, { 20000, "AIR" } }};
    g.setColour (Colour (0xff5b2140).withAlpha (0.55f));  g.fillRect (r.getX(), 338.0f, r.getWidth(), 22.0f);
    float x0 = r.getX();
    for (const auto& [hz, name] : names)
    {
        const float x1 = xFor (hz);
        sk.text (g, name, 0.5f * (x0 + x1), 349, 12.0f, Colour (0xffe9b9cb), Justification::centred, Skin::medium);
        if (hz < 19000.0f) for (int i = 0; i < 5; ++i) { g.setColour (Colour (0xffe0598f).withAlpha (0.8f)); g.fillRect (x1, 339.0f + 4.4f * (float) i, 1.0f, 2.6f); }
        x0 = x1;
    }
    for (const auto& [hz, name] : { std::pair (20.0f, "20Hz"), std::pair (100.0f, "100Hz"), std::pair (500.0f, "500Hz"), std::pair (2000.0f, "2kHz"), std::pair (10000.0f, "10kHz"), std::pair (20000.0f, "20kHz") })
        sk.text (g, name, jlimit (r.getX() + 2.0f, r.getRight() - 3.0f, xFor (hz)), 371.5f, 11.2f, col::dim);

    // nodos
    const int focus = drag >= 0 ? drag : over;
    for (int i = 0; i < kBands; ++i)
    {
        const auto p = node (i);
        const bool f = i == focus;
        g.setColour (col::hot.withAlpha (f ? 0.35f : 0.16f));  g.fillEllipse (p.x - 13, p.y - 13, 26, 26);
        g.setColour (f ? Colour (0xffb03065) : Colour (0xff4a1c33));  g.fillEllipse (p.x - 9, p.y - 9, 18, 18);
        g.setColour (Colour (0xffff9cc0).withMultipliedAlpha (eqOn ? 1.0f : 0.5f));  g.drawEllipse (p.x - 9, p.y - 9, 18, 18, 1.5f);
        sk.text (g, String (i + 1), p.x, p.y, 12.0f, Colours::white.withAlpha (eqOn ? 1.0f : 0.6f), Justification::centred, Skin::medium);
        if (f) for (float s : { -1.0f, 1.0f }) { Path a; a.addTriangle (p.x - 4, p.y + s * 14, p.x + 4, p.y + s * 14, p.x, p.y + s * 20); g.setColour (Colour (0xffd8dce0)); g.fillPath (a); }
    }
    if (focus >= 0)
    {
        const auto b = band (focus);  const auto p = node (focus);
        const Rectangle<float> box (jlimit (r.getX() + 2.0f, r.getRight() - 94.0f, p.x - 46.0f), p.y > 235.0f ? p.y - 58.0f : p.y + 24.0f, 92, 34);
        g.setColour (Colour (0xf0222a33));  g.fillRoundedRectangle (box, 4.0f);
        g.setColour (Colour (0xff77828d));  g.drawRoundedRectangle (box, 4.0f, 1.0f);
        sk.text (g, hzText (b.hz) + ": " + dbText (b.db), box.getCentreX(), box.getY() + 11.0f, 11.6f, Colours::white);
        sk.text (g, "Q: " + String (b.q, 1), box.getCentreX(), box.getY() + 24.0f, 11.6f, col::dim);
    }

    // fila del EQ
    g.setColour (Colour (0xff3c4650));  g.fillRect (273.0f, 383.6f, 798.0f, 1.0f);
    g.setColour (Colour (0xff151b22).withAlpha (0.6f));  g.fillRect (273.0f, 384.6f, 798.0f, 44.0f);
    sk.text (g, "EQ", 287, 406, 14.0f, eqOn ? col::text : col::faint, Justification::left, Skin::medium);
    for (int i = 0; i < kBands; ++i)
    {
        const auto b = band (i);
        const float cx = miniX (i), cy = 406, sweep = 2.4f, at = b.db / 12.0f * sweep, k = eqOn ? 1.0f : 0.45f;
        g.setColour (Colour (0xff0b0f13));  g.fillEllipse (cx - 10.5f, cy - 10.5f, 21, 21);
        g.setGradientFill (ColourGradient (Colour (0xff5a636c), cx, cy - 9, Colour (0xff22282e), cx, cy + 9, false));  g.fillEllipse (cx - 8.8f, cy - 8.8f, 17.6f, 17.6f);
        Path off, on;  off.addCentredArc (cx, cy, 13, 13, 0, -sweep, sweep, true);  on.addCentredArc (cx, cy, 13, 13, 0, jmin (0.0f, at), jmax (0.0f, at), true);
        g.setColour (Colour (0xff4a3440));  g.strokePath (off, PathStrokeType (1.8f));
        g.setColour (fade (Colour (0xffff7fae), k));  if (std::abs (at) > 0.01f) g.strokePath (on, PathStrokeType (2.2f));
        g.setColour (Colours::white.withAlpha (0.9f * k));  g.drawLine (cx + 3.0f * std::sin (at), cy - 3.0f * std::cos (at), cx + 8.0f * std::sin (at), cy - 8.0f * std::cos (at), 1.5f);
        sk.text (g, String (i + 1) + ":  " + hzText (b.hz), cx + 18.0f, 399.5f, 11.0f, fade (i == focus ? Colours::white : col::text, k), Justification::left);
        sk.text (g, dbText (b.db) + "  Q " + String (b.q, 1), cx + 18.0f, 412.5f, 11.0f, fade (col::dim, k), Justification::left);
    }
    const Rectangle<float> tick (847, 399.5f, 13, 13);
    g.setColour (eqOn ? Colour (0xff20272e) : Colour (0xffff8fb8));  g.fillRoundedRectangle (tick, 2.5f);
    g.setColour (Colour (0xff7a8590));  g.drawRoundedRectangle (tick, 2.5f, 1.0f);
    if (! eqOn) { Path t; t.startNewSubPath (850, 406); t.lineTo (852.8f, 409); t.lineTo (857.2f, 402.8f); g.setColour (col::ink); g.strokePath (t, PathStrokeType (1.8f)); }
    sk.text (g, "BYPASS", 866, 406, 12.0f, eqOn ? col::dim : col::soft, Justification::left);
}

void TonalScreen::mouseMove (const MouseEvent& e)
{
    const auto p = canvas (e.position);
    const int h = hit (p);
    setMouseCursor (h >= 0 || targetChip().contains (p) || bypassBox().contains (p) ? MouseCursor::PointingHandCursor : MouseCursor::NormalCursor);
    setTooltip (h >= 0 ? "Drag: frequency and gain. Wheel: Q. Double-click: 0 dB" : targetChip().contains (p) ? "Target curve" : "");
    if (h != over) { over = h; repaint(); }
}
void TonalScreen::mouseDown (const MouseEvent& e)
{
    const auto p = canvas (e.position);
    if (bypassBox().contains (p)) { ui.toggle (id::eqOn); return; }
    if (targetChip().contains (p))
    {
        PopupMenu m;  m.addSectionHeader ("Target curve");
        for (int i = 0; i < 3; ++i) m.addItem (targetNames[i], true, ui.index (id::tone) == i, [this, i] { ui.set (id::tone, (float) i); });
        m.showMenuAsync (PopupMenu::Options().withDeletionCheck (*this));
        return;
    }
    drag = hit (p, &miniDrag);
    if (drag < 0) return;
    ui.proc.rememberForUndo();
    from = p;  startDb = band (drag).db;  startHz = band (drag).hz;
    for (auto* i : { id::eqDb[drag], id::eqHz[drag] }) ui.proc.apvts.getParameter (i)->beginChangeGesture();
}
void TonalScreen::mouseDrag (const MouseEvent& e)
{
    if (drag < 0) return;
    const auto p = canvas (e.position);
    const float fine = e.mods.isShiftDown() ? 0.25f : 1.0f;
    auto send = [&] (const char* i, float v) { auto* q = ui.proc.apvts.getParameter (i); q->setValueNotifyingHost (q->convertTo0to1 (v)); };
    send (id::eqDb[drag], jlimit (-12.0f, 12.0f, startDb + (from.y - p.y) * fine * (miniDrag ? 0.12f : 1.0f / 5.2f)));
    if (! miniDrag && ! e.mods.isCtrlDown()) send (id::eqHz[drag], jlimit (20.0f, 20000.0f, startHz * std::pow (1000.0f, (p.x - from.x) * fine / plot().getWidth())));
    repaint();
}
void TonalScreen::mouseUp (const MouseEvent&)
{
    if (drag < 0) return;
    for (auto* i : { id::eqDb[drag], id::eqHz[drag] }) ui.proc.apvts.getParameter (i)->endChangeGesture();
    drag = -1;  repaint();
}
void TonalScreen::mouseDoubleClick (const MouseEvent& e)
{
    if (const int h = hit (canvas (e.position)); h >= 0) ui.set (id::eqDb[h], 0);
}
void TonalScreen::mouseWheelMove (const MouseEvent& e, const MouseWheelDetails& w)
{
    const int h = drag >= 0 ? drag : hit (canvas (e.position));
    if (h < 0 || approximatelyEqual (w.deltaY, 0.0f)) return;
    const auto now = Time::getMillisecondCounter();
    if (now - wheelTime > 900) ui.proc.rememberForUndo();
    wheelTime = now;
    ui.proc.setFromGui (id::eqQ[h], jlimit (0.3f, 6.0f, band (h).q * std::pow (2.0f, (w.isReversed ? -w.deltaY : w.deltaY) * 1.6f)));
}

//============================================================================== Tarjetas
Cards::Cards (Shared& s, MixModel& m) : RackItem (s), mix (m) { view = onlyB; place ({ 262, 447, 822, 116 }); setTitle ("Loudness, phase, Mid/Side and tonal match"); }

void Cards::tick (float dt)
{
    if (! isVisible()) return;
    corr = approach (corr, mix.correlation, dt, 9.0f);  side = approach (side, mix.side, dt, 6.0f);  low = approach (low, mix.lowSide, dt, 6.0f);
    match = approach (match, mix.ready ? mix.match : 0.0f, dt, 5.0f);
    const auto k = String (corr, 2) + "," + String (roundToInt (side)) + "," + String (roundToInt (low)) + "," + String (roundToInt (match * 2)) + "," + String (mix.shortTerm, 1) + "," + String (mix.integrated, 1)
                 + "," + String (ui.proc.value (id::lufsTarget), 1) + (mix.ready ? "r" : "n");
    if (k != lastKey) { lastKey = k; repaint(); }
}
void Cards::paint (Graphics& g)
{
    toCanvas (g);
    static constexpr const char* names[] { "LUFS METER", "PHASE CORRELATION", "STEREO SIDE / MID-SIDE", "TONAL MATCH" };
    for (int i = 0; i < 4; ++i)
    {
        const auto r = card (i);
        g.setGradientFill (ColourGradient (Colour (0xff242c34), 0, r.getY(), Colour (0xff1c232a), 0, r.getBottom(), false));  g.fillRoundedRectangle (r, 5.0f);
        g.setColour (Colour (0xff4d5862));  g.drawRoundedRectangle (r, 5.0f, 1.1f);
        ui.skin.text (g, names[i], r.getX() + 11.0f, 464.5f, 13.4f, col::text, Justification::left, Skin::medium);
    }
    lufs (g);  phase (g);  midSide (g);  tonal (g);
}
void Cards::lufs (Graphics& g)
{
    const auto r = card (0);
    const float target = ui.proc.value (id::lufsTarget);
    auto row = [&] (const char* n, float v, float y, Colour c) { ui.skin.text (g, n, r.getX() + 11, y, 12.4f, col::dim, Justification::left); ui.skin.text (g, v > -70.0f ? String (v, 1) + " LUFS" : String ("--.- LUFS"), r.getRight() - 11, y, 13.6f, c, Justification::right, Skin::medium); };
    row ("SHORT TERM:", mix.shortTerm, 486, Colours::white);
    row ("INTEGRATED:", mix.integrated, 504, mix.integrated > target + 0.5f ? col::amber : Colours::white);
    row ("TARGET:", target, 521.5f, col::soft);
    const Rectangle<float> bar (r.getX() + 10, 535, r.getWidth() - 20, 16);
    g.setColour (Colour (0xff11161b));  g.fillRoundedRectangle (bar, 2.5f);
    g.setColour (Colour (0xff3e4852));  g.drawRoundedRectangle (bar, 2.5f, 1.0f);
    constexpr int n = 30;
    for (int i = 0; i < n; ++i)
    {
        const float db = -32.0f + 28.0f * (float) i / (float) (n - 1);
        const auto c = db < -20.0f ? Colour (0xff4f8fe0).interpolatedWith (Colour (0xff62c6e8), (db + 32.0f) / 12.0f) : db < target ? Colour (0xff52d58a) : db < target + 4.0f ? Colour (0xfff7b84a) : Colour (0xffef4b45);
        g.setColour (mix.shortTerm >= db ? c : c.interpolatedWith (Colour (0xff171c22), 0.80f));
        g.fillRect (bar.getX() + 3.0f + (bar.getWidth() - 6.0f) * (float) i / (float) n, bar.getY() + 2.6f, (bar.getWidth() - 6.0f) / (float) n - 1.6f, bar.getHeight() - 5.2f);
    }
    const float tx = bar.getX() + 3.0f + (bar.getWidth() - 6.0f) * jlimit (0.0f, 1.0f, (target + 32.0f) / 28.0f);
    g.setColour (Colours::white);  g.fillRect (tx - 0.7f, bar.getY() - 2.5f, 1.4f, bar.getHeight() + 5.0f);
}
void Cards::phase (Graphics& g)
{
    const auto r = card (1);
    const float cx = r.getCentreX(), cy = 575.0f, rad = 84.0f, sweep = 0.92f;
    auto arc = [&] (float a, float b, Colour c, float w, float rr) { Path p; p.addCentredArc (cx, cy, rr, rr, 0, a * sweep, b * sweep, true); g.setColour (c); g.strokePath (p, PathStrokeType (w)); };
    for (int i = 0; i < 24; ++i)
    {
        const float a = -1.0f + 2.0f * (float) i / 24.0f, b = a + 2.0f / 24.0f + 0.004f;
        arc (a, b, a < -0.001f ? Colour (0xffe0486c).withAlpha (0.35f + 0.6f * (1.0f + a)) : Colour (0xff4fd486).withAlpha (0.4f + 0.55f * a), 8.0f, rad);
    }
    arc (-1, 1, Colour (0xff66717c).withAlpha (0.6f), 1.0f, rad - 8.0f);
    for (float v : { -1.0f, -0.5f, 0.0f, 0.5f, 1.0f }) { const float a = v * sweep; g.setColour (Colour (0xffb9c1c9)); g.drawLine (cx + (rad - 6) * std::sin (a), cy - (rad - 6) * std::cos (a), cx + (rad + 5) * std::sin (a), cy - (rad + 5) * std::cos (a), 1.0f); }
    ui.skin.text (g, "0", cx, 480.5f, 11.0f, col::dim);  ui.skin.text (g, "-1", r.getX() + 17, 508, 11.0f, col::dim);  ui.skin.text (g, "+1", r.getRight() - 17, 508, 11.0f, col::dim);
    const float a = corr * sweep;
    g.setColour (Colours::black.withAlpha (0.5f));  g.drawLine (cx + (rad - 13) * std::sin (a) + 1, cy - (rad - 13) * std::cos (a) + 1, cx + (rad + 8) * std::sin (a) + 1, cy - (rad + 8) * std::cos (a) + 1, 3.4f);
    g.setColour (Colours::white);                   g.drawLine (cx + (rad - 13) * std::sin (a), cy - (rad - 13) * std::cos (a), cx + (rad + 8) * std::sin (a), cy - (rad + 8) * std::cos (a), 2.6f);
    const auto c = corr >= 0.4f ? col::green : corr >= 0.0f ? col::amber : col::red;
    ui.skin.text (g, (corr >= 0 ? "+" : "") + String (corr, 2) + (corr >= 0.4f ? " (SAFE)" : corr >= 0 ? " (WIDE)" : " (DANGER)"), cx, 528.5f, 13.2f, c, Justification::centred, Skin::medium);
    g.setColour (c);  g.fillEllipse (r.getX() + 11, 542.0f, 8, 8);
    ui.skin.run (g, r.getX() + 25, 546, 12.0f, { { "MONO COMPATIBLE: ", col::dim, Skin::regular }, { corr >= 0.4f ? "GOOD" : corr >= 0 ? "CHECK" : "POOR", c, Skin::medium } });
}
void Cards::midSide (Graphics& g)
{
    const auto r = card (2);
    const float x = r.getX() + 11, right = r.getRight() - 11;
    ui.skin.run (g, x, 486, 12.6f, { { "MID: ", col::dim, Skin::regular }, { String (100 - roundToInt (side)) + "%", Colour (0xffff7fae), Skin::medium } });
    const String s = String (roundToInt (side)) + "%";
    ui.skin.run (g, right - ui.skin.width ("SIDE: ", 12.6f) - ui.skin.width (s, 12.6f, Skin::medium), 486, 12.6f, { { "SIDE: ", col::dim, Skin::regular }, { s, col::green, Skin::medium } });
    const Rectangle<float> bar (x, 497.5f, right - x, 11);
    g.setColour (Colour (0xff11161b));  g.fillRoundedRectangle (bar.expanded (1.5f), 3.5f);
    const float cut = bar.getX() + bar.getWidth() * jlimit (0.0f, 1.0f, 1.0f - side / 100.0f);
    g.setGradientFill (ColourGradient (Colour (0xffff6a9e), 0, bar.getY(), Colour (0xffd93a74), 0, bar.getBottom(), false));  g.fillRoundedRectangle (bar.withRight (cut), 2.0f);
    if (side > 0.5f) { g.setGradientFill (ColourGradient (Colour (0xff62e096), 0, bar.getY(), Colour (0xff36a968), 0, bar.getBottom(), false)); g.fillRoundedRectangle (bar.withLeft (cut + 1.5f), 2.0f); }
    const auto c = side > 38 ? col::red : side < 4 ? col::amber : col::green;
    g.setColour (c);  g.fillEllipse (x, 518.5f, 8, 8);
    ui.skin.run (g, x + 14, 522.5f, 12.0f, { { "SIDE LEVEL: ", col::dim, Skin::regular }, { side > 38 ? "EXCESSIVE" : side < 4 ? "NARROW" : "BALANCED", c, Skin::medium } });
    ui.skin.text (g, side > 38 ? "(Parts may vanish in mono)" : side < 4 ? "(Almost mono)" : "(No excessive side build up)", x + 14, 535.5f, 10.4f, col::dim, Justification::left);
    const bool lows = low > 15.0f;
    if (lows) { Path t; t.addTriangle (x + 4.5f, 544, x + 9.5f, 553, x - 0.5f, 553); g.setColour (col::red); g.fillPath (t); }
    ui.skin.text (g, lows ? "CAUTION: 150Hz Side buildup (" + String (roundToInt (low)) + "%)" : String ("Low end centered"), x + 14, 549, 10.8f, lows ? Colour (0xffff7a70) : col::faint, Justification::left);
}
void Cards::tonal (Graphics& g)
{
    const auto r = card (3);
    const float cx = r.getX() + 46, cy = 515, rad = 29, sweep = 2.35f, at = -sweep + 2 * sweep * match / 100.0f;
    auto arc = [&] (float a, float b, Colour c, float w, float rr) { Path p; p.addCentredArc (cx, cy, rr, rr, 0, a, b, true); g.setColour (c); g.strokePath (p, PathStrokeType (w)); };
    g.setColour (Colour (0xff14191f));  g.fillEllipse (cx - 35, cy - 35, 70, 70);
    g.setColour (Colour (0xff4d5862));  g.drawEllipse (cx - 35, cy - 35, 70, 70, 1.2f);
    arc (-sweep, sweep, Colour (0xff33232d), 7.0f, rad);
    const float g0 = -sweep + 2 * sweep * 0.8f;
    if (match > 1) arc (-sweep, jmin (at, g0), Colour (0xffff5f98), 7.0f, rad);
    if (at > g0) arc (g0 + 0.04f, at, col::green, 7.0f, rad);
    for (float q : { 20.0f, 14.0f }) arc (-sweep, sweep, Colour (0xff6b3a50).withAlpha (0.6f), 0.9f, q);
    g.setColour (Colour (0xffffb3cd));  g.drawLine (cx, cy, cx + 24 * std::sin (at), cy - 24 * std::cos (at), 2.6f);  g.fillEllipse (cx - 3, cy - 3, 6, 6);

    const float x = r.getX() + 92;
    const auto c = ! mix.ready ? Colour (0xff8d97a2) : match >= 80 ? col::green : match >= 60 ? col::amber : col::red;
    ui.skin.text (g, mix.ready ? String (roundToInt (match)) + "%" : String ("--"), x, 495, 25.0f, col::pink, Justification::left, Skin::bold);
    ui.skin.text (g, "MATCH", x, 517, 12.8f, col::pink, Justification::left, Skin::medium);
    ui.skin.run (g, x, 535, 12.0f, { { "STATUS: ", col::dim, Skin::regular }, { ! mix.ready ? "LISTENING" : match >= 80 ? "GOOD" : match >= 60 ? "FAIR" : "OFF TARGET", c, Skin::medium } });
    String hint = "(Play your mix)";
    if (mix.ready)
    {
        static const std::array<std::tuple<const char*, float, float>, 6> parts {{ { "sub", 30.f, 60.f }, { "bass", 60.f, 200.f }, { "low-mid", 200.f, 500.f }, { "mid", 500.f, 2000.f }, { "high-mid", 2000.f, 7000.f }, { "air", 7000.f, 14000.f } }};
        float worst = 0; const char* name = "";
        for (const auto& [n, lo, hi] : parts) if (const float v = bandMean (mix.dev, lo, hi); std::abs (v) > std::abs (worst)) { worst = v; name = n; }
        hint = std::abs (worst) < 1.0f ? String ("(No changes needed)") : "(" + String (std::abs (worst) < 2.5f ? "Small " : "") + name + (worst > 0 ? " cut" : " lift") + (std::abs (worst) < 2.5f ? ")" : " needed)");
    }
    ui.skin.text (g, hint, x, 549, 10.4f, col::dim, Justification::left);
}
void Cards::mouseMove (const MouseEvent& e)
{
    const auto p = canvas (e.position);
    const bool target = card (0).contains (p) && p.y > 513, integrated = card (0).contains (p) && p.y > 495 && p.y <= 513;
    setMouseCursor (target || integrated ? MouseCursor::PointingHandCursor : MouseCursor::NormalCursor);
    setTooltip (target ? "Loudness target" : integrated ? "Click to restart the integrated measurement" : "");
}
void Cards::mouseDown (const MouseEvent& e)
{
    const auto p = canvas (e.position);
    if (! card (0).contains (p) || p.y <= 495) return;
    if (p.y <= 513) { ui.proc.engine.analyzer.resetIntegrated(); return; }
    PopupMenu m;  m.addSectionHeader ("Loudness target");
    for (const auto& [v, n] : { std::pair (-23.0f, "-23  Broadcast"), std::pair (-16.0f, "-16  Podcast / Apple Music"), std::pair (-14.0f, "-14  Spotify / YouTube"), std::pair (-11.0f, "-11  Loud streaming master"), std::pair (-9.0f, "-9  Loud urban master"), std::pair (-7.0f, "-7  Club") })
        m.addItem (n, true, std::abs (ui.proc.value (id::lufsTarget) - v) < 0.1f, [this, v2 = v] { ui.set (id::lufsTarget, v2); });
    m.showMenuAsync (PopupMenu::Options().withDeletionCheck (*this));
}
} // namespace street
