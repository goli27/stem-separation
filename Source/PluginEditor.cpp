#include "PluginEditor.h"
#include "Backend.h"

namespace
{
    constexpr int rowHeight = 44;
    const char* audioExtensions = "wav;aif;aiff;mp3;flac;m4a;ogg";

    constexpr int presetCustom = 99;

    // Presets per mode: { name, mask }
    struct PresetDef { const char* name; int mask; };

    std::vector<PresetDef> presetsFor (Stems::Engine engine)
    {
        using namespace Stems;
        if (engine == deformer)
            return { { "Alle 12 Stems", allOf (deformer) },
                     { "Orchester-Instrumente", bit (strings) | bit (winds) | bit (piano) | bit (mallets) },
                     { "Band-Instrumente", bit (vocals) | bit (drums) | bit (bass)
                                                                    | bit (acGuitar) | bit (eGuitar) | bit (keys) },
                     { "Nur Streicher", bit (strings) },
                     { "Nur Stimme", bit (vocals) } };
        if (engine == orchestra)
            return { { "Streicher, Bl\xc3\xa4ser, Percussion", defaultOrchestraMask() },
                     { "Alle Gruppen", bit (strings) | bit (woodwind) | bit (brass) | bit (percussion)
                                       | bit (timpani) | bit (harp) | bit (piano) | bit (vocals) },
                     { "Nur Streicher", bit (strings) },
                     { "Nur Bl\xc3\xa4ser", bit (woodwind) | bit (brass) } };
        return { { "Alle 6 Stems", defaultMask() },
                 { "Nur Stimme", bit (vocals) },
                 { "Stimme + Begleitung", bit (vocals) | bit (instrumental) },
                 { "Drums + Bass", bit (drums) | bit (bass) } };
    }

    juce::String u8 (const char* s) { return juce::String::fromUTF8 (s); }
}

//==============================================================================
StemChip::StemChip (Stems::Type t) : juce::Button (Stems::displayName (t)), type (t)
{
    setClickingTogglesState (true);
    setMouseCursor (juce::MouseCursor::PointingHandCursor);
}

int StemChip::idealWidth() const
{
    juce::GlyphArrangement ga;
    ga.addLineOfText (Style::body(), getButtonText(), 0.0f, 0.0f);
    return (int) std::ceil (ga.getBoundingBox (0, -1, true).getWidth()) + 34;
}

void StemChip::paintButton (juce::Graphics& g, bool over, bool down)
{
    auto r = getLocalBounds().toFloat().reduced (0.5f);
    auto c = Stems::colour (type);
    const bool on = getToggleState();
    const float alpha = isEnabled() ? 1.0f : 0.45f;
    const float radius = r.getHeight() / 2.0f;

    g.setColour ((on ? c.withAlpha (down ? 0.34f : (over ? 0.28f : 0.22f))
                     : (over ? Style::cardHover.brighter (0.06f) : Style::cardHover)).withMultipliedAlpha (alpha));
    g.fillRoundedRectangle (r, radius);
    if (on)
    {
        g.setColour (c.withAlpha (0.7f * alpha));
        g.drawRoundedRectangle (r, radius, 1.0f);
    }

    // Colour dot: filled when selected, ring when not, so state never depends on colour alone.
    auto dot = juce::Rectangle<float> (12.0f, r.getCentreY() - 4.0f, 8.0f, 8.0f);
    g.setColour (c.withMultipliedAlpha (alpha));
    if (on) g.fillEllipse (dot);
    else    g.drawEllipse (dot.reduced (0.6f), 1.2f);

    g.setColour ((on ? Style::label : Style::secondary).withMultipliedAlpha (alpha));
    g.setFont (Style::body());
    g.drawText (getButtonText(), getLocalBounds().withTrimmedLeft (26).withTrimmedRight (8),
                juce::Justification::centredLeft);
}

//==============================================================================
void SegmentedControl::paint (juce::Graphics& g)
{
    auto r = getLocalBounds().toFloat();
    g.setColour (Style::cardHover);
    g.fillRoundedRectangle (r, 7.0f);

    const float w = r.getWidth() / (float) labels.size();
    for (int i = 0; i < labels.size(); ++i)
    {
        auto seg = juce::Rectangle<float> (r.getX() + w * (float) i, r.getY(), w, r.getHeight());
        if (i == selected)
        {
            g.setColour (Style::cardHover.brighter (0.3f));
            g.fillRoundedRectangle (seg.reduced (2.0f), 5.0f);
        }
        else if (i > 0 && i - 1 != selected)
        {
            g.setColour (Style::separator);
            g.fillRect (seg.getX(), seg.getY() + 6.0f, 0.5f, seg.getHeight() - 12.0f);
        }
        g.setColour (i == selected ? Style::label : Style::secondary);
        g.setFont (i == selected ? Style::bodyBold() : Style::body());
        g.drawText (labels[i], seg, juce::Justification::centred);
    }
    if (hasKeyboardFocus (false))
    {
        g.setColour (Style::accent.withAlpha (0.6f));
        g.drawRoundedRectangle (r.reduced (0.5f), 7.0f, 2.0f);
    }
}

void SegmentedControl::mouseUp (const juce::MouseEvent& e)
{
    int i = juce::jlimit (0, labels.size() - 1, e.x * labels.size() / juce::jmax (1, getWidth()));
    if (i != selected && isEnabled())
    {
        setSelected (i);
        if (onChange) onChange (i);
    }
}

bool SegmentedControl::keyPressed (const juce::KeyPress& k)
{
    int i = selected;
    if (k.isKeyCode (juce::KeyPress::leftKey))  i = juce::jmax (0, i - 1);
    else if (k.isKeyCode (juce::KeyPress::rightKey)) i = juce::jmin (labels.size() - 1, i + 1);
    else return false;
    if (i != selected) { setSelected (i); if (onChange) onChange (i); }
    return true;
}

//==============================================================================
StemSplitEditor::StemSplitEditor (StemSplitProcessor& p)
    : AudioProcessorEditor (&p), processor (p)
{
    setLookAndFeel (&lnf);

    // Which stems to make
    for (int i = 0; i < Stems::numTypes; ++i)
    {
        auto* chip = chips.add (new StemChip ((Stems::Type) i));
        chip->setToggleState (Stems::has (processor.getStemMask(), (Stems::Type) i), juce::dontSendNotification);
        chip->onClick = [this]
        {
            int mask = 0;
            for (auto* c : chips)
                if (c->getToggleState())
                    mask |= Stems::bit (c->type);
            processor.setStemMask (mask);
            syncPresetBox();
            updateControls();
        };
        addAndMakeVisible (chip);
    }

    modeControl.setTooltip (u8 ("Band: Pop/Rock-Modelle. Orchester: experimentelles Modell f\xc3\xbcr Instrumentengruppen, braucht ca. 7 GB RAM. "
                                "DeFormer: neues Modell von Meta, 12 Stems in einem Durchgang (experimentell, nur nicht-kommerziell). "
                                "Nur MIDI: den ganzen Track ohne Trennen direkt in MIDI umwandeln."));
    modeControl.onChange = [this] (int i)
    {
        if (! hasError)
            status.clear();
        setMode (i);
    };
    addAndMakeVisible (modeControl);

    presetBox.onChange = [this] { applyPreset (presetBox.getSelectedId()); };
    addAndMakeVisible (presetBox);

    qualityBox.addItem ("Schnell", 2);
    qualityBox.addItem ("Ausgewogen", 4);
    qualityBox.addItem ("Hoch", 8);
    qualityBox.addItem ("Maximal", 16);
    qualityBox.setSelectedId (processor.getOverlap(), juce::dontSendNotification);
    if (qualityBox.getSelectedId() == 0)
        qualityBox.setSelectedId (8, juce::dontSendNotification);
    qualityBox.setTooltip (u8 ("Overlap 2 / 4 / 8 / 16. H\xc3\xb6her klingt sauberer, dauert aber l\xc3\xa4nger. Standard: Hoch (8)."));
    qualityBox.onChange = [this] { processor.setOverlap (qualityBox.getSelectedId()); };
    addAndMakeVisible (qualityBox);

    midiCleanBox.addItem ("MIDI: roh", 1);
    midiCleanBox.addItem ("MIDI: bereinigt", 2);
    midiCleanBox.addItem ("MIDI: stark bereinigt", 3);
    midiCleanBox.setSelectedId (processor.getMidiClean() + 1, juce::dontSendNotification);
    midiCleanBox.setTooltip (u8 ("Bereinigt: lange T\xc3\xb6ne, die in viele kurze Anschl\xc3\xa4ge zerhackt wurden, werden wieder zu einem Ton. "
                                 "Echte Tonwiederholungen bleiben. Stark: zus\xc3\xa4tzlich Oktav-Geisternoten und Mini-Noten entfernen. "
                                 "Bereits erzeugte MIDI-Dateien werden neu berechnet."));
    midiCleanBox.onChange = [this]
    {
        processor.setMidiClean (midiCleanBox.getSelectedId() - 1);
        for (auto& f : processor.getStems())
            if (processor.midi.getState (f) == MidiConverter::State::done
                || processor.midi.getState (f) == MidiConverter::State::failed)
                processor.convertToMidi (f);
    };
    addAndMakeVisible (midiCleanBox);

    densityBox.addItem ("Noten: wenige", 1);
    densityBox.addItem ("Noten: normal", 2);
    densityBox.addItem ("Noten: viele", 3);
    densityBox.setSelectedId (processor.getMidiDensity() + 1, juce::dontSendNotification);
    densityBox.setTooltip (u8 ("Wie empfindlich die Notenerkennung ist. Wenige: nur deutliche Noten. "
                               "Viele: auch leise Noten, dafür mehr Fehler. Eine fertige MIDI-Datei wird neu berechnet."));
    densityBox.onChange = [this]
    {
        processor.setMidiDensity (densityBox.getSelectedId() - 1);
        for (auto& f : processor.getStems())
            if (processor.isWholeTrack (f)
                && (processor.midi.getState (f) == MidiConverter::State::done
                    || processor.midi.getState (f) == MidiConverter::State::failed))
                processor.convertToMidi (f);
    };
    addChildComponent (densityBox);

    separateButton.getProperties().set ("bold", true);
    separateButton.onClick = [this]
    {
        if (midiOnly() && ! isRunning())
        {
            hasError = false;
            status.clear();
            processor.startWholeTrackMidi();
            rebuildStemViews();
        }
        else if (isRunning())
            processor.cancelSeparation();
        else
        {
            hasError = false;
            processor.startSeparation();
        }
        updateControls();
    };
    addAndMakeVisible (separateButton);

    finderButton.onClick = [this]
    {
        auto stems = processor.getStems();
        if (! stems.isEmpty() && processor.isWholeTrack (stems.getFirst())
            && processor.midi.midiFileFor (stems.getFirst()).existsAsFile())
            processor.midi.midiFileFor (stems.getFirst()).revealToUser();
        else if (! stems.isEmpty())
            stems.getFirst().revealToUser();
        else
        {
            Backend::outputRoot().createDirectory();
            Backend::outputRoot().revealToUser();
        }
    };
    addAndMakeVisible (finderButton);

    if (! Backend::launcher().existsAsFile())
    {
        status = "Backend nicht installiert. Bitte scripts/install-backend-mac.sh einmal im Terminal starten.";
        hasError = true;
    }

    stemViewport.setViewedComponent (&stemList, false);
    stemViewport.setScrollBarsShown (true, false);
    stemViewport.setScrollBarThickness (8);
    stemViewport.getVerticalScrollBar().setColour (juce::ScrollBar::thumbColourId, Style::tertiary);
    addAndMakeVisible (stemViewport);

    setSize (640, 330 + 8 * rowHeight + 28);
    setMode (processor.isMidiOnlyMode() ? midiModeIndex : (int) processor.getEngine());
    rebuildStemViews();
    updateControls();
    startTimerHz (30);
}

StemSplitEditor::~StemSplitEditor()
{
    stopTimer();
    setLookAndFeel (nullptr);
}

bool StemSplitEditor::isRunning() const
{
    return processor.getJob().getState() == SeparatorJob::State::running;
}

bool StemSplitEditor::wholeTrackBusy() const
{
    for (auto& f : processor.getStems())
        if (processor.isWholeTrack (f))
        {
            auto st = processor.midi.getState (f);
            return st == MidiConverter::State::queued || st == MidiConverter::State::running;
        }
    return false;
}

juce::String StemSplitEditor::mainButtonText() const
{
    if (isRunning())
        return "Abbrechen";
    return midiOnly() ? "In MIDI umwandeln" : "Stems trennen";
}

//==============================================================================
void StemSplitEditor::paint (juce::Graphics& g)
{
    g.fillAll (Style::window);

    // Header (same structure as the other plugins): icon tile, name, subtitle
    const auto tile = juce::Rectangle<float> (20.0f, 13.0f, 30.0f, 30.0f);
    g.setColour (Style::cardHover);
    g.fillRoundedRectangle (tile, 8.0f);
    for (int i = 0; i < 4; ++i)
    {
        g.setColour (Stems::colour ((Stems::Type) i));
        g.fillRoundedRectangle (tile.getX() + 7.0f, tile.getY() + 8.0f + (float) i * 4.0f, (float) (16 - i * 3), 2.4f, 1.2f);
    }
    g.setColour (Style::label);
    g.setFont (Style::title());
    g.drawText ("StemSplit", 60, 10, 200, 20, juce::Justification::centredLeft);
    g.setColour (Style::secondary);
    g.setFont (Style::small());
    g.drawText (u8 ("Trennt Songs in Stems \u00b7 auch als MIDI"), 60, 30, 260, 14, juce::Justification::centredLeft);

    // Drop zone
    {
        auto dz = dropZone().toFloat();
        const bool active = dragHover || dropHover;
        g.setColour (dragHover ? Style::accent.withAlpha (0.16f) : (dropHover ? Style::cardHover : Style::card));
        g.fillRoundedRectangle (dz, Style::cardRadius);

        auto in = processor.getInputFile();
        const bool hasFile = in.existsAsFile();
        if (! hasFile || dragHover)
        {
            juce::Path outline, dashed;
            outline.addRoundedRectangle (dz.reduced (1.0f), Style::cardRadius);
            const float dashes[] = { 5.0f, 4.0f };
            juce::PathStrokeType (1.2f).createDashedStroke (dashed, outline, dashes, 2);
            g.setColour (dragHover ? Style::accent : Style::tertiary);
            g.fillPath (dashed);
        }

        // waveform glyph
        auto icon = juce::Rectangle<float> (dz.getX() + 18.0f, dz.getCentreY() - 14.0f, 28.0f, 28.0f);
        g.setColour (active ? Style::accent : Style::secondary);
        const float bars[] = { 0.35f, 0.7f, 1.0f, 0.55f, 0.8f, 0.4f };
        for (int i = 0; i < 6; ++i)
        {
            float h = icon.getHeight() * bars[i];
            g.fillRoundedRectangle (icon.getX() + (float) i * 5.0f, icon.getCentreY() - h / 2.0f, 2.4f, h, 1.2f);
        }

        auto text = dropZone().withTrimmedLeft (62).withTrimmedRight (16);
        g.setColour (Style::label);
        g.setFont (Style::bodyBold());
        g.drawText (hasFile ? in.getFileName() : juce::String ("Song hierher ziehen"),
                    text.withTrimmedBottom (text.getHeight() / 2).withTrimmedTop (6),
                    juce::Justification::bottomLeft, true);
        g.setColour (Style::secondary);
        g.setFont (Style::small());
        g.drawText (hasFile ? u8 ("Andere Datei ziehen oder klicken zum Ausw\xc3\xa4hlen")
                            : u8 ("oder klicken zum Ausw\xc3\xa4hlen  \xc2\xb7  WAV, AIFF, MP3, FLAC, M4A"),
                    text.withTrimmedTop (text.getHeight() / 2 + 2), juce::Justification::topLeft, true);
    }

    // Section header
    g.setColour (Style::label);
    g.setFont (Style::bodyBold());
    g.drawText (midiOnly() ? u8 ("Ganzer Track \xe2\x86\x92 MIDI")
                           : (processor.isOrchestraMode() ? juce::String ("Instrumentengruppen")
                              : processor.getEngine() == Stems::deformer ? juce::String ("Stems (DeFormer)") : juce::String ("Stems")),
                22, 134, 200, 26, juce::Justification::centredLeft);
    if (midiOnly())
    {
        g.setColour (Style::secondary);
        g.setFont (Style::small());
        g.drawFittedText (u8 ("Kein Trennen: der ganze Track wird direkt in Noten umgewandelt. "
                              "Am besten f\xc3\xbcr Solo-Instrumente, Klavier oder kleine Besetzungen."),
                          juce::Rectangle<int> (22, 166, getWidth() - 44, 26), juce::Justification::centredLeft, 2);
    }

    // Progress + status
    auto statusArea = juce::Rectangle<int> (20, statusY, getWidth() - 40, 28);
    if (isRunning())
    {
        auto track = statusArea.removeFromTop (4).toFloat();
        g.setColour (Style::cardHover);
        g.fillRoundedRectangle (track, 2.0f);
        g.setColour (Style::accent);
        if (progress >= 0.0)
            g.fillRoundedRectangle (track.withWidth (juce::jmax (4.0f, track.getWidth() * (float) progress)), 2.0f);
        else
        {
            // indeterminate: a short segment sliding across
            auto w = track.getWidth() * 0.25f;
            auto x = track.getX() + (track.getWidth() - w) * (0.5f + 0.5f * std::sin (spinnerPhase));
            g.fillRoundedRectangle (x, track.getY(), w, track.getHeight(), 2.0f);
        }
        statusArea.removeFromTop (6);
    }
    else
        statusArea.removeFromTop (4);

    if (status.isNotEmpty())
    {
        g.setColour (hasError ? Style::danger : Style::secondary);
        g.setFont (Style::small());
        g.drawText (status, statusArea, juce::Justification::centredLeft, true);
    }

    // Stem list card
    auto card = listCard().toFloat();
    g.setColour (Style::card);
    g.fillRoundedRectangle (card, Style::cardRadius);

    if (stemViews.isEmpty())
    {
        auto r = listCard();
        g.setColour (Style::secondary);
        g.setFont (Style::body());
        g.drawText (midiOnly() ? "Noch keine MIDI-Datei" : "Noch keine Stems",
                    r.withTrimmedBottom (r.getHeight() / 2).withTrimmedTop (4), juce::Justification::centredBottom);
        g.setColour (Style::tertiary);
        g.setFont (Style::small());
        g.drawText (midiOnly() ? u8 ("Song oben ablegen und \xe2\x80\x9eIn MIDI umwandeln\xe2\x80\x9c klicken.")
                               : u8 ("Song oben ablegen, Stems ausw\xc3\xa4hlen und \xe2\x80\x9eStems trennen\xe2\x80\x9c klicken."),
                    r.withTrimmedTop (r.getHeight() / 2 + 6), juce::Justification::centredTop);
    }
}

void StemSplitEditor::resized()
{
    modeControl.setBounds (getWidth() - 20 - 360, 16, 360, 24);
    presetBox.setBounds (getWidth() - 20 - 210, 134, 210, 26);
    densityBox.setBounds (presetBox.getBounds().withLeft (presetBox.getRight() - 170));

    // Chips of the current mode: flow left to right, wrap if needed
    int x = 20, y = 166;
    for (auto t : Stems::typesFor (processor.getEngine()))
    {
        if (midiOnly())
            break;
        auto* c = chips[(int) t];
        int w = c->idealWidth();
        if (x + w > getWidth() - 20)
        {
            x = 20;
            y += 32;
        }
        c->setBounds (x, y, w, 26);
        x += w + 6;
    }

    // Action row
    auto row = juce::Rectangle<int> (20, y + 26 + 16, getWidth() - 40, 28);
    separateButton.setBounds (row.removeFromLeft (150));
    row.removeFromLeft (8);
    finderButton.setBounds (row.removeFromLeft (124));
    if (! midiOnly())
    {
        qualityBox.setBounds (row.removeFromRight (130));
        row.removeFromRight (8);
    }
    midiCleanBox.setBounds (row.removeFromRight (164));

    statusY = row.getBottom() + 10;
    listY = statusY + 30;

    // More stems than fit (DeFormer makes up to 12): the list scrolls.
    auto list = listCard().reduced (0, 4);
    stemViewport.setBounds (list);
    const int contentHeight = stemViews.size() * rowHeight;
    const bool scrolls = contentHeight > list.getHeight();
    stemList.setSize (list.getWidth() - (scrolls ? stemViewport.getScrollBarThickness() : 0), contentHeight);
    for (int i = 0; i < stemViews.size(); ++i)
    {
        stemViews[i]->setBounds (0, i * rowHeight, stemList.getWidth(), rowHeight);
        stemViews[i]->drawSeparator = i < stemViews.size() - 1;
    }
    repaint();
}

void StemSplitEditor::setMode (int mode)
{
    const bool midi = mode == midiModeIndex;
    processor.setMidiOnlyMode (midi);
    if (! midi)
        processor.setEngine ((Stems::Engine) juce::jlimit (0, Stems::numEngines - 1, mode));
    const auto engine = processor.getEngine();
    modeControl.setSelected (mode);

    presetBox.setVisible (! midi);
    qualityBox.setVisible (! midi);
    densityBox.setVisible (midi);

    // chips[i] always has type i; show only the current mode's chips
    auto types = Stems::typesFor (engine);
    for (auto* c : chips)
    {
        c->setVisible (! midi && types.contains (c->type));
        c->setToggleState (Stems::has (processor.getStemMask(), c->type), juce::dontSendNotification);
        c->setTooltip (engine == Stems::deformer  ? "Meta DeFormer (experimentell, nicht-kommerzielle Lizenz)"
                     : engine == Stems::orchestra ? "MVSep Mega 53 (experimentell)"
                     : Stems::fromVocalModel (c->type) ? "Band: Mel-Band Roformer FV4" : "Band: BS-Roformer SW");
    }

    presetBox.clear (juce::dontSendNotification);
    int id = 1;
    for (auto& p : presetsFor (engine))
        presetBox.addItem (u8 (p.name), id++);
    presetBox.addSeparator();
    presetBox.addItem ("Eigene Auswahl", presetCustom);
    presetBox.setItemEnabled (presetCustom, false);
    syncPresetBox();

    resized();
    updateControls();
}

void StemSplitEditor::mouseMove (const juce::MouseEvent& e)
{
    const bool over = dropZone().contains (e.getPosition()) && ! isRunning();
    if (over != dropHover)
    {
        dropHover = over;
        setMouseCursor (over ? juce::MouseCursor::PointingHandCursor : juce::MouseCursor::NormalCursor);
        repaint (dropZone());
    }
}

void StemSplitEditor::mouseExit (const juce::MouseEvent&)
{
    if (dropHover)
    {
        dropHover = false;
        repaint (dropZone());
    }
}

void StemSplitEditor::mouseUp (const juce::MouseEvent& e)
{
    if (dropZone().contains (e.getPosition()) && ! isRunning())
        chooseFile();
}

void StemSplitEditor::chooseFile()
{
    chooser = std::make_unique<juce::FileChooser> (u8 ("Song ausw\xc3\xa4hlen"), juce::File(),
                                                   "*.wav;*.aif;*.aiff;*.mp3;*.flac;*.m4a;*.ogg");
    chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
                          [this] (const juce::FileChooser& fc)
                          {
                              auto f = fc.getResult();
                              if (f.existsAsFile())
                              {
                                  processor.setInputFile (f);
                                  updateControls();
                                  repaint();
                              }
                          });
}

bool StemSplitEditor::isInterestedInFileDrag (const juce::StringArray& files)
{
    if (isRunning())
        return false;
    for (auto& f : files)
        if (juce::File (f).hasFileExtension (audioExtensions))
            return true;
    return false;
}

void StemSplitEditor::filesDropped (const juce::StringArray& files, int, int)
{
    dragHover = false;
    for (auto& f : files)
    {
        juce::File file (f);
        // Ignore our own stems being dropped back onto us (in "Nur MIDI" any audio file is fine,
        // e.g. a stem from an earlier session).
        if (file.hasFileExtension (audioExtensions) && (midiOnly() || ! processor.getStems().contains (file)))
        {
            processor.setInputFile (file);
            break;
        }
    }
    updateControls();
    repaint();
}

//==============================================================================
void StemSplitEditor::syncPresetBox()
{
    int id = presetCustom, i = 1;
    for (auto& p : presetsFor (processor.getEngine()))
    {
        if (p.mask == processor.getStemMask())
            id = i;
        ++i;
    }
    presetBox.setSelectedId (id, juce::dontSendNotification);
}

void StemSplitEditor::applyPreset (int id)
{
    auto presets = presetsFor (processor.getEngine());
    if (id < 1 || id > (int) presets.size())
        return;
    auto mask = presets[(size_t) id - 1].mask;
    processor.setStemMask (mask);
    for (auto* c : chips)
        c->setToggleState (Stems::has (mask, c->type), juce::dontSendNotification);
    updateControls();
}

void StemSplitEditor::updateControls()
{
    const bool running = isRunning();
    const bool hasInput = processor.getInputFile().existsAsFile();
    const bool canStart = midiOnly() ? hasInput && ! wholeTrackBusy()
                                     : hasInput && processor.getStemMask() != 0;

    separateButton.setButtonText (mainButtonText());
    separateButton.setColour (juce::TextButton::buttonColourId, running ? Style::cardHover : Style::accent);
    separateButton.setEnabled (running || canStart);

    if (! running && ! midiOnly() && processor.getStemMask() == 0)
        separateButton.setTooltip (u8 ("Mindestens einen Stem ausw\xc3\xa4hlen"));
    else
        separateButton.setTooltip ({});

    finderButton.setColour (juce::TextButton::buttonColourId, Style::cardHover);
    for (auto* c : chips) c->setEnabled (! running);
    modeControl.setEnabled (! running);
    presetBox.setEnabled (! running);
    qualityBox.setEnabled (! running);
    repaint();
}

void StemSplitEditor::rebuildStemViews()
{
    stemViews.clear();
    for (auto& f : processor.getStems())
        stemList.addAndMakeVisible (stemViews.add (new StemView (processor, f, thumbCache)));
    resized();
    repaint();
}

void StemSplitEditor::timerCallback()
{
    auto& job = processor.getJob();
    auto state = job.getState();
    const bool running = state == SeparatorJob::State::running;

    if (midiOnly() && ! running)
    {
        // Status line for the whole-track conversion
        juce::String text;
        bool err = false;
        for (auto& f : processor.getStems())
            if (processor.isWholeTrack (f))
            {
                auto st = processor.midi.getState (f);
                if (st == MidiConverter::State::queued || st == MidiConverter::State::running)
                    text = u8 ("Wandle den ganzen Track in MIDI um \xe2\x80\xa6 ")
                           + juce::String (juce::roundToInt (processor.midi.getProgress (f) * 100.0)) + " %";
                else if (st == MidiConverter::State::done)
                    text = u8 ("Fertig: den MIDI-Knopf auf eine Instrumentenspur ziehen.");
                else if (st == MidiConverter::State::failed)
                {
                    text = processor.midi.getError (f);
                    if (text == "Keine Noten erkannt.")
                        text += u8 (" Versuch es mit \xe2\x80\x9eNoten: viele\xe2\x80\x9c.");
                    err = true;
                }
            }
        if (text.isNotEmpty() && (text != status || err != hasError))
        {
            status = text;
            hasError = err;
            repaint();
        }
    }
    else if (state != SeparatorJob::State::idle)
    {
        auto text = job.getStatusText();
        bool err = state == SeparatorJob::State::failed;
        if (text != status || err != hasError)
        {
            status = text;
            hasError = err;
            repaint();
        }
    }

    if (running)
    {
        progress = job.getProgress();
        spinnerPhase += 0.12f;
        repaint (0, statusY - 4, getWidth(), 36);
    }

    if (processor.pollJob())
        rebuildStemViews();

    const bool busy = wholeTrackBusy();
    if (separateButton.getButtonText() != mainButtonText() || busy != lastWholeTrackBusy)
        updateControls();
    lastWholeTrackBusy = busy;

    for (auto* v : stemViews)
        v->tick();
}
