#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_audio_formats/juce_audio_formats.h>
#include <juce_audio_devices/juce_audio_devices.h>
#include "SeparatorJob.h"
#include "Stems.h"
#include "MidiConverter.h"

class StemSplitProcessor : public juce::AudioProcessor
{
public:
    StemSplitProcessor();
    ~StemSplitProcessor() override;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override;
    bool isBusesLayoutSupported (const BusesLayout&) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override                    { return true; }

    const juce::String getName() const override        { return "StemSplit"; }
    bool acceptsMidi() const override                  { return false; }
    bool producesMidi() const override                 { return false; }
    double getTailLengthSeconds() const override       { return 0.0; }

    int getNumPrograms() override                      { return 1; }
    int getCurrentProgram() override                   { return 0; }
    void setCurrentProgram (int) override              {}
    const juce::String getProgramName (int) override   { return {}; }
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock&) override;
    void setStateInformation (const void*, int) override;

    // ---- separation (message thread) ----
    void setInputFile (const juce::File& f)            { inputFile = f; }
    juce::File getInputFile() const                    { return inputFile; }
    void setOverlap (int o)                            { overlap = o; }
    int getOverlap() const                             { return overlap; }
    // The stem selection is kept separately for each model (band, orchestra, DeFormer).
    void setStemMask (int m)                           { masks[engine] = m; }
    int getStemMask() const                            { return masks[engine]; }
    void setEngine (Stems::Engine e)                   { engine = e; }
    Stems::Engine getEngine() const                    { return engine; }
    bool isOrchestraMode() const                       { return engine == Stems::orchestra; }
    void setMidiClean (int level)                      { midiClean = level; }
    int getMidiClean() const                           { return midiClean; }
    // 0 = few notes, 1 = normal, 2 = many (only for the whole-track mode)
    void setMidiDensity (int d)                        { midiDensity = d; }
    int getMidiDensity() const                         { return midiDensity; }

    // ---- "Nur MIDI": whole track to MIDI, no separation ----
    void setMidiOnlyMode (bool b)                      { midiOnlyMode = b; }
    bool isMidiOnlyMode() const                        { return midiOnlyMode; }
    // Converts the input file as it is. The .mid goes to ~/Music/StemSplit/<Song>/<Song> - MIDI.mid,
    // the track itself is shown as the only row of the list.
    void startWholeTrackMidi();
    bool isWholeTrack (const juce::File& f) const      { return f == wholeTrack && f != juce::File(); }
    // (Re)converts one row with the current settings: stems or the whole track.
    void convertToMidi (const juce::File& f);

    void startSeparation();
    void cancelSeparation()                            { job.cancel(); }
    SeparatorJob& getJob()                             { return job; }

    // Call regularly from the editor; moves finished results into the stem list.
    // Returns true if the stem list changed.
    bool pollJob();
    const juce::Array<juce::File>& getStems() const    { return stems; }

    // ---- preview playback of a stem through the plugin output ----
    void togglePreview (const juce::File&);
    void stopPreview();
    juce::File getPreviewFile() const                  { return previewFile; }
    double getPreviewPosition() const;                 // 0..1

    juce::AudioFormatManager formatManager;
    MidiConverter midi;

private:
    SeparatorJob job;
    SeparatorJob::State lastJobState = SeparatorJob::State::idle;
    juce::File inputFile;
    juce::Array<juce::File> stems;
    int overlap = 8;
    Stems::Engine engine = Stems::band;
    int masks[Stems::numEngines] = { Stems::defaultMaskFor (Stems::band),
                                     Stems::defaultMaskFor (Stems::orchestra),
                                     Stems::defaultMaskFor (Stems::deformer) };
    bool midiOnlyMode = false;
    int midiClean = 1;
    int midiDensity = 1;
    juce::File wholeTrack;

    juce::AudioTransportSource transport;
    std::unique_ptr<juce::AudioFormatReaderSource> readerSource;
    juce::File previewFile;
    juce::AudioBuffer<float> previewBuffer;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (StemSplitProcessor)
};
