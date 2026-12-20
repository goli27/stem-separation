#pragma once
#include <juce_audio_utils/juce_audio_utils.h>
#include "PluginProcessor.h"
#include "StemView.h"
#include "Stems.h"
#include "Style.h"

// Pill-shaped toggle for one stem type.
class StemChip : public juce::Button
{
public:
    explicit StemChip (Stems::Type t);
    void paintButton (juce::Graphics&, bool over, bool down) override;
    int idealWidth() const;
    const Stems::Type type;
};

// Segmented control (macOS NSSegmentedControl look): Band | Orchester | DeFormer | Nur MIDI.
class SegmentedControl : public juce::Component, public juce::SettableTooltipClient
{
public:
    SegmentedControl (juce::StringArray labelsToUse) : labels (std::move (labelsToUse))
    {
        setMouseCursor (juce::MouseCursor::PointingHandCursor);
        setWantsKeyboardFocus (true);
    }
    void paint (juce::Graphics&) override;
    void mouseUp (const juce::MouseEvent&) override;
    bool keyPressed (const juce::KeyPress&) override;
    void setSelected (int i)  { selected = i; repaint(); }
    int getSelected() const   { return selected; }
    std::function<void (int)> onChange;
private:
    juce::StringArray labels;
    int selected = 0;
};

class StemSplitEditor : public juce::AudioProcessorEditor,
                        public juce::DragAndDropContainer,
                        public juce::FileDragAndDropTarget,
                        private juce::Timer
{
public:
    explicit StemSplitEditor (StemSplitProcessor&);
    ~StemSplitEditor() override;

    void paint (juce::Graphics&) override;
    void resized() override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseMove (const juce::MouseEvent&) override;
    void mouseExit (const juce::MouseEvent&) override;

    bool isInterestedInFileDrag (const juce::StringArray&) override;
    void fileDragEnter (const juce::StringArray&, int, int) override  { dragHover = true;  repaint(); }
    void fileDragExit (const juce::StringArray&) override             { dragHover = false; repaint(); }
    void filesDropped (const juce::StringArray&, int, int) override;

private:
    void timerCallback() override;
    void rebuildStemViews();
    void chooseFile();
    void updateControls();
    void syncPresetBox();
    void applyPreset (int id);
    bool isRunning() const;

    // 0 = Band, 1 = Orchester, 2 = DeFormer (the Stems::Engine values), 3 = Nur MIDI (whole track to MIDI, no separation)
    static constexpr int midiModeIndex = 3;
    void setMode (int mode);
    bool midiOnly() const                     { return processor.isMidiOnlyMode(); }
    bool wholeTrackBusy() const;
    juce::String mainButtonText() const;

    juce::Rectangle<int> dropZone() const     { return { 20, 56, getWidth() - 40, 64 }; }
    juce::Rectangle<int> listCard() const     { return { 20, listY, getWidth() - 40, getHeight() - listY - 20 }; }
    int statusY = 246, listY = 284;           // computed in resized()

    AppleLookAndFeel lnf;
    StemSplitProcessor& processor;
    juce::AudioThumbnailCache thumbCache { 16 };
    juce::OwnedArray<StemView> stemViews;
    juce::Component stemList;                 // holds the stem rows inside stemViewport
    juce::Viewport stemViewport;
    juce::OwnedArray<StemChip> chips;

    juce::ComboBox presetBox, qualityBox, midiCleanBox, densityBox;
    SegmentedControl modeControl { { "Band", "Orchester", "DeFormer", "Nur MIDI" } };
    juce::TextButton separateButton { "Stems trennen" };
    juce::TextButton finderButton { "Im Finder zeigen" };
    juce::TooltipWindow tooltips { this, 600 };

    juce::String status;
    double progress = -1.0;
    float spinnerPhase = 0.0f;
    bool hasError = false;

    std::unique_ptr<juce::FileChooser> chooser;
    bool dragHover = false, dropHover = false;
    bool lastWholeTrackBusy = false;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (StemSplitEditor)
};
