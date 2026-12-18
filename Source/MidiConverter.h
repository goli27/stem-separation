#pragma once
#include <juce_core/juce_core.h>

// Converts stems to MIDI one after another in a background thread (Spotify Basic Pitch).
// "Song - Vocals.wav" becomes "Song - Vocals.mid" next to it.
class MidiConverter : private juce::Thread
{
public:
    enum class State { none, queued, running, done, failed };

    MidiConverter();
    ~MidiConverter() override;

    void convert (const juce::File& wav);
    State getState (const juce::File& wav) const;
    double getProgress (const juce::File& wav) const;     // 0..1 while running
    juce::String getError (const juce::File& wav) const;

    static juce::File midiFileFor (const juce::File& wav)  { return wav.withFileExtension ("mid"); }

private:
    void run() override;
    bool convertOne (const juce::File& wav);

    struct Entry { State state = State::none; double progress = 0.0; juce::String error; };

    mutable juce::CriticalSection lock;
    std::map<juce::String, Entry> entries;
    juce::StringArray queue;
    std::unique_ptr<juce::ChildProcess> process;
    juce::WaitableEvent wake;
};
