#include "PluginProcessor.h"
#include "PluginEditor.h"

using namespace juce;
namespace id = street::id;
namespace
{
enum Index { iMode, iDevice, iSim, iDrive, iNoise, iNoiseType, iNoiseMute, iWidth, iMono, iAuto, iWet, iEqOn, iLufs, iTone, iGuard, iBypass, iEq };
const std::vector<const char*>& ids()
{
    static const std::vector<const char*> v = []
    {
        std::vector<const char*> r { id::mode, id::device, id::sim, id::drive, id::noise, id::noiseType, id::noiseMute, id::width, id::mono, id::autoGain,
                                     id::wet, id::eqOn, id::lufsTarget, id::tone, id::guard, id::bypass };
        for (int i = 0; i < street::kBands; ++i) { r.push_back (id::eqHz[i]); r.push_back (id::eqDb[i]); r.push_back (id::eqQ[i]); }
        return r;
    }();
    return v;
}
// Lo que un preset no toca: la vista, el bypass y la protección de exportación.
bool isPresetParam (const char* i) { return i != id::bypass && i != id::mode && i != id::guard; }

constexpr float eqDefaultHz[] { 45.0f, 220.0f, 1000.0f, 3500.0f, 8500.0f }, eqDefaultQ[] { 0.7f, 1.0f, 1.0f, 1.2f, 0.7f };

AudioProcessorValueTreeState::ParameterLayout createLayout()
{
    using P = AudioParameterFloat;  using R = NormalisableRange<float>;
    auto dbText  = [] (float v, int) { if (std::abs (v) < 0.05f) v = 0.0f; return (v > 0 ? "+" : "") + String (v, 1); };
    auto intText = [] (float v, int) { return String (roundToInt (v)); };
    auto hzText  = [] (float v, int) { return v >= 1000.0f ? String (v / 1000.0f, v >= 9995.0f ? 1 : 2) + "k" : String (roundToInt (v)); };
    auto qText   = [] (float v, int) { return String (v, 1); };
    auto parse   = [] (const String& s) { const bool k = s.containsAnyOf ("kK"); return s.replaceCharacter (',', '.').retainCharacters ("0123456789.-").getFloatValue() * (k ? 1000.0f : 1.0f); };
    auto attr = [parse] (const char* label, auto toText)
    { return AudioParameterFloatAttributes().withLabel (label).withStringFromValueFunction (toText).withValueFromStringFunction (parse); };
    auto pid = [] (const char* s) { return ParameterID { s, 1 }; };

    AudioProcessorValueTreeState::ParameterLayout l;
    auto flag   = [&] (const char* i, const char* n, bool d) { l.add (std::make_unique<AudioParameterBool> (pid (i), n, d)); };
    auto choice = [&] (const char* i, const char* n, StringArray v, int d) { l.add (std::make_unique<AudioParameterChoice> (pid (i), n, v, d)); };

    choice (id::mode, "View (A Simulation / B Analysis)", { "A", "B" }, 0);
    StringArray devices;  for (int i = 0; i < street::kDevices; ++i) devices.add (street::deviceName (i));
    choice (id::device, "Device", devices, street::car);
    flag (id::sim, "Simulation", true);
    l.add (std::make_unique<P> (pid (id::drive), "Drive / Input", R (-18, 18, 0.1f), 0.0f, attr ("dB", dbText)));
    l.add (std::make_unique<P> (pid (id::noise), "Ambient Noise", R (0, 100, 0.1f), 0.0f, attr ("%", intText)));
    choice (id::noiseType, "Noise Type", { "Traffic", "Room", "Chat" }, 0);
    flag (id::noiseMute, "Noise Mute", false);
    l.add (std::make_unique<P> (pid (id::width), "Stereo Width", R (0, 200, 0.1f), 100.0f, attr ("%", intText)));
    flag (id::mono, "Mono", false);
    flag (id::autoGain, "Auto-Gain", true);
    l.add (std::make_unique<P> (pid (id::wet), "Wet/Dry", R (0, 100, 0.1f), 100.0f, attr ("%", intText)));
    flag (id::eqOn, "EQ On", true);
    l.add (std::make_unique<P> (pid (id::lufsTarget), "LUFS Target", R (-24, -6, 0.5f), -14.0f, attr ("LUFS", dbText)));
    choice (id::tone, "Tonal Target", { street::targetNames[0], street::targetNames[1], street::targetNames[2] }, 0);
    flag (id::guard, "Export Guard", true);
    flag (id::bypass, "Bypass", false);
    for (int i = 0; i < street::kBands; ++i)
    {
        const String n = "EQ " + String (i + 1) + " ";
        R hz (20, 20000, 0.1f);  hz.setSkewForCentre (640);
        R q (0.3f, 6.0f, 0.01f); q.setSkewForCentre (1.2f);
        l.add (std::make_unique<P> (pid (id::eqHz[i]), n + "Freq", hz, eqDefaultHz[i], attr ("Hz", hzText)));
        l.add (std::make_unique<P> (pid (id::eqDb[i]), n + "Gain", R (-12, 12, 0.1f), 0.0f, attr ("dB", dbText)));
        l.add (std::make_unique<P> (pid (id::eqQ[i]),  n + "Q", q, eqDefaultQ[i], attr ("", qText)));
    }
    return l;
}
} // namespace

StreetCheckProcessor::StreetCheckProcessor()
    : AudioProcessor (BusesProperties().withInput ("Input", AudioChannelSet::stereo(), true)
                                       .withOutput ("Output", AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "STREETCHECK", createLayout())
{
    for (auto* i : ids()) raw.push_back (apvts.getRawParameterValue (i));
    startTimerHz (30);
}
StreetCheckProcessor::~StreetCheckProcessor() { stopTimer(); }

street::Settings StreetCheckProcessor::readSettings() const noexcept
{
    auto v = [this] (int i) { return raw[(size_t) i]->load (std::memory_order_relaxed); };
    auto on = [&v] (int i) { return v (i) > 0.5f; };
    street::Settings s;
    s.modeB = on (iMode);  s.device = roundToInt (v (iDevice));  s.simulation = on (iSim);  s.driveDb = v (iDrive);
    s.noise = v (iNoise);  s.noiseType = roundToInt (v (iNoiseType));  s.noiseMute = on (iNoiseMute);
    s.width = v (iWidth);  s.mono = on (iMono);  s.autoGain = on (iAuto);  s.wet = v (iWet);
    s.eqOn = on (iEqOn);   s.exportGuard = on (iGuard);  s.bypass = on (iBypass);
    for (int i = 0; i < street::kBands; ++i) s.eq[(size_t) i] = { v (iEq + 3 * i), v (iEq + 3 * i + 1), v (iEq + 3 * i + 2) };
    return s;
}

bool StreetCheckProcessor::isBusesLayoutSupported (const BusesLayout& l) const
{
    const auto& out = l.getMainOutputChannelSet();
    return (out == AudioChannelSet::mono() || out == AudioChannelSet::stereo()) && out == l.getMainInputChannelSet();
}

void StreetCheckProcessor::prepareToPlay (double rate, int block)
{
    loadMeasurer.reset (rate, block);
    updateImpulse (true);                       // la IR queda lista antes del primer bloque
    engine.prepare (rate, block, getTotalNumOutputChannels(), readSettings());
    setLatencySamples (0);
}

void StreetCheckProcessor::updateImpulse (bool force)
{
    const double rate = getSampleRate();
    if (rate <= 0) return;
    const ScopedLock sl (impulseLock);
    const int d = roundToInt (value (id::device));
    if (! force && d == loadedDevice && approximatelyEqual (rate, loadedRate)) return;
    const auto& user = userImpulses[(size_t) d];
    const auto ir = user != nullptr ? street::resample (user, rate) : bank->get (d, rate);
    engine.setImpulse (d, ir, user != nullptr);
    for (size_t i = 0; i < shownResponse.size(); ++i) shownResponse[i].store (ir->response[i], std::memory_order_relaxed);
    loadedDevice = d;  loadedRate = rate;
}

void StreetCheckProcessor::timerCallback() { updateImpulse (false); }

void StreetCheckProcessor::run (AudioBuffer<float>& b, bool forceBypass) noexcept
{
    ScopedNoDenormals noDenormals;
    AudioProcessLoadMeasurer::ScopedTimer timer (loadMeasurer, b.getNumSamples());
    if (b.getNumChannels() == 0 || b.getNumSamples() == 0) return;
    auto s = readSettings();
    s.bypass = s.bypass || forceBypass;
    s.offline = isNonRealtime();
    engine.process (b, s);
}
void StreetCheckProcessor::processBlock (AudioBuffer<float>& b, MidiBuffer&)         { run (b, false); }
void StreetCheckProcessor::processBlockBypassed (AudioBuffer<float>& b, MidiBuffer&) { run (b, true); }

//==============================================================================
void StreetCheckProcessor::getStateInformation (MemoryBlock& dest)
{
    auto state = apvts.copyState();
    state.setProperty ("presetName", presetName, nullptr);
    state.setProperty ("uiScale", uiScale, nullptr);
    for (int i = 0; i < street::kDevices; ++i)
        if (userFiles[(size_t) i] != File()) state.setProperty ("ir" + String (i), userFiles[(size_t) i].getFullPathName(), nullptr);
    if (auto xml = state.createXml()) copyXmlToBinary (*xml, dest);
}

void StreetCheckProcessor::setStateInformation (const void* data, int size)
{
    if (auto xml = getXmlFromBinary (data, size); xml != nullptr && xml->hasTagName (apvts.state.getType()))
    {
        auto state = ValueTree::fromXml (*xml);
        presetName = state.getProperty ("presetName", "Default Checker").toString();
        uiScale    = jlimit (0.4f, 2.0f, (float) state.getProperty ("uiScale", 0.9f));
        {
            const ScopedLock sl (impulseLock);
            for (int i = 0; i < street::kDevices; ++i)
            {
                const String path = state.getProperty ("ir" + String (i)).toString();
                userFiles[(size_t) i] = File();  userImpulses[(size_t) i] = nullptr;
                if (File::isAbsolutePath (path))
                    if (auto ir = street::loadImpulse (File (path))) { userFiles[(size_t) i] = File (path); userImpulses[(size_t) i] = ir; }
            }
        }
        apvts.replaceState (state);
        updateImpulse (true);
    }
}

//==============================================================================
bool StreetCheckProcessor::loadUserImpulse (int device, const File& f)
{
    auto ir = street::loadImpulse (f);
    if (ir == nullptr) return false;
    { const ScopedLock sl (impulseLock);  userFiles[(size_t) device] = f;  userImpulses[(size_t) device] = ir; }
    updateImpulse (true);
    return true;
}
void StreetCheckProcessor::clearUserImpulse (int device)
{
    { const ScopedLock sl (impulseLock);  userFiles[(size_t) device] = File();  userImpulses[(size_t) device] = nullptr; }
    updateImpulse (true);
}

bool StreetCheckProcessor::matchToTarget()
{
    if (! engine.analyzer.ready()) return false;
    street::Curve mix;
    for (size_t i = 0; i < mix.size(); ++i) mix[i] = engine.analyzer.spectrum[i].load (std::memory_order_relaxed);
    const auto g = street::matchGains (mix, roundToInt (value (id::tone)), readSettings().eq, getSampleRate() > 0 ? getSampleRate() : 48000.0);
    rememberForUndo();
    for (int i = 0; i < street::kBands; ++i) setFromGui (id::eqDb[i], g[(size_t) i]);
    setFromGui (id::eqOn, 1);
    return true;
}
void StreetCheckProcessor::flattenEq()
{
    rememberForUndo();
    for (int i = 0; i < street::kBands; ++i) { setFromGui (id::eqDb[i], 0); setFromGui (id::eqHz[i], eqDefaultHz[i]); setFromGui (id::eqQ[i], eqDefaultQ[i]); }
}

//==============================================================================
void StreetCheckProcessor::setFromGui (const char* paramId, float plain)
{
    if (auto* p = apvts.getParameter (paramId))
    {
        const float n = p->convertTo0to1 (plain);
        if (approximatelyEqual (n, p->getValue())) return;
        p->beginChangeGesture();
        p->setValueNotifyingHost (n);
        p->endChangeGesture();
    }
}

StreetCheckProcessor::Snapshot StreetCheckProcessor::takeSnapshot() const
{
    Snapshot s { {}, presetName };
    for (auto* i : ids()) s.values.push_back (value (i));
    return s;
}
void StreetCheckProcessor::restore (const Snapshot& s)
{
    for (size_t i = 0; i < s.values.size(); ++i) setFromGui (ids()[i], s.values[i]);
    presetName = s.name;
}
void StreetCheckProcessor::rememberForUndo()
{
    auto s = takeSnapshot();
    redoStack.clear();
    if (! undoStack.empty() && undoStack.back().values == s.values) return;
    undoStack.push_back (std::move (s));
    if (undoStack.size() > 100) undoStack.erase (undoStack.begin());
}
void StreetCheckProcessor::undo()
{
    const auto now = takeSnapshot();
    while (! undoStack.empty() && undoStack.back().values == now.values) undoStack.pop_back();   // gestos sin cambio
    if (undoStack.empty()) return;
    redoStack.push_back (now);
    const auto s = undoStack.back(); undoStack.pop_back();
    restore (s);
}
void StreetCheckProcessor::redo()
{
    if (redoStack.empty()) return;
    undoStack.push_back (takeSnapshot());
    const auto s = redoStack.back(); redoStack.pop_back();
    restore (s);
}

void StreetCheckProcessor::applyFactoryPreset (int index)
{
    const auto& all = street::factoryPresets();
    if (! isPositiveAndBelow (index, (int) all.size())) return;
    rememberForUndo();
    const auto& p = all[(size_t) index];
    setFromGui (id::device, (float) p.device);  setFromGui (id::sim, 1);  setFromGui (id::drive, p.drive);
    setFromGui (id::noise, p.noise);  setFromGui (id::noiseType, (float) p.noiseType);  setFromGui (id::noiseMute, 0);
    setFromGui (id::mono, p.mono ? 1.0f : 0.0f);  setFromGui (id::autoGain, p.autoGain ? 1.0f : 0.0f);
    setFromGui (id::width, 100);  setFromGui (id::wet, 100);
    presetName = p.name;
}

bool StreetCheckProcessor::saveUserPreset (const File& f)
{
    XmlElement xml ("STREETPRESET");
    for (auto* i : ids())
        if (isPresetParam (i)) xml.setAttribute (i, (double) value (i));
    if (! f.getParentDirectory().createDirectory() || ! xml.writeTo (f)) return false;
    presetName = f.getFileNameWithoutExtension();
    return true;
}
bool StreetCheckProcessor::loadUserPreset (const File& f)
{
    auto xml = parseXML (f);
    if (xml == nullptr || ! xml->hasTagName ("STREETPRESET")) return false;
    rememberForUndo();
    for (auto* i : ids())
        if (isPresetParam (i) && xml->hasAttribute (i)) setFromGui (i, (float) xml->getDoubleAttribute (i));
    presetName = f.getFileNameWithoutExtension();
    return true;
}

AudioProcessorEditor* StreetCheckProcessor::createEditor()   { return new StreetCheckEditor (*this); }
AudioProcessor* JUCE_CALLTYPE createPluginFilter()            { return new StreetCheckProcessor(); }
