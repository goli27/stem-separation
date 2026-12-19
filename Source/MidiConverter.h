#pragma once
#include <juce_core/juce_core.h>

// Converts stems to MIDI one after another in a background thread (Spotify Basic Pitch).
// "Song - Vocals.wav" becomes "Song - Vocals.mid" next to it, unless setOutput() names another file
// (used for the whole-track mode, so nothing is written next to the user's own audio file).
class MidiConverter : private juce::Thread
{
public:
    enum class State { none, queued, running, done, failed };

    MidiConverter();
    ~MidiConverter() override;

    // cleanLevel: 0 = raw, 1 = normal, 2 = strong (see scripts/midi/to_midi.py)
    // density: 0 = few notes, 1 = normal, 2 = many (Basic Pitch onset/frame thresholds)
    void convert (const juce::File& wav, int cleanLevel, int density = 1);
    void setOutput (const juce::File& audio, const juce::File& mid);
    State getState (const juce::File& wav) const;
    double getProgress (const juce::File& wav) const;     // 0..1 while running
    juce::String getError (const juce::File& wav) const;

    juce::File midiFileFor (const juce::File& wav) const;

private:
    void run() override;
    bool convertOne (const juce::File& wav, int cleanLevel, int density);

    struct Entry { State state = State::none; double progress = 0.0; juce::String error; };

    mutable juce::CriticalSection lock;
    std::map<juce::String, Entry> entries;
    juce::StringArray queue;
    std::map<juce::String, int> levels, densities;
    std::map<juce::String, juce::File> outputs;
    std::unique_ptr<juce::ChildProcess> process;
    juce::WaitableEvent wake;
};
