#include "PluginProcessor.h"
#include "PluginEditor.h"
#include "Backend.h"

StemSplitProcessor::StemSplitProcessor()
    : AudioProcessor (BusesProperties()
                        .withInput  ("Input",  juce::AudioChannelSet::stereo(), true)
                        .withOutput ("Output", juce::AudioChannelSet::stereo(), true))
{
    formatManager.registerBasicFormats();
}

StemSplitProcessor::~StemSplitProcessor()
{
    transport.setSource (nullptr);
}

bool StemSplitProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    auto out = layouts.getMainOutputChannelSet();
    if (out != juce::AudioChannelSet::stereo() && out != juce::AudioChannelSet::mono())
        return false;
    return layouts.getMainInputChannelSet().isDisabled() || layouts.getMainInputChannelSet() == out;
}

void StemSplitProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    transport.prepareToPlay (samplesPerBlock, sampleRate);
    previewBuffer.setSize (2, samplesPerBlock);
}

void StemSplitProcessor::releaseResources()
{
    transport.releaseResources();
}

void StemSplitProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;

    // Input passes through untouched; the stem preview is mixed on top.
    for (int ch = getTotalNumInputChannels(); ch < getTotalNumOutputChannels(); ++ch)
        buffer.clear (ch, 0, buffer.getNumSamples());

    if (! transport.isPlaying())
        return;

    const int n = buffer.getNumSamples();
    if (previewBuffer.getNumSamples() < n)
        return; // host gave us a larger block than announced; skip preview this block

    juce::AudioSourceChannelInfo info (&previewBuffer, 0, n);
    previewBuffer.clear (0, n);
    transport.getNextAudioBlock (info);

    for (int ch = 0; ch < buffer.getNumChannels(); ++ch)
        buffer.addFrom (ch, 0, previewBuffer, juce::jmin (ch, previewBuffer.getNumChannels() - 1), 0, n);
}

void StemSplitProcessor::startSeparation()
{
    stopPreview();
    if (inputFile.existsAsFile() && getStemMask() != 0)
        job.start (inputFile, overlap, getStemMask(), engine);
}

void StemSplitProcessor::startWholeTrackMidi()
{
    stopPreview();
    if (! inputFile.existsAsFile())
        return;

    const auto base = inputFile.getFileNameWithoutExtension();
    auto outDir = Backend::outputRoot().getNonexistentChildFile (base, {}, false);
    outDir.createDirectory();

    wholeTrack = inputFile;
    midi.setOutput (wholeTrack, outDir.getChildFile (base + " - MIDI.mid"));
    stems = { wholeTrack };
    convertToMidi (wholeTrack);
}

void StemSplitProcessor::convertToMidi (const juce::File& f)
{
    midi.convert (f, midiClean, isWholeTrack (f) ? midiDensity : 1);
}

bool StemSplitProcessor::pollJob()
{
    auto st = job.getState();
    bool changed = false;
    if (st != lastJobState && st == SeparatorJob::State::finished)
    {
        stems = job.getResults();
        changed = true;
    }
    lastJobState = st;
    return changed;
}

void StemSplitProcessor::togglePreview (const juce::File& f)
{
    if (previewFile == f && transport.isPlaying())
    {
        stopPreview();
        return;
    }

    stopPreview();
    if (auto* reader = formatManager.createReaderFor (f))
    {
        auto newSource = std::make_unique<juce::AudioFormatReaderSource> (reader, true);
        transport.setSource (newSource.get(), 0, nullptr, reader->sampleRate, 2);
        readerSource = std::move (newSource);
        previewFile = f;
        transport.setPosition (0.0);
        transport.start();
    }
}

void StemSplitProcessor::stopPreview()
{
    transport.stop();
    transport.setSource (nullptr);
    readerSource.reset();
    previewFile = juce::File();
}

double StemSplitProcessor::getPreviewPosition() const
{
    auto len = transport.getLengthInSeconds();
    return len > 0.0 ? transport.getCurrentPosition() / len : 0.0;
}

void StemSplitProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    juce::XmlElement xml ("StemSplit");
    xml.setAttribute ("input", inputFile.getFullPathName());
    xml.setAttribute ("overlap", overlap);
    xml.setAttribute ("stems", masks[Stems::band]);
    xml.setAttribute ("orchestraStems", masks[Stems::orchestra]);
    xml.setAttribute ("deformerStems", masks[Stems::deformer]);
    xml.setAttribute ("orchestra", engine == Stems::orchestra);   // read by StemSplit 2.1 and older
    xml.setAttribute ("engine", (int) engine);
    xml.setAttribute ("midiClean", midiClean);
    xml.setAttribute ("midiDensity", midiDensity);
    xml.setAttribute ("midiOnly", midiOnlyMode);
    if (wholeTrack != juce::File())
    {
        xml.setAttribute ("wholeTrack", wholeTrack.getFullPathName());
        xml.setAttribute ("wholeTrackMidi", midi.midiFileFor (wholeTrack).getFullPathName());
    }
    for (auto& s : stems)
        xml.createNewChildElement ("Stem")->setAttribute ("path", s.getFullPathName());
    copyXmlToBinary (xml, destData);
}

void StemSplitProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    if (auto xml = getXmlFromBinary (data, sizeInBytes))
    {
        if (xml->hasTagName ("StemSplit"))
        {
            auto in = xml->getStringAttribute ("input");
            inputFile = in.isNotEmpty() ? juce::File (in) : juce::File();
            overlap = xml->getIntAttribute ("overlap", 8);
            masks[Stems::band] = xml->getIntAttribute ("stems", Stems::defaultMaskFor (Stems::band));
            masks[Stems::orchestra] = xml->getIntAttribute ("orchestraStems", Stems::defaultMaskFor (Stems::orchestra));
            masks[Stems::deformer] = xml->getIntAttribute ("deformerStems", Stems::defaultMaskFor (Stems::deformer));
            const int legacy = xml->getBoolAttribute ("orchestra", false) ? Stems::orchestra : Stems::band;
            engine = (Stems::Engine) juce::jlimit (0, Stems::numEngines - 1, xml->getIntAttribute ("engine", legacy));
            midiClean = xml->getIntAttribute ("midiClean", 1);
            midiDensity = xml->getIntAttribute ("midiDensity", 1);
            midiOnlyMode = xml->getBoolAttribute ("midiOnly", false);
            auto wt = xml->getStringAttribute ("wholeTrack");
            auto wtMidi = xml->getStringAttribute ("wholeTrackMidi");
            wholeTrack = wt.isNotEmpty() ? juce::File (wt) : juce::File();
            if (wholeTrack != juce::File() && wtMidi.isNotEmpty())
                midi.setOutput (wholeTrack, juce::File (wtMidi));
            stems.clear();
            for (auto* e : xml->getChildWithTagNameIterator ("Stem"))
            {
                juce::File f (e->getStringAttribute ("path"));
                if (f.existsAsFile())
                    stems.add (f);
            }
        }
    }
}

juce::AudioProcessorEditor* StemSplitProcessor::createEditor()
{
    return new StemSplitEditor (*this);
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new StemSplitProcessor();
}
