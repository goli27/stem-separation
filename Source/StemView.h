#pragma once
#include <juce_audio_utils/juce_audio_utils.h>
#include "MidiConverter.h"

class StemSplitProcessor;

// One row of the stem list: play button, colour dot, name, waveform, drag handle.
// Drag the row onto a DAW track to import the WAV.
class StemView : public juce::Component,
                 public juce::SettableTooltipClient,
                 private juce::ChangeListener
{
public:
    StemView (StemSplitProcessor&, const juce::File& stemFile, juce::AudioThumbnailCache&);
    ~StemView() override;

    void paint (juce::Graphics&) override;
    void mouseEnter (const juce::MouseEvent&) override  { repaint(); }
    void mouseExit (const juce::MouseEvent&) override   { repaint(); }
    void mouseMove (const juce::MouseEvent&) override;
    // Called by the editor's timer so MIDI progress and the playhead stay current.
    void tick();
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;

    const juce::File& getFile() const { return file; }
    bool drawSeparator = true;

private:
    void changeListenerCallback (juce::ChangeBroadcaster*) override;
    juce::Rectangle<int> playArea() const { return { 10, (getHeight() - 24) / 2, 24, 24 }; }
    juce::Rectangle<int> midiArea() const { return { getWidth() - 12 - 16 - 10 - 58, (getHeight() - 22) / 2, 58, 22 }; }
    void updateTooltip();

    StemSplitProcessor& processor;
    juce::File file;
    juce::String label;
    juce::Colour colour;
    juce::AudioThumbnail thumbnail;
    bool dragStarted = false;
    bool pressedOnMidi = false;
    int typeIndex = -1;
    MidiConverter::State lastMidiState = MidiConverter::State::none;
};
