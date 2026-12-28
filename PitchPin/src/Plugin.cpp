#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_audio_utils/juce_audio_utils.h>
#include "Dsp.h"

static const juce::StringArray notes { "C","C#","D","D#","E","F","F#","G","G#","A","A#","B" };

class PitchPin : public juce::AudioProcessor {
public:
    PitchPin()
        : AudioProcessor(BusesProperties()
              .withInput("Input", juce::AudioChannelSet::stereo(), true)
              .withOutput("Output", juce::AudioChannelSet::stereo(), true)),
          state(*this, nullptr, "PitchPin", layout()) {}

    static juce::AudioProcessorValueTreeState::ParameterLayout layout() {
        using namespace juce;
        using C = AudioParameterChoice;
        using F = AudioParameterFloat;
        return {
            std::make_unique<C>(ParameterID{"key",1}, "Key", notes, 0),
            std::make_unique<C>(ParameterID{"scale",1}, "Scale", StringArray{"Chromatic","Major","Natural Minor","Harmonic Minor","Major Pentatonic","Minor Pentatonic"}, 0),
            std::make_unique<C>(ParameterID{"range",1}, "Voice", StringArray{"High","Mid","Low"}, 1),
            std::make_unique<F>(ParameterID{"speed",1}, "Speed (ms)", NormalisableRange<float>(0.f, 400.f, 0.1f, 0.4f), 15.f),
            std::make_unique<F>(ParameterID{"amount",1}, "Amount (%)", NormalisableRange<float>(0.f, 100.f, 1.f), 100.f),
            std::make_unique<F>(ParameterID{"a4",1}, "A4 (Hz)", NormalisableRange<float>(415.f, 466.f, 0.1f), 440.f),
            std::make_unique<AudioParameterBool>(ParameterID{"midi",1}, "MIDI Target", false)
        };
    }

    void prepareToPlay(double sr, int) override {
        core.prepare(sr, getTotalNumOutputChannels());
        setLatencySamples(core.getLatency());
        held.clear();
    }
    void releaseResources() override {}
    bool isBusesLayoutSupported(const BusesLayout& l) const override {
        auto out = l.getMainOutputChannelSet();
        return out == l.getMainInputChannelSet()
            && (out == juce::AudioChannelSet::mono() || out == juce::AudioChannelSet::stereo());
    }

    void processBlock(juce::AudioBuffer<float>& audio, juce::MidiBuffer& midi) override {
        juce::ScopedNoDenormals noDenormals;
        auto value = [this](const char* id) { return state.getRawParameterValue(id)->load(); };
        pp::Settings s;
        s.key = (int) value("key");     s.scale = (int) value("scale");
        s.range = (int) value("range"); s.speedMs = value("speed");
        s.amount = value("amount") / 100.f; s.a4 = value("a4");
        const bool useMidi = value("midi") > 0.5f;
        int start = 0;
        auto render = [&](int end) {
            s.midiNote = useMidi && ! held.isEmpty() ? held.getLast() : -1;
            core.process(audio.getArrayOfWritePointers(), audio.getNumChannels(), start, end, s);
            start = end;
        };
        for (const auto event : midi) {
            render(juce::jlimit(start, audio.getNumSamples(), event.samplePosition));
            const auto m = event.getMessage();
            if (m.isNoteOn()) held.addIfNotAlreadyThere(m.getNoteNumber());
            else if (m.isNoteOff()) held.removeFirstMatchingValue(m.getNoteNumber());
            else if (m.isAllNotesOff() || m.isAllSoundOff()) held.clear();
        }
        render(audio.getNumSamples());
        detected = core.detected;
        target = core.target;
    }

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }
    const juce::String getName() const override { return "PitchPin"; }
    bool acceptsMidi() const override { return true; }
    bool producesMidi() const override { return false; }
    double getTailLengthSeconds() const override { return 0.05; }
    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram(int) override {}
    const juce::String getProgramName(int) override { return {}; }
    void changeProgramName(int, const juce::String&) override {}
    void getStateInformation(juce::MemoryBlock& data) override {
        if (auto xml = state.copyState().createXml()) copyXmlToBinary(*xml, data);
    }
    void setStateInformation(const void* data, int size) override {
        if (auto xml = getXmlFromBinary(data, size))
            state.replaceState(juce::ValueTree::fromXml(*xml));
    }

    juce::AudioProcessorValueTreeState state;
    std::atomic<float> detected { 0 };
    std::atomic<int> target { -1 };
private:
    pp::Corrector core;
    juce::Array<int> held;
};

class Editor : public juce::AudioProcessorEditor, private juce::Timer {
public:
    explicit Editor(PitchPin& p) : AudioProcessorEditor(p), proc(p), controls(p) {
        addAndMakeVisible(controls);
        setSize(460, 420);
        startTimerHz(30);
    }
    void paint(juce::Graphics& g) override {
        g.fillAll(juce::Colour(0xff15171c));
        const float det = proc.detected;
        const int tgt = proc.target;
        g.setColour(juce::Colours::white);
        g.setFont(48.f);
        g.drawText(tgt < 0 ? juce::String("--") : notes[tgt % 12] + juce::String(tgt / 12 - 1),
                   0, 10, getWidth(), 60, juce::Justification::centred);
        // cents meter: how far the input is from the target note
        g.setColour(juce::Colours::darkgrey);
        g.fillRect(30, 90, getWidth() - 60, 4);
        g.fillRect(getWidth() / 2 - 1, 80, 2, 24);
        if (tgt >= 0 && det > 0) {
            const float cents = juce::jlimit(-100.f, 100.f, (det - (float) tgt) * 100.f);
            const float x = (float) getWidth() / 2 + cents / 100.f * (float) (getWidth() / 2 - 30);
            g.setColour(juce::Colour(0xff35e0a1));
            g.fillEllipse(x - 8, 84, 16, 16);
        }
    }
    void resized() override { controls.setBounds(0, 115, getWidth(), getHeight() - 115); }
private:
    void timerCallback() override { repaint(0, 0, getWidth(), 115); }
    PitchPin& proc;
    juce::GenericAudioProcessorEditor controls;
};

juce::AudioProcessorEditor* PitchPin::createEditor() { return new Editor(*this); }
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new PitchPin(); }
