#pragma once
#include <juce_audio_utils/juce_audio_utils.h>

class StemSplitProcessor;

// One row: play button, stem name, small waveform. Drag the row into the DAW.
class StemView : public juce::Component,
                 public juce::SettableTooltipClient,
                 private juce::ChangeListener
{
public:
    StemView (StemSplitProcessor&, const juce::File& stemFile, juce::AudioThumbnailCache&);
    ~StemView() override;

    void paint (juce::Graphics&) override;
    void resized() override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;

    const juce::File& getFile() const { return file; }

private:
    void changeListenerCallback (juce::ChangeBroadcaster*) override;
    juce::Rectangle<int> playArea() const   { return getLocalBounds().removeFromLeft (36).reduced (6); }
    juce::Colour stemColour() const;

    StemSplitProcessor& processor;
    juce::File file;
    juce::String label;
    juce::AudioThumbnail thumbnail;
    bool dragStarted = false;
};
