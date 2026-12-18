#pragma once
#include <juce_audio_utils/juce_audio_utils.h>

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
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;

    const juce::File& getFile() const { return file; }
    bool drawSeparator = true;

private:
    void changeListenerCallback (juce::ChangeBroadcaster*) override;
    juce::Rectangle<int> playArea() const { return { 10, (getHeight() - 24) / 2, 24, 24 }; }

    StemSplitProcessor& processor;
    juce::File file;
    juce::String label;
    juce::Colour colour;
    juce::AudioThumbnail thumbnail;
    bool dragStarted = false;
};
