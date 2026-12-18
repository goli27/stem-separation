#include "PluginEditor.h"
#include "Backend.h"

namespace
{
    const juce::Colour bg     (0xff16181d);
    const juce::Colour panel  (0xff1e2127);
    const juce::Colour accent (0xff7c9cff);
    constexpr int rowHeight = 52;
}

StemSplitEditor::StemSplitEditor (StemSplitProcessor& p)
    : AudioProcessorEditor (&p), processor (p)
{
    getLookAndFeel().setColour (juce::TextButton::buttonColourId, accent);
    getLookAndFeel().setColour (juce::TextButton::textColourOffId, juce::Colours::white);
    getLookAndFeel().setColour (juce::ComboBox::backgroundColourId, panel);
    getLookAndFeel().setColour (juce::ProgressBar::foregroundColourId, accent);

    addAndMakeVisible (separateButton);
    separateButton.onClick = [this]
    {
        if (processor.getJob().getState() == SeparatorJob::State::running)
            processor.cancelSeparation();
        else
            processor.startSeparation();
        updateButtons();
    };

    addAndMakeVisible (folderButton);
    folderButton.setColour (juce::TextButton::buttonColourId, panel);
    folderButton.setTooltip ("Stems-Ordner im Finder/Explorer zeigen");
    folderButton.onClick = [this]
    {
        auto stems = processor.getStems();
        if (! stems.isEmpty())
            stems.getFirst().revealToUser();
        else
            Backend::outputRoot().createDirectory(), Backend::outputRoot().revealToUser();
    };

    for (int o : { 2, 4, 8, 16 })
        overlapBox.addItem (juce::String (o), o);
    overlapBox.setSelectedId (processor.getOverlap(), juce::dontSendNotification);
    overlapBox.setTooltip ("Hoeher = sauberer, aber langsamer. Standard 8.");
    overlapBox.onChange = [this] { processor.setOverlap (overlapBox.getSelectedId()); };
    addAndMakeVisible (overlapBox);
    overlapLabel.setColour (juce::Label::textColourId, juce::Colours::grey);
    overlapLabel.setJustificationType (juce::Justification::centredRight);
    addAndMakeVisible (overlapLabel);

    addAndMakeVisible (progressBar);
    progressBar.setPercentageDisplay (false);
    progressBar.setVisible (false);

    statusLabel.setColour (juce::Label::textColourId, juce::Colours::lightgrey);
    statusLabel.setFont (juce::FontOptions (13.0f));
    addAndMakeVisible (statusLabel);

    if (! Backend::launcher().existsAsFile())
        statusLabel.setText ("Backend nicht installiert. Siehe README (install-Script).", juce::dontSendNotification);

    rebuildStemViews();
    updateButtons();
    setSize (600, 230 + 6 * rowHeight);
    startTimerHz (20);
}

StemSplitEditor::~StemSplitEditor()
{
    stopTimer();
}

juce::Rectangle<int> StemSplitEditor::dropZone() const
{
    return { 16, 56, getWidth() - 32, 70 };
}

void StemSplitEditor::paint (juce::Graphics& g)
{
    g.fillAll (bg);

    g.setColour (juce::Colours::white);
    g.setFont (juce::FontOptions (22.0f, juce::Font::bold));
    g.drawText ("StemSplit", 16, 12, 200, 28, juce::Justification::centredLeft);
    g.setColour (juce::Colours::grey);
    g.setFont (juce::FontOptions (12.0f));
    g.drawText ("Vocals: Mel-Band Roformer FV4  |  Drums, Bass & Co: BS-Roformer SW",
                200, 12, getWidth() - 216, 28, juce::Justification::centredRight);

    auto dz = dropZone().toFloat();
    g.setColour (dragHover ? accent.withAlpha (0.25f) : panel);
    g.fillRoundedRectangle (dz, 8.0f);
    g.setColour (dragHover ? accent : juce::Colours::grey.withAlpha (0.5f));
    g.drawRoundedRectangle (dz, 8.0f, 1.5f);

    auto in = processor.getInputFile();
    g.setColour (juce::Colours::white);
    g.setFont (juce::FontOptions (15.0f));
    g.drawFittedText (in.existsAsFile() ? in.getFileName()
                                        : juce::String ("Audiodatei hierher ziehen oder klicken"),
                      dropZone().reduced (12), juce::Justification::centred, 2);

    if (stemViews.isEmpty())
    {
        g.setColour (juce::Colours::grey.withAlpha (0.6f));
        g.setFont (juce::FontOptions (13.0f));
        g.drawText ("Hier erscheinen die Stems. Danach einfach in die DAW ziehen.",
                    16, 190, getWidth() - 32, 40, juce::Justification::centred);
    }
}

void StemSplitEditor::resized()
{
    auto row = juce::Rectangle<int> (16, 138, getWidth() - 32, 30);
    separateButton.setBounds (row.removeFromLeft (150));
    row.removeFromLeft (8);
    folderButton.setBounds (row.removeFromLeft (70));
    overlapBox.setBounds (row.removeFromRight (64));
    overlapLabel.setBounds (row.removeFromRight (70));
    row.removeFromRight (8);
    progressBar.setBounds (row.reduced (8, 6));

    statusLabel.setBounds (16, 172, getWidth() - 32, 20);

    int y = 198;
    for (auto* v : stemViews)
    {
        v->setBounds (16, y, getWidth() - 32, rowHeight - 6);
        y += rowHeight;
    }
}

void StemSplitEditor::mouseUp (const juce::MouseEvent& e)
{
    if (dropZone().contains (e.getPosition()) && processor.getJob().getState() != SeparatorJob::State::running)
        chooseFile();
}

void StemSplitEditor::chooseFile()
{
    chooser = std::make_unique<juce::FileChooser> ("Audiodatei waehlen", juce::File(),
                                                   "*.wav;*.aif;*.aiff;*.mp3;*.flac;*.m4a;*.ogg");
    chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
                          [this] (const juce::FileChooser& fc)
                          {
                              auto f = fc.getResult();
                              if (f.existsAsFile())
                              {
                                  processor.setInputFile (f);
                                  updateButtons();
                                  repaint();
                              }
                          });
}

bool StemSplitEditor::isInterestedInFileDrag (const juce::StringArray& files)
{
    if (processor.getJob().getState() == SeparatorJob::State::running)
        return false;
    for (auto& f : files)
        if (juce::File (f).hasFileExtension ("wav;aif;aiff;mp3;flac;m4a;ogg"))
            return true;
    return false;
}

void StemSplitEditor::filesDropped (const juce::StringArray& files, int, int)
{
    dragHover = false;
    for (auto& f : files)
    {
        juce::File file (f);
        if (file.hasFileExtension ("wav;aif;aiff;mp3;flac;m4a;ogg"))
        {
            // Ignore our own stems being dropped back onto us.
            if (processor.getStems().contains (file))
                continue;
            processor.setInputFile (file);
            break;
        }
    }
    updateButtons();
    repaint();
}

void StemSplitEditor::updateButtons()
{
    const bool running = processor.getJob().getState() == SeparatorJob::State::running;
    separateButton.setButtonText (running ? "Abbrechen" : "Stems trennen");
    separateButton.setEnabled (running || processor.getInputFile().existsAsFile());
    overlapBox.setEnabled (! running);
    progressBar.setVisible (running);
}

void StemSplitEditor::rebuildStemViews()
{
    stemViews.clear();
    for (auto& f : processor.getStems())
        addAndMakeVisible (stemViews.add (new StemView (processor, f, thumbCache)));
    resized();
    repaint();
}

void StemSplitEditor::timerCallback()
{
    auto& job = processor.getJob();
    auto state = job.getState();

    if (state != SeparatorJob::State::idle)
    {
        auto text = job.getStatusText();
        if (statusLabel.getText() != text)
            statusLabel.setText (text, juce::dontSendNotification);
    }

    if (state == SeparatorJob::State::running)
    {
        auto p = job.getProgress();
        progressValue = p < 0.0 ? -1.0 : p;   // -1 = spinning bar
    }

    if (processor.pollJob())
        rebuildStemViews();

    if (progressBar.isVisible() != (state == SeparatorJob::State::running))
        updateButtons();

    if (processor.getPreviewFile() != juce::File())
        for (auto* v : stemViews)
            v->repaint();
}
