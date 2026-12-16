#include "PluginProcessor.h"
#include "PluginEditor.h"

namespace
{
    using Range = juce::NormalisableRange<float>;

    Range skewed (float lo, float hi, float centre)
    {
        Range r (lo, hi); r.setSkewForCentre (centre); return r;
    }

    struct Preset { const char* name; std::vector<std::pair<const char*, float>> values; };

    const std::vector<Preset>& presets()
    {
        static const std::vector<Preset> list = {
            { "Init Beam", {} },
            { "Space Drone", { { "decay", 30 }, { "damp", 20 }, { "hardness", 0.2f }, { "sympathy", 0.85f }, { "detune", 14 },
                               { "verbSize", 0.95f }, { "verbDecay", 18 }, { "verbMix", 0.5f }, { "sub", 0.35f } } },
            { "Metal Rod Strike", { { "hardness", 0.9f }, { "body", 0.6f }, { "bodyDecay", 2.5f }, { "bright", 0.65f },
                                    { "stiff", 0.55f }, { "drive", 0.35f } } },
            { "The Dive", { { "slide", 12 }, { "slideTime", 1.4f }, { "hardness", 0.8f }, { "body", 0.5f }, { "drive", 0.4f },
                            { "verbMix", 0.4f }, { "verbDecay", 10 } } },
            { "Rub & Scrape", { { "scrape", 0.45f }, { "hardness", 0.25f }, { "bright", 0.6f }, { "sympathy", 0.7f } } },
            { "Growl", { { "drive", 0.75f }, { "sub", 0.65f }, { "tone", 2500 }, { "hardness", 0.6f }, { "verbMix", 0.4f },
                         { "verbDecay", 12 } } },
            { "Fifths Choir", { { "tuning", 2 }, { "sympathy", 0.9f }, { "detune", 10 }, { "hardness", 0.3f }, { "decay", 22 },
                                { "verbMix", 0.45f } } },
        };
        return list;
    }
}

juce::AudioProcessorValueTreeState::ParameterLayout LongwireProcessor::createLayout()
{
    using P = juce::AudioParameterFloat;
    std::vector<std::unique_ptr<juce::RangedAudioParameter>> v;
    auto f = [&] (const char* id, const char* name, Range r, float def, const char* label = "")
    {
        v.push_back (std::make_unique<P> (juce::ParameterID { id, 1 }, name, r, def, juce::AudioParameterFloatAttributes().withLabel (label)));
    };
    f ("hardness",  "Mallet Hardness", Range (0, 1), 0.45f);
    f ("strikePos", "Strike Position", Range (0.02f, 0.5f), 0.13f);
    f ("decay",     "String Decay",    skewed (1, 40, 10), 14, "s");
    f ("damp",      "Release Damp",    skewed (0.2f, 30, 5), 8, "s");
    f ("bright",    "Brightness",      Range (0, 1), 0.45f);
    f ("stiff",     "Wire Stiffness",  Range (0, 1), 0.35f);
    f ("sympathy",  "Sympathetic",     Range (0, 1), 0.5f);
    v.push_back (std::make_unique<juce::AudioParameterChoice> (juce::ParameterID { "tuning", 1 }, "Bank Tuning",
                                                               juce::StringArray { "D Unison", "D Octaves", "Fifths", "Off" }, 0));
    v.push_back (std::make_unique<juce::AudioParameterInt> (juce::ParameterID { "root", 1 }, "Bank Root", -12, 12, 0));
    f ("detune",    "Bank Detune",     Range (0, 30), 8, "ct");
    f ("body",      "Beam Body",       Range (0, 1), 0.25f);
    f ("bodyDecay", "Body Decay",      skewed (0.1f, 4, 1), 1.5f, "s");
    f ("pickup",    "Pickup Position", Range (0.02f, 0.5f), 0.11f);
    f ("spread",    "Pickup Spread",   Range (0, 0.3f), 0.08f);
    f ("slide",     "Slide",           Range (-24, 24), 0, "st");
    f ("slideTime", "Slide Time",      skewed (0.01f, 4, 0.5f), 0.6f, "s");
    f ("bendRange", "Bend Range",      Range (1, 24, 1), 12, "st");
    f ("scrape",    "Scrape",          Range (0, 1), 0);
    f ("drive",     "Drive",           Range (0, 1), 0.25f);
    f ("sub",       "Sub",             Range (0, 1), 0.2f);
    f ("tone",      "Tone",            skewed (200, 16000, 3000), 6000, "Hz");
    f ("verbSize",  "Space Size",      Range (0, 1), 0.7f);
    f ("verbDecay", "Space Decay",     skewed (0.5f, 30, 6), 6, "s");
    f ("verbMix",   "Space Mix",       Range (0, 1), 0.3f);
    f ("output",    "Output",          Range (-24, 12), 0, "dB");
    return { v.begin(), v.end() };
}

LongwireProcessor::LongwireProcessor()
    : AudioProcessor (BusesProperties().withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "LONGWIRE", createLayout())
{
}

bool LongwireProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    return layouts.getMainOutputChannelSet() == juce::AudioChannelSet::stereo();
}

void LongwireProcessor::prepareToPlay (double sampleRate, int)
{
    pullParams();
    engine.setParams (params);
    engine.prepare ((float) sampleRate);
}

void LongwireProcessor::pullParams()
{
    auto g = [this] (const char* id) { return apvts.getRawParameterValue (id)->load(); };
    params.hardness = g ("hardness");   params.strikePos = g ("strikePos");
    params.decay = g ("decay");         params.damp = g ("damp");
    params.bright = g ("bright");       params.stiff = g ("stiff");
    params.sympathy = g ("sympathy");   params.tuning = (int) g ("tuning");
    params.root = g ("root");           params.detune = g ("detune");
    params.body = g ("body");           params.bodyDecay = g ("bodyDecay");
    params.pickup = g ("pickup");       params.spread = g ("spread");
    params.slide = g ("slide");         params.slideTime = g ("slideTime");
    params.bendRange = g ("bendRange"); params.scrape = g ("scrape");
    params.drive = g ("drive");         params.sub = g ("sub");
    params.tone = g ("tone");           params.verbSize = g ("verbSize");
    params.verbDecay = g ("verbDecay"); params.verbMix = g ("verbMix");
    params.outputDb = g ("output");
}

void LongwireProcessor::handleMidi (const juce::MidiMessage& m)
{
    if (m.isNoteOn())                 engine.noteOn (m.getNoteNumber(), m.getFloatVelocity());
    else if (m.isNoteOff())           engine.noteOff (m.getNoteNumber());
    else if (m.isPitchWheel())        engine.pitchBend ((float) (m.getPitchWheelValue() - 8192) / 8192.0f);
    else if (m.isControllerOfType (1)) engine.modWheel ((float) m.getControllerValue() / 127.0f);
    else if (m.isSustainPedalOn())    engine.sustain (true);
    else if (m.isSustainPedalOff())   engine.sustain (false);
    else if (m.isAllNotesOff() || m.isAllSoundOff()) engine.allNotesOff();
}

void LongwireProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi)
{
    juce::ScopedNoDenormals noDenormals;
    pullParams();
    engine.setParams (params);

    auto* L = buffer.getWritePointer (0);
    auto* R = buffer.getWritePointer (1);
    const int n = buffer.getNumSamples();
    int pos = 0;
    for (const auto meta : midi)   // sample-accurate MIDI
    {
        const int t = juce::jlimit (0, n, meta.samplePosition);
        if (t > pos) { engine.process (L + pos, R + pos, t - pos); pos = t; }
        handleMidi (meta.getMessage());
    }
    if (pos < n) engine.process (L + pos, R + pos, n - pos);
}

int LongwireProcessor::getNumPrograms() { return (int) presets().size(); }
const juce::String LongwireProcessor::getProgramName (int i) { return juce::isPositiveAndBelow (i, getNumPrograms()) ? presets()[(size_t) i].name : ""; }

void LongwireProcessor::setCurrentProgram (int index)
{
    if (! juce::isPositiveAndBelow (index, getNumPrograms())) return;
    currentProgram = index;
    for (auto* p : getParameters())   // reset to defaults, then apply preset values
        if (auto* rp = dynamic_cast<juce::RangedAudioParameter*> (p))
            rp->setValueNotifyingHost (rp->getDefaultValue());
    for (auto& [id, value] : presets()[(size_t) index].values)
        if (auto* rp = apvts.getParameter (id))
            rp->setValueNotifyingHost (rp->convertTo0to1 (value));
}

void LongwireProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    if (auto xml = apvts.copyState().createXml()) copyXmlToBinary (*xml, destData);
}

void LongwireProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    if (auto xml = getXmlFromBinary (data, sizeInBytes))
        if (xml->hasTagName (apvts.state.getType()))
            apvts.replaceState (juce::ValueTree::fromXml (*xml));
}

juce::AudioProcessorEditor* LongwireProcessor::createEditor() { return new LongwireEditor (*this); }

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new LongwireProcessor(); }
