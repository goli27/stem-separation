// Renders the editor into a PNG for visual checks without a host:
//   StemSplitSnapshot out.png [midi|midi-run|orchestra|deformer|deformer-run [audio-file]]
//   "midi" opens the "Nur MIDI" mode, "midi-run" also converts the file first (needs the backend).
//   "deformer-run" separates the file with DeFormer first (needs the backend).
#include "../Source/PluginProcessor.h"

int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI gui;
    StemSplitProcessor proc;
    const juce::String mode (argc > 2 ? argv[2] : "");
    if (mode.startsWith ("midi"))
        proc.setMidiOnlyMode (true);
    if (mode.startsWith ("orchestra"))
        proc.setEngine (Stems::orchestra);
    if (mode.startsWith ("deformer"))
        proc.setEngine (Stems::deformer);
    if (argc > 3)
        proc.setInputFile (juce::File (juce::String::fromUTF8 (argv[3])));
    if (mode.endsWith ("-run") && ! mode.startsWith ("midi"))
    {
        proc.startSeparation();
        for (int i = 0; i < 3000 && proc.getJob().getState() == SeparatorJob::State::running; ++i)
            juce::Thread::sleep (200);
        proc.pollJob();
        std::cout << "Job: " << proc.getJob().getStatusText() << std::endl;
        for (auto& f : proc.getStems())
            std::cout << "  " << f.getFullPathName() << std::endl;
    }
    if (mode == "midi-run")
    {
        proc.startWholeTrackMidi();
        auto f = proc.getInputFile();
        for (int i = 0; i < 600; ++i)
        {
            auto st = proc.midi.getState (f);
            if (st == MidiConverter::State::done || st == MidiConverter::State::failed)
                break;
            juce::Thread::sleep (200);
        }
        std::cout << "MIDI: " << proc.midi.midiFileFor (f).getFullPathName()
                  << " " << proc.midi.getError (f) << std::endl;
    }
    std::unique_ptr<juce::AudioProcessorEditor> ed (proc.createEditor());
    juce::MessageManager::getInstance()->runDispatchLoopUntil (300);
    auto img = ed->createComponentSnapshot (ed->getLocalBounds(), true, 2.0f);
    juce::File out (juce::File::getCurrentWorkingDirectory().getChildFile (argc > 1 ? argv[1] : "snapshot.png"));
    out.deleteFile();
    juce::FileOutputStream os (out);
    juce::PNGImageFormat().writeImageToStream (img, os);
    ed.reset();
    return 0;
}
