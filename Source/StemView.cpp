#include "StemView.h"
#include "PluginProcessor.h"

StemView::StemView (StemSplitProcessor& p, const juce::File& f, juce::AudioThumbnailCache& cache)
    : processor (p), file (f), thumbnail (256, p.formatManager, cache)
{
    label = file.getFileNameWithoutExtension().fromLastOccurrenceOf (" - ", false, false);
    if (label.isEmpty())
        label = file.getFileNameWithoutExtension();

    thumbnail.addChangeListener (this);
    thumbnail.setSource (new juce::FileInputSource (file));
    setMouseCursor (juce::MouseCursor::DraggingHandCursor);
    setTooltip ("In die DAW ziehen");
}

StemView::~StemView()
{
    thumbnail.removeChangeListener (this);
}

juce::Colour StemView::stemColour() const
{
    auto l = label.toLowerCase();
    if (l.contains ("vocal"))  return juce::Colour (0xffff6b8b);
    if (l.contains ("drum"))   return juce::Colour (0xffffb347);
    if (l.contains ("bass"))   return juce::Colour (0xff6bc5ff);
    if (l.contains ("guitar")) return juce::Colour (0xff9be15d);
    if (l.contains ("piano"))  return juce::Colour (0xffc792ea);
    return juce::Colour (0xffb0b8c4);
}

void StemView::paint (juce::Graphics& g)
{
    auto bounds = getLocalBounds().toFloat().reduced (1.0f);
    auto colour = stemColour();

    g.setColour (juce::Colour (0xff23262d));
    g.fillRoundedRectangle (bounds, 6.0f);

    // play / stop
    auto pa = playArea().toFloat();
    const bool playing = processor.getPreviewFile() == file;
    g.setColour (colour);
    if (playing)
        g.fillRect (pa.withSizeKeepingCentre (10.0f, 10.0f));
    else
    {
        juce::Path tri;
        auto c = pa.getCentre();
        tri.addTriangle (c.x - 4.0f, c.y - 6.0f, c.x - 4.0f, c.y + 6.0f, c.x + 6.0f, c.y);
        g.fillPath (tri);
    }

    auto area = getLocalBounds().withTrimmedLeft (36).reduced (4, 4);
    auto labelArea = area.removeFromLeft (90);
    g.setColour (juce::Colours::white.withAlpha (0.9f));
    g.setFont (juce::FontOptions (14.0f, juce::Font::bold));
    g.drawText (label, labelArea, juce::Justification::centredLeft);

    // waveform
    auto wave = area.reduced (2, 2);
    g.setColour (colour.withAlpha (0.85f));
    if (thumbnail.getTotalLength() > 0.0)
        thumbnail.drawChannels (g, wave, 0.0, thumbnail.getTotalLength(), 1.0f);
    else
    {
        g.setColour (juce::Colours::grey);
        g.setFont (12.0f);
        g.drawText ("lade...", wave, juce::Justification::centred);
    }

    if (playing)
    {
        auto x = (float) wave.getX() + (float) wave.getWidth() * (float) processor.getPreviewPosition();
        g.setColour (juce::Colours::white);
        g.drawVerticalLine ((int) x, (float) wave.getY(), (float) wave.getBottom());
    }
}

void StemView::resized() {}

void StemView::mouseDown (const juce::MouseEvent&)
{
    dragStarted = false;
}

void StemView::mouseDrag (const juce::MouseEvent& e)
{
    if (dragStarted || e.getDistanceFromDragStart() < 6)
        return;

    dragStarted = true;
    // Hands the WAV file to the OS drag system; DAWs accept it like a file from Finder/Explorer.
    juce::DragAndDropContainer::performExternalDragDropOfFiles ({ file.getFullPathName() }, false, this);
}

void StemView::mouseUp (const juce::MouseEvent& e)
{
    if (! dragStarted && playArea().contains (e.getPosition()))
    {
        processor.togglePreview (file);
        if (auto* parent = getParentComponent())
            parent->repaint();
    }
}

void StemView::changeListenerCallback (juce::ChangeBroadcaster*)
{
    repaint();
}
