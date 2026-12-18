#include "SeparatorJob.h"
#include "Backend.h"

SeparatorJob::SeparatorJob() : juce::Thread ("StemSplit separator") {}

SeparatorJob::~SeparatorJob()
{
    cancel();
    stopThread (5000);
}

void SeparatorJob::start (const juce::File& input, int overlapToUse)
{
    cancel();
    stopThread (5000);

    inputFile = input;
    overlap = juce::jlimit (2, 50, overlapToUse);
    cancelRequested = false;
    progress = -1.0;
    {
        const juce::ScopedLock sl (lock);
        results.clear();
        logTail.clear();
    }
    state = State::running;
    setStatus ("Starte...");
    startThread();
}

void SeparatorJob::cancel()
{
    cancelRequested = true;
    const juce::ScopedLock sl (lock);
    if (process != nullptr)
        process->kill();
}

juce::String SeparatorJob::getStatusText() const
{
    const juce::ScopedLock sl (lock);
    return status;
}

juce::Array<juce::File> SeparatorJob::getResults() const
{
    const juce::ScopedLock sl (lock);
    return results;
}

void SeparatorJob::setStatus (const juce::String& s)
{
    const juce::ScopedLock sl (lock);
    status = s;
}

void SeparatorJob::parseOutput (const juce::String& chunk)
{
    {
        const juce::ScopedLock sl (lock);
        logTail = (logTail + chunk).getLastCharacters (4000);
    }

    // tqdm prints lines like " 42%|#####     | 21/50 [...]" separated by \r
    auto lines = juce::StringArray::fromTokens (chunk, "\r\n", {});
    for (int i = lines.size(); --i >= 0;)
    {
        auto& line = lines.getReference (i);
        auto pct = line.indexOf ("%|");
        const bool isDownload = line.contains ("iB");   // model download bars use byte units
        if (isDownload && pct > 0)
        {
            setStatus ("Lade Modell herunter (nur beim ersten Mal)... "
                       + juce::String (line.substring (juce::jmax (0, pct - 3), pct).trim().getIntValue()) + "%");
            return;
        }
        if (pct > 0)
        {
            int start = pct;
            while (start > 0 && juce::CharacterFunctions::isDigit (line[start - 1]))
                --start;
            if (start < pct)
            {
                auto value = line.substring (start, pct).getIntValue();
                progress = (passIndex + value / 100.0) / numPasses;
                setStatus (passLabel + "... " + juce::String (value) + "%");
                return;
            }
        }
        if (line.containsIgnoreCase ("Downloading"))
        {
            setStatus ("Lade Modell herunter (nur beim ersten Mal)...");
            return;
        }
        if (line.containsIgnoreCase ("Loading model"))
        {
            setStatus (passLabel + ": lade Modell...");
            return;
        }
    }
}

bool SeparatorJob::runPass (const juce::String& model, const juce::File& outDir, const juce::StringArray& extraArgs)
{
    auto launcher = Backend::launcher();

    juce::StringArray args;
   #if ! JUCE_WINDOWS
    args.add (launcher.getFullPathName());
   #endif
    args.add (inputFile.getFullPathName());
    args.addArray ({ "-m", model,
                     "--model_file_dir", Backend::modelDir().getFullPathName(),
                     "--output_dir", outDir.getFullPathName(),
                     "--output_format", "WAV",
                     "--mdxc_overlap", juce::String (overlap) });
    args.addArray (extraArgs);

    auto proc = std::make_unique<juce::ChildProcess>();
    bool started = false;

   #if JUCE_WINDOWS
    // .cmd files must go through cmd.exe; /s + outer quotes keep inner quoting intact.
    juce::String cmdLine = "cmd.exe /s /c \"" + launcher.getFullPathName().quoted();
    for (auto& a : args)
        cmdLine << " " << a.quoted();
    cmdLine << "\"";
    started = proc->start (cmdLine, juce::ChildProcess::wantStdOut | juce::ChildProcess::wantStdErr);
   #else
    started = proc->start (args, juce::ChildProcess::wantStdOut | juce::ChildProcess::wantStdErr);
   #endif

    if (! started)
    {
        setStatus ("Konnte das Backend nicht starten.");
        return false;
    }

    juce::ChildProcess* p = proc.get();
    {
        const juce::ScopedLock sl (lock);
        process = std::move (proc);
    }
    setStatus (passLabel + ": lade Modell...");

    char buffer[2048];
    for (;;)
    {
        auto n = p->readProcessOutput (buffer, sizeof (buffer));
        if (n <= 0)
            break;
        parseOutput (juce::String::fromUTF8 (buffer, n));
        if (threadShouldExit() || cancelRequested)
            break;
    }

    const juce::ScopedLock sl (lock);
    if (cancelRequested)
        process->kill();
    else
        process->waitForProcessToFinish (10000);
    auto exitCode = process->getExitCode();
    process.reset();
    return exitCode == 0 && ! cancelRequested;
}

void SeparatorJob::run()
{
    if (! Backend::launcher().existsAsFile())
    {
        setStatus ("Backend fehlt. Bitte zuerst das Install-Script ausfuehren (siehe README).");
        state = State::failed;
        return;
    }

    const auto baseName = inputFile.getFileNameWithoutExtension();
    auto outDir = Backend::outputRoot().getNonexistentChildFile (baseName, {}, false);
    outDir.createDirectory();
    Backend::modelDir().createDirectory();

    auto failWithLog = [this]
    {
        juce::String tail;
        {
            const juce::ScopedLock sl (lock);
            tail = logTail;
        }
        auto lastLines = juce::StringArray::fromLines (tail.trim());
        lastLines.removeEmptyStrings();
        auto msg = lastLines.isEmpty() ? juce::String ("unbekannter Fehler") : lastLines[lastLines.size() - 1];
        setStatus ("Fehler: " + msg.substring (0, 200));
        state = State::failed;
    };

    // Pass 1: Gabox Mel-Band Roformer FV4 -> Vocals only.
    passIndex = 0;
    passLabel = "Vocals (Mel-Band Roformer FV4)";
    auto vocalsDir = outDir.getChildFile (".pass_vocals");
    vocalsDir.createDirectory();
    bool ok = runPass (Backend::vocalsModel, vocalsDir, { "--single_stem", "Vocals" });

    // Pass 2: BS-Roformer SW -> drums, bass, guitar, piano, other (its vocals are discarded).
    auto instDir = outDir.getChildFile (".pass_instruments");
    if (ok && ! cancelRequested)
    {
        passIndex = 1;
        passLabel = "Drums/Bass/Other (BS-Roformer SW)";
        instDir.createDirectory();
        ok = runPass (Backend::instrumentsModel, instDir, {});
    }

    if (cancelRequested)
    {
        outDir.deleteRecursively();
        setStatus ("Abgebrochen.");
        state = State::cancelled;
        return;
    }

    if (! ok)
    {
        failWithLog();
        return;
    }

    juce::Array<juce::File> stems;
    for (auto& f : collectAndRename (vocalsDir, baseName))
        if (f.getFileName().containsIgnoreCase ("vocal"))
            stems.add (f);
    for (auto& f : collectAndRename (instDir, baseName))
        if (! f.getFileName().containsIgnoreCase ("vocal"))
            stems.add (f);

    // Move the kept stems into the song folder and drop the temp folders.
    juce::Array<juce::File> finalStems;
    for (auto& f : stems)
    {
        auto target = outDir.getChildFile (f.getFileName());
        finalStems.add (f.moveFileTo (target) ? target : f);
    }
    vocalsDir.deleteRecursively();
    instDir.deleteRecursively();

    if (finalStems.isEmpty())
    {
        failWithLog();
        return;
    }

    {
        const juce::ScopedLock sl (lock);
        results = finalStems;
    }
    progress = 1.0;
    setStatus ("Fertig. Stems in die DAW ziehen.");
    state = State::finished;
}

juce::Array<juce::File> SeparatorJob::collectAndRename (const juce::File& dir, const juce::String& baseName)
{
    static const juce::StringArray order { "Vocals", "Drums", "Bass", "Guitar", "Piano", "Other" };

    juce::Array<juce::File> out;
    for (auto& f : dir.findChildFiles (juce::File::findFiles, false, "*.wav"))
    {
        // audio-separator names files like "Song_(Vocals)_model.wav"
        auto name = f.getFileNameWithoutExtension();
        juce::String stem = name.fromLastOccurrenceOf ("_(", false, false).upToFirstOccurrenceOf (")", false, false);
        if (stem.isEmpty())
            stem = name;
        stem = stem.substring (0, 1).toUpperCase() + stem.substring (1).toLowerCase();

        auto target = dir.getChildFile (baseName + " - " + stem + ".wav");
        out.add (f.moveFileTo (target) ? target : f);
    }

    auto rank = [] (const juce::File& f)
    {
        for (int i = 0; i < order.size(); ++i)
            if (f.getFileNameWithoutExtension().endsWithIgnoreCase (order[i]))
                return i;
        return order.size();
    };
    std::sort (out.begin(), out.end(), [&] (const juce::File& a, const juce::File& b) { return rank (a) < rank (b); });
    return out;
}
