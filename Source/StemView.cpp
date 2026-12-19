#include "StemView.h"
#include "PluginProcessor.h"
#include "Stems.h"
#include "Style.h"

StemView::StemView (StemSplitProcessor& p, const juce::File& f, juce::AudioThumbnailCache& cache)
    : processor (p), file (f), thumbnail (512, p.formatManager, cache)
{
    auto t = Stems::typeFromFile (file);
    typeIndex = t;
    label  = t >= 0 ? Stems::displayName ((Stems::Type) t) : file.getFileNameWithoutExtension();
    colour = t >= 0 ? Stems::colour ((Stems::Type) t) : Style::secondary;
    if (p.isWholeTrack (file))
    {
        typeIndex = -1;
        label  = "Ganzer Track";
        colour = juce::Colour (0xff64d2ff);
    }

    thumbnail.addChangeListener (this);
    thumbnail.setSource (new juce::FileInputSource (file));
    updateTooltip();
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

    // MIDI pill
    {
        auto m = midiArea().toFloat();
        auto st = processor.midi.getState (file);
        const bool overPill = hover && midiArea().contains (getMouseXYRelative());
        const float rad = m.getHeight() / 2.0f;
        g.setFont (Style::small());
        switch (st)
        {
            case MidiConverter::State::done:
                g.setColour (colour.withAlpha (overPill ? 0.45f : 0.3f));
                g.fillRoundedRectangle (m, rad);
                g.setColour (Style::label);
                g.drawText ("MIDI", m.withTrimmedRight (12.0f), juce::Justification::centred);
                {   // small grip: this pill is draggable
                    auto gr = juce::Rectangle<float> (m.getRight() - 15.0f, m.getCentreY() - 3.5f, 6.0f, 7.0f);
                    for (int i = 0; i < 3; ++i)
                        for (int j = 0; j < 2; ++j)
                            g.fillEllipse (gr.getX() + (float) j * 3.5f, gr.getY() + (float) i * 3.0f, 1.6f, 1.6f);
                }
                break;
            case MidiConverter::State::queued:
            case MidiConverter::State::running:
            {
                auto prog = (float) processor.midi.getProgress (file);
                g.setColour (Style::cardHover);
                g.fillRoundedRectangle (m, rad);
                g.setColour (colour.withAlpha (0.35f));
                g.fillRoundedRectangle (m.withWidth (juce::jmax (m.getHeight(), m.getWidth() * prog)), rad);
                g.setColour (Style::secondary);
                g.drawText (st == MidiConverter::State::queued ? juce::String ("wartet") : juce::String (juce::roundToInt (prog * 100.0f)) + " %",
                            m, juce::Justification::centred);
                break;
            }
            case MidiConverter::State::failed:
                g.setColour (Style::danger.withAlpha (overPill ? 0.3f : 0.18f));
                g.fillRoundedRectangle (m, rad);
                g.setColour (Style::danger);
                g.drawText ("Erneut", m, juce::Justification::centred);
                break;
            case MidiConverter::State::none:
            default:
                g.setColour (overPill ? Style::cardHover.brighter (0.08f) : Style::cardHover);
                g.fillRoundedRectangle (m, rad);
                g.setColour (overPill ? Style::label : Style::secondary);
                g.drawText (juce::String::fromUTF8 ("\xe2\x86\x92 MIDI"), m, juce::Justification::centred);
                break;
        }
        area.setRight (midiArea().getX() - 12);
    }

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

void StemView::updateTooltip()
{
    auto st = processor.midi.getState (file);
    juce::String tip;
    if (st == MidiConverter::State::done)
        tip = "Zeile: Audio in die DAW ziehen.  MIDI-Knopf: auf eine MIDI-Spur ziehen (Klick rechnet neu).";
    else if (st == MidiConverter::State::failed)
        tip = processor.midi.getError (file) + "  Klick auf \"Erneut\" versucht es noch einmal.";
    else
    {
        tip = "Zeile in die DAW ziehen.  \"MIDI\" wandelt den Stem mit Spotify Basic Pitch in Noten um.";
        if (typeIndex == Stems::drums || typeIndex == Stems::percussion)
            tip += "  (Bei Drums ungenau, Basic Pitch erkennt Tonhoehen.)";
    }
    if (tip != getTooltip())
        setTooltip (juce::String::fromUTF8 (tip.toRawUTF8()));
}

void StemView::tick()
{
    updateTooltip();
    auto st = processor.midi.getState (file);
    if (st == MidiConverter::State::running || st == MidiConverter::State::queued
        || processor.getPreviewFile() == file || st != lastMidiState)
        repaint();
    lastMidiState = st;
}

void StemView::mouseMove (const juce::MouseEvent& e)
{
    const bool onPlay = playArea().expanded (4).contains (e.getPosition());
    const bool onMidi = midiArea().contains (e.getPosition());
    const bool midiDone = processor.midi.getState (file) == MidiConverter::State::done;
    setMouseCursor (onPlay || (onMidi && ! midiDone) ? juce::MouseCursor::PointingHandCursor
                                                     : juce::MouseCursor::DraggingHandCursor);
    repaint (midiArea().expanded (2));
}

void StemView::mouseDown (const juce::MouseEvent& e)
{
    dragStarted = false;
    pressedOnMidi = midiArea().contains (e.getPosition());
}

void StemView::mouseDrag (const juce::MouseEvent& e)
{
    if (dragStarted || e.getDistanceFromDragStart() < 5)
        return;

    // Dragging the finished MIDI pill drags the .mid; anywhere else drags the WAV.
    juce::File toDrag = file;
    if (pressedOnMidi)
    {
        if (processor.midi.getState (file) != MidiConverter::State::done)
            return;
        toDrag = processor.midi.midiFileFor (file);
    }

    dragStarted = true;
    // Hands the file to the OS drag system; DAWs accept it like a file from the Finder.
    juce::DragAndDropContainer::performExternalDragDropOfFiles ({ toDrag.getFullPathName() }, false, this);
}

void StemView::mouseUp (const juce::MouseEvent& e)
{
    if (dragStarted)
        return;

    if (playArea().expanded (4).contains (e.getPosition()))
    {
        processor.togglePreview (file);
        if (auto* parent = getParentComponent())
            parent->repaint();
    }
    else if (pressedOnMidi && midiArea().contains (e.getPosition()))
    {
        auto st = processor.midi.getState (file);
        // Click converts; on a finished pill a click (without dragging) converts again,
        // e.g. after changing the cleanup setting.
        if (st != MidiConverter::State::queued && st != MidiConverter::State::running)
        {
            processor.convertToMidi (file);
            repaint();
        }
    }
}

void StemView::changeListenerCallback (juce::ChangeBroadcaster*)
{
    repaint();
}
