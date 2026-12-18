#pragma once
#include <juce_audio_utils/juce_audio_utils.h>
#include "PluginProcessor.h"
#include "StemView.h"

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

    bool isInterestedInFileDrag (const juce::StringArray&) override;
    void fileDragEnter (const juce::StringArray&, int, int) override  { dragHover = true;  repaint(); }
    void fileDragExit (const juce::StringArray&) override             { dragHover = false; repaint(); }
    void filesDropped (const juce::StringArray&, int, int) override;

private:
    void timerCallback() override;
    void rebuildStemViews();
    void chooseFile();
    void updateButtons();
    juce::Rectangle<int> dropZone() const;

    StemSplitProcessor& processor;
    juce::AudioThumbnailCache thumbCache { 16 };
    juce::OwnedArray<StemView> stemViews;

    juce::TextButton separateButton { "Stems trennen" };
    juce::TextButton folderButton { "Ordner" };
    juce::ComboBox overlapBox;
    juce::Label overlapLabel { {}, "Overlap" };
    double progressValue = 0.0;
    juce::ProgressBar progressBar { progressValue };
    juce::Label statusLabel;
    juce::TooltipWindow tooltips { this };

    std::unique_ptr<juce::FileChooser> chooser;
    bool dragHover = false;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (StemSplitEditor)
};
