#include "StemView.h"
#include "PluginProcessor.h"
#include "Stems.h"
#include "Style.h"

StemView::StemView (StemSplitProcessor& p, const juce::File& f, juce::AudioThumbnailCache& cache)
    : processor (p), file (f), thumbnail (512, p.formatManager, cache)
{
    auto t = Stems::typeFromFile (file);
    label  = t >= 0 ? Stems::displayName ((Stems::Type) t) : file.getFileNameWithoutExtension();
    colour = t >= 0 ? Stems::colour ((Stems::Type) t) : Style::secondary;

    thumbnail.addChangeListener (this);
    thumbnail.setSource (new juce::FileInputSource (file));
    setTooltip (file.getFileName() + juce::String::fromUTF8 (" \xe2\x80\x93 in die DAW ziehen"));
}

StemView::~StemView()
{
    thumbnail.removeChangeListener (this);
}

void StemView::paint (juce::Graphics& g)
{
    const bool playing = processor.getPreviewFile() == file;
    const bool hover = isMouseOver (true);

    if (hover)
    {
        g.setColour (Style::cardHover);
        g.fillRoundedRectangle (getLocalBounds().toFloat().reduced (4.0f, 2.0f), Style::controlRadius);
    }

    // play / stop: circle in the stem colour
    auto pa = playArea().toFloat();
    g.setColour (colour.withAlpha (playing ? 1.0f : 0.18f));
    g.fillEllipse (pa);
    g.setColour (playing ? juce::Colours::black.withAlpha (0.8f) : colour);
    if (playing)
        g.fillRoundedRectangle (pa.withSizeKeepingCentre (8.0f, 8.0f), 1.5f);
    else
    {
        juce::Path tri;
        auto c = pa.getCentre();
        tri.addTriangle (c.x - 3.0f, c.y - 5.0f, c.x - 3.0f, c.y + 5.0f, c.x + 5.0f, c.y);
        g.fillPath (tri);
    }

    auto area = getLocalBounds().withTrimmedLeft (44).withTrimmedRight (12);

    // name
    g.setColour (Style::label);
    g.setFont (Style::body());
    g.drawText (label, area.removeFromLeft (92), juce::Justification::centredLeft);

    // drag handle (three lines), signals "grab me"
    auto handle = area.removeFromRight (16).toFloat().withSizeKeepingCentre (12.0f, 9.0f);
    g.setColour (hover ? Style::secondary : Style::tertiary);
    for (int i = 0; i < 3; ++i)
        g.fillRoundedRectangle (handle.getX(), handle.getY() + (float) i * 4.0f, handle.getWidth(), 1.4f, 0.7f);
    area.removeFromRight (10);

    // waveform
    auto wave = area.reduced (0, 9);
    if (thumbnail.getTotalLength() > 0.0)
    {
        g.setColour (colour.withAlpha (0.9f));
        thumbnail.drawChannel (g, wave, 0.0, thumbnail.getTotalLength(), 0, 1.0f);

        if (playing)
        {
            auto x = (float) wave.getX() + (float) wave.getWidth() * (float) processor.getPreviewPosition();
            g.setColour (Style::label);
            g.fillRect (x - 0.5f, (float) wave.getY() - 3.0f, 1.5f, (float) wave.getHeight() + 6.0f);
        }
    }
    else
    {
        g.setColour (Style::tertiary);
        g.setFont (Style::small());
        g.drawText ("Lade Wellenform ...", wave, juce::Justification::centredLeft);
    }

    if (drawSeparator && ! hover)
    {
        g.setColour (Style::separator);
        g.fillRect (44.0f, (float) getHeight() - 0.5f, (float) getWidth() - 56.0f, 0.5f);
    }
}

void StemView::mouseMove (const juce::MouseEvent& e)
{
    setMouseCursor (playArea().expanded (4).contains (e.getPosition()) ? juce::MouseCursor::PointingHandCursor
                                                                        : juce::MouseCursor::DraggingHandCursor);
}

void StemView::mouseDown (const juce::MouseEvent&)
{
    dragStarted = false;
}

void StemView::mouseDrag (const juce::MouseEvent& e)
{
    if (dragStarted || e.getDistanceFromDragStart() < 5)
        return;

    dragStarted = true;
    // Hands the WAV to the OS drag system; DAWs accept it like a file from the Finder.
    juce::DragAndDropContainer::performExternalDragDropOfFiles ({ file.getFullPathName() }, false, this);
}

void StemView::mouseUp (const juce::MouseEvent& e)
{
    if (! dragStarted && playArea().expanded (4).contains (e.getPosition()))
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
