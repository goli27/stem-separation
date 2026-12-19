#include "MidiConverter.h"
#include "Backend.h"

MidiConverter::MidiConverter() : juce::Thread ("StemSplit MIDI")
{
    startThread();
}

MidiConverter::~MidiConverter()
{
    signalThreadShouldExit();
    {
        const juce::ScopedLock sl (lock);
        if (process != nullptr)
            process->kill();
    }
    wake.signal();
    stopThread (5000);
}

void MidiConverter::setOutput (const juce::File& audio, const juce::File& mid)
{
    const juce::ScopedLock sl (lock);
    outputs[audio.getFullPathName()] = mid;
}

juce::File MidiConverter::midiFileFor (const juce::File& wav) const
{
    const juce::ScopedLock sl (lock);
    auto it = outputs.find (wav.getFullPathName());
    return it != outputs.end() ? it->second : wav.withFileExtension ("mid");
}

void MidiConverter::convert (const juce::File& wav, int cleanLevel, int density)
{
    const juce::ScopedLock sl (lock);
    levels[wav.getFullPathName()] = cleanLevel;
    densities[wav.getFullPathName()] = density;
    auto& e = entries[wav.getFullPathName()];
    if (e.state == State::queued || e.state == State::running)
        return;
    e = Entry { State::queued, 0.0, {} };
    queue.add (wav.getFullPathName());
    wake.signal();
}

MidiConverter::State MidiConverter::getState (const juce::File& wav) const
{
    {
        const juce::ScopedLock sl (lock);
        auto it = entries.find (wav.getFullPathName());
        if (it != entries.end() && it->second.state != State::none)
            return it->second.state;
    }
    // Converted in an earlier session?
    return midiFileFor (wav).existsAsFile() ? State::done : State::none;
}

double MidiConverter::getProgress (const juce::File& wav) const
{
    const juce::ScopedLock sl (lock);
    auto it = entries.find (wav.getFullPathName());
    return it != entries.end() ? it->second.progress : 0.0;
}

juce::String MidiConverter::getError (const juce::File& wav) const
{
    const juce::ScopedLock sl (lock);
    auto it = entries.find (wav.getFullPathName());
    return it != entries.end() ? it->second.error : juce::String();
}

void MidiConverter::run()
{
    while (! threadShouldExit())
    {
        juce::String next;
        int level = 1, density = 1;
        {
            const juce::ScopedLock sl (lock);
            if (! queue.isEmpty())
            {
                next = queue[0];
                queue.remove (0);
                entries[next].state = State::running;
                level = levels[next];
                density = densities[next];
            }
        }
        if (next.isEmpty())
        {
            wake.wait (500);
            continue;
        }

        juce::File wav (next);
        bool ok = convertOne (wav, level, density);
        const juce::ScopedLock sl (lock);
        auto& e = entries[next];
        e.state = ok ? State::done : State::failed;
        e.progress = ok ? 1.0 : 0.0;
    }
}

bool MidiConverter::convertOne (const juce::File& wav, int cleanLevel, int density)
{
    auto setError = [this, &wav] (const juce::String& msg)
    {
        const juce::ScopedLock sl (lock);
        entries[wav.getFullPathName()].error = msg;
    };

    if (! Backend::midiLauncher().existsAsFile())
    {
        setError ("MIDI-Backend fehlt. Bitte scripts/install-backend-mac.sh erneut ausfuehren.");
        return false;
    }

    auto out = midiFileFor (wav);
    out.getParentDirectory().createDirectory();
    out.deleteFile();

    // Same steps as the "Nur MIDI" app: few / normal / many notes.
    const char* onset = density <= 0 ? "0.65" : (density == 1 ? "0.5" : "0.35");
    const char* frame = density <= 0 ? "0.4"  : (density == 1 ? "0.3" : "0.2");

    auto proc = std::make_unique<juce::ChildProcess>();
    if (! proc->start (juce::StringArray { Backend::midiLauncher().getFullPathName(),
                                           wav.getFullPathName(), out.getFullPathName(),
                                           "--clean", cleanLevel <= 0 ? "off" : (cleanLevel == 1 ? "normal" : "strong"),
                                           "--onset", onset, "--frame", frame },
                       juce::ChildProcess::wantStdOut | juce::ChildProcess::wantStdErr))
    {
        setError ("Konnte das MIDI-Backend nicht starten.");
        return false;
    }

    juce::ChildProcess* p = proc.get();
    {
        const juce::ScopedLock sl (lock);
        process = std::move (proc);
    }

    // Byte-wise: readProcessOutput blocks until its buffer is full.
    juce::String line, lastLine;
    char c = 0;
    while (! threadShouldExit() && p->readProcessOutput (&c, 1) == 1)
    {
        if (c == '\n' || c == '\r')
        {
            auto pct = line.indexOf ("%|");
            if (pct > 0)
            {
                const juce::ScopedLock sl (lock);
                entries[wav.getFullPathName()].progress = line.substring (0, pct).trim().getIntValue() / 100.0;
            }
            if (line.trim().isNotEmpty())
                lastLine = line.trim();
            line.clear();
        }
        else
            line += juce::String::charToString ((juce::juce_wchar) (unsigned char) c);
    }

    juce::uint32 exitCode;
    {
        const juce::ScopedLock sl (lock);
        if (threadShouldExit())
            process->kill();
        else
            process->waitForProcessToFinish (10000);
        exitCode = process->getExitCode();
        process.reset();
    }

    if (exitCode == 2)
    {
        out.deleteFile();
        setError ("Keine Noten erkannt.");
        return false;
    }
    if (exitCode != 0 || ! out.existsAsFile())
    {
        setError ("MIDI-Fehler: " + lastLine.substring (0, 160));
        return false;
    }
    return true;
}
