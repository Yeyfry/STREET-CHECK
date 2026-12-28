#include "PluginEditor.h"

using namespace juce;
namespace id = street::id;
namespace col = street::col;
using street::Knob;  using street::Skin;

StreetCheckEditor::Look::Look()
{
    setColour (PopupMenu::backgroundColourId,            Colour (0xff1a2027));
    setColour (PopupMenu::textColourId,                  col::text);
    setColour (PopupMenu::headerTextColourId,            col::faint);
    setColour (PopupMenu::highlightedBackgroundColourId, Colour (0xffc23a72));
    setColour (PopupMenu::highlightedTextColourId,       Colours::white);
    setColour (TooltipWindow::backgroundColourId,        Colour (0xff1a2027));
    setColour (TooltipWindow::textColourId,              col::text);
    setColour (TooltipWindow::outlineColourId,           col::edge);
}

//==============================================================================
StreetCheckEditor::Backdrop::Backdrop (street::Shared& s) : RackItem (s)
{
    setBounds (0, 0, Skin::W, Skin::H);
    setOpaque (true);
    setBufferedToImage (true);
    setInterceptsMouseClicks (false, false);
}
void StreetCheckEditor::Backdrop::tick (float)
{
    const int k = ui.mode() * 10 + ui.index (id::noiseType);
    if (lastKey != k) { lastKey = k; repaint(); }
}
void StreetCheckEditor::Backdrop::paint (Graphics& g)
{
    ui.skin.prepare (g.getInternalContext().getPhysicalPixelScaleFactor());
    g.setImageResamplingQuality (Graphics::highResamplingQuality);
    g.drawImage (ui.skin.background (ui.mode()), getLocalBounds().toFloat());

    toCanvas (g);
    const auto& sk = ui.skin;
    {   // logotipo con resplandor
        GlyphArrangement ga;  ga.addLineOfText (sk.font (24.6f, Skin::bold), "STREET CHECK", 191, 93.6f);
        Path p;  ga.createPath (p);
        for (float w : { 9.0f, 6.0f, 3.0f }) { g.setColour (col::hot.withAlpha (0.075f)); g.strokePath (p, PathStrokeType (w, PathStrokeType::curved, PathStrokeType::rounded)); }
        g.setGradientFill (ColourGradient (Colour (0xffffb3cc), 0, 76, Colour (0xffff7fab), 0, 95, false));  g.fillPath (p);
    }
    sk.text (g, "THE HEADQUARTERS", 191.5f, 105.5f, 12.0f, Colour (0xffb9bec5), Justification::left);

    const float k = ui.mode() == 1 ? 0.5f : 1.0f;                       // el ruido solo suena en el modo A
    const int type = ui.index (id::noiseType);
    float x = 576;
    const char* names[] { "Traffic", "Room", "Chat" };
    for (int i = 0; i < 3; ++i)
    {
        sk.text (g, names[i], x, 650.5f, 12.0f, (i == type ? Colour (0xffff9cbf) : col::dim).withMultipliedAlpha (k), Justification::left, i == type ? Skin::medium : Skin::regular);
        x += sk.width (names[i], 12.0f, i == type ? Skin::medium : Skin::regular) + 5.0f;
        if (i < 2) { sk.text (g, "/", x, 650.5f, 12.0f, col::faint, Justification::left); x += 9.0f; }
    }
    sk.text (g, "AUTO-GAIN", 965, 660, 12.6f, col::text, Justification::centred, Skin::medium);
    g.setColour (Colour (0xff68727c));  g.fillRect (999.0f, 629.5f, 17.0f, 1.2f);
}

//==============================================================================
street::Button& StreetCheckEditor::button (Rectangle<float> r, std::function<String()> label, std::function<bool()> lit, std::function<void()> click,
                                           const String& tip, float px, Colour tint)
{
    auto& b = add<street::Button> (r, std::move (label), std::move (lit), std::move (click), px, tint);
    b.setTooltip (tip);
    return b;
}
static std::function<String()> txt (const char* s) { return [s] { return String (s); }; }

void StreetCheckEditor::buildHeader()
{
    auto& s = shared;
    add<street::SafetyBanner>();
    add<street::PresetBox>().addExtras = [this] (PopupMenu& m) { extras (m); };
    button ({ 879, 78, 30, 27 }, txt ("A"), [&s] { return s.mode() == 0; }, [&s] { if (s.mode() != 0) s.set (id::mode, 0); }, "Mode A: device simulation", 14.0f);
    button ({ 911, 78, 30, 27 }, txt ("B"), [&s] { return s.mode() == 1; }, [&s] { if (s.mode() != 1) s.set (id::mode, 1); }, "Mode B: tonal balance, LUFS, phase, Mid/Side and EQ", 14.0f);
    button ({ 957, 78, 108, 27 }, txt ("BYPASS SIM"), [&s] { return ! s.on (id::sim); }, [&s] { s.toggle (id::sim); }, "Bypasses only the device emulation and the ambient noise", 13.0f, Colour (0xffffb547));
    button ({ 1080, 78, 72, 27 }, txt ("BYPASS"), [&s] { return s.on (id::bypass); }, [&s] { s.toggle (id::bypass); }, "Bypasses the whole plugin", 13.0f);
}

void StreetCheckEditor::buildCentre()
{
    add<street::LevelMeter> (true);
    add<street::LevelMeter> (false);
    add<street::SimulationScreen> (mix).menu = [this] (int d) { impulseMenu (d); };
    for (int d = 0; d < street::kDevices; ++d)
    {
        auto& b = add<street::DeviceButton> (d);
        b.menu = [this] (int device) { impulseMenu (device); };
        b.setTooltip ("Right-click: load your own impulse response");
    }
    add<street::TonalScreen> (mix);
    auto& s = shared;
    auto& m = button ({ 934, 395, 122, 22 }, txt ("MATCH TO TARGET"), [this] { return mix.ready; },
                      [this] { proc.matchToTarget(); }, "Sets the 5 bands to move your mix toward the target, 6 dB maximum", 11.8f);
    m.view = street::RackItem::onlyB;
    juce::ignoreUnused (s);
    add<street::Cards> (mix);
}

void StreetCheckEditor::buildBottom()
{
    auto& s = shared;
    add<Knob> (Knob::Spec { id::drive, "DRIVE / INPUT", "-18dB", "+18dB", 312.6f, 631, 37.4f, 363.5f, 604.5f, 684.5f, false, true, false }).setTooltip ("Level into the device. With AUTO-GAIN you hear the distortion, not the volume");
    add<Knob> (Knob::Spec { id::noise, "AMBIENT NOISE", "0%", "100%", 524, 631, 37.4f, 576, 604.5f, 684.5f, false, false, true }).setTooltip ("Ambient noise level");
    add<Knob> (Knob::Spec { id::width, "STEREO WIDTH", "Mono", "Wide", 767, 631, 37.4f, 818.5f, 604.5f, 684.5f, false, true, false }).setTooltip ("100% leaves the stereo image untouched");
    add<Knob> (Knob::Spec { id::wet, "WET/DRY", "", "", 1046.6f, 629, 16.4f, 1046.6f, 660, 660, true, false, false }).setTooltip ("Blend with the untouched input");
    const char* tipsText[] { "Traffic: road rumble, tyres and passing cars", "Room: air conditioning and hum", "Chat: people talking" };
    auto inB = [&s] { return s.mode() == 1; };
    for (int i = 0; i < 3; ++i)
        button ({ 577.5f + 39.0f * (float) i, 621.5f, 27, 16.5f }, txt (tipsText[i]), [&s, i] { return s.index (id::noiseType) == i; }, [&s, i] { s.set (id::noiseType, (float) i); }, tipsText[i], 0).dimmed = inB;
    button ({ 589.5f, 666, 94, 18 }, [&s] { return String (s.on (id::noiseMute) ? "NOISE MUTED" : "MUTE NOISE"); }, [&s] { return s.on (id::noiseMute); }, [&s] { s.toggle (id::noiseMute); }, "Mutes the ambient noise and keeps the knob where it is", 11.0f, Colour (0xffffb547)).dimmed = inB;
    button ({ 823.5f, 620.5f, 52, 20 }, txt ("MONO"), [&s] { return s.on (id::mono); }, [&s] { s.toggle (id::mono); }, "Sums to mono to find what disappears", 12.4f);
    add<street::Slide> (id::autoGain, Rectangle<float> (940, 618.5f, 50, 23)).setTooltip ("On: every device plays at the same loudness. Off: each device keeps its real level");
}

//==============================================================================
void StreetCheckEditor::savePreset()
{
    const auto dir = street::UserPresets::folder();
    dir.createDirectory();
    chooser = std::make_unique<FileChooser> ("Save preset", dir.getChildFile (String ("My preset") + street::UserPresets::extension), String ("*") + street::UserPresets::extension);
    chooser->launchAsync (FileBrowserComponent::saveMode | FileBrowserComponent::canSelectFiles | FileBrowserComponent::warnAboutOverwriting,
                          [safe = SafePointer<StreetCheckEditor> (this)] (const FileChooser& fc)
    { if (safe != nullptr && fc.getResult() != File()) safe->proc.saveUserPreset (fc.getResult().withFileExtension (street::UserPresets::extension)); });
}
void StreetCheckEditor::openPreset()
{
    chooser = std::make_unique<FileChooser> ("Load preset", street::UserPresets::folder(), String ("*") + street::UserPresets::extension);
    chooser->launchAsync (FileBrowserComponent::openMode | FileBrowserComponent::canSelectFiles, [safe = SafePointer<StreetCheckEditor> (this)] (const FileChooser& fc)
    { if (safe != nullptr && fc.getResult().existsAsFile()) safe->proc.loadUserPreset (fc.getResult()); });
}

void StreetCheckEditor::extras (PopupMenu& m)
{
    m.addItem ("Save preset...", [this] { savePreset(); });
    m.addItem ("Load preset...", [this] { openPreset(); });
    m.addItem ("Show presets folder", [] { street::UserPresets::folder().createDirectory(); street::UserPresets::folder().revealToUser(); });
    m.addSeparator();
    m.addItem ("Undo", proc.canUndo(), false, [this] { proc.undo(); });
    m.addItem ("Redo", proc.canRedo(), false, [this] { proc.redo(); });
    m.addItem ("Flatten EQ", [this] { proc.flattenEq(); });
    m.addItem ("Export Guard (offline export)", true, shared.on (id::guard), [this] { shared.toggle (id::guard); });
    PopupMenu size;
    for (int pc : { 60, 70, 80, 90, 100, 115, 130, 150 })
        size.addItem (String (pc) + " %", true, std::abs (proc.uiScale * 100.0f - (float) pc) < 1.0f,
                      [this, pc] { setSize (roundToInt ((float) Skin::W * (float) pc * 0.01f), roundToInt ((float) Skin::H * (float) pc * 0.01f)); });
    m.addSubMenu ("Window size", size);
    m.addItem ("STREET CHECK " JucePlugin_VersionString + String ("   CPU ") + String (proc.cpuLoad(), 1) + "%", false, false, nullptr);
}

void StreetCheckEditor::impulseMenu (int d)
{
    PopupMenu m;
    m.addSectionHeader (String (street::deviceName (d)) + " response");
    const auto user = proc.userImpulseName (d);
    m.addItem ("Factory profile", true, user.isEmpty(), [this, d] { proc.clearUserImpulse (d); });
    if (user.isNotEmpty()) m.addItem (user, true, true, [] {});
    m.addItem ("Load impulse response (.wav)...", [this, d] { chooseImpulse (d); });
    m.showMenuAsync (PopupMenu::Options().withDeletionCheck (*this));
}
void StreetCheckEditor::chooseImpulse (int d)
{
    chooser = std::make_unique<FileChooser> ("Load impulse response", File::getSpecialLocation (File::userHomeDirectory), "*.wav;*.aif;*.aiff;*.flac");
    chooser->launchAsync (FileBrowserComponent::openMode | FileBrowserComponent::canSelectFiles, [safe = SafePointer<StreetCheckEditor> (this), d] (const FileChooser& fc)
    {
        if (safe == nullptr || ! fc.getResult().existsAsFile()) return;
        if (! safe->proc.loadUserImpulse (d, fc.getResult()))
            AlertWindow::showMessageBoxAsync (MessageBoxIconType::WarningIcon, "STREET CHECK", "That file could not be read as an impulse response.");
    });
}
bool StreetCheckEditor::isInterestedInFileDrag (const StringArray& f) { return f.size() == 1 && File (f[0]).hasFileExtension ("wav;aif;aiff;flac"); }
void StreetCheckEditor::filesDropped (const StringArray& f, int, int) { proc.loadUserImpulse (shared.device(), File (f[0])); }

//==============================================================================
StreetCheckEditor::StreetCheckEditor (StreetCheckProcessor& p)
    : AudioProcessorEditor (p), proc (p),
      vblank (this, [this] (double now)
      {
          const float dt = lastTime > 0.0 ? (float) jlimit (0.001, 0.05, now - lastTime) : 0.016f;
          lastTime = now;
          advance (dt);
      })
{
    setLookAndFeel (&look);
    setOpaque (true);
    addAndMakeVisible (panel);
    panel.setInterceptsMouseClicks (false, true);
    panel.setSize (Skin::W, Skin::H);

    add<Backdrop>();
    buildCentre();
    buildHeader();
    buildBottom();

    const float scale = proc.uiScale;
    setResizable (true, true);
    setResizeLimits (Skin::W / 2, Skin::H / 2, Skin::W * 2, Skin::H * 2);
    getConstrainer()->setFixedAspectRatio ((double) Skin::W / (double) Skin::H);
    setSize (roundToInt ((float) Skin::W * scale), roundToInt ((float) Skin::H * scale));
    proc.engine.analyzer.open();
    advance (0.016f);
}
StreetCheckEditor::~StreetCheckEditor()
{
    proc.engine.analyzer.close();                        // sin ventana no hay análisis ni medidores
    setLookAndFeel (nullptr);
}

void StreetCheckEditor::resized()
{
    const float s = (float) getWidth() / (float) Skin::W;
    proc.uiScale = s;
    panel.setTransform (AffineTransform::scale (s));
}

void StreetCheckEditor::advance (float dt)
{
    proc.engine.analyzer.setDetailed (shared.mode() == 1);
    mix.tick (shared, dt);
    for (auto& i : items)
    {
        if (i->view != street::RackItem::both) i->setVisible (i->active());
        i->tick (dt);
    }
}
