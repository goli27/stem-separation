#include "SeparatorJob.h"
#include "Backend.h"
#include "Stems.h"

SeparatorJob::SeparatorJob() : juce::Thread ("StemSplit separator") {}

SeparatorJob::~SeparatorJob()
{
    cancel();
    stopThread (5000);
}

void SeparatorJob::start (const juce::File& input, int overlapToUse, int mask, Stems::Engine engineToUse)
{
    stemMask = mask;
    engine = engineToUse;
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
                setStatus ("Trenne " + passLabel + " ... " + juce::String (value) + " %");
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
            setStatus ("Lade Modell (" + passLabel + ") ...");
            return;
        }
    }
}

bool SeparatorJob::runPass (const juce::String& model, const juce::File& outDir, const juce::StringArray& extraArgs)
{
    juce::StringArray args { Backend::launcher().getFullPathName(), inputFile.getFullPathName(),
                             "-m", model,
                             "--model_file_dir", Backend::modelDir().getFullPathName(),
                             "--output_dir", outDir.getFullPathName(),
                             "--output_format", "WAV",
                             "--mdxc_overlap", juce::String (overlap) };
    args.addArray (extraArgs);
    return runProcess (args);
}

bool SeparatorJob::runProcess (const juce::StringArray& args)
{
    auto proc = std::make_unique<juce::ChildProcess>();
    bool started = false;

    started = proc->start (args, juce::ChildProcess::wantStdOut | juce::ChildProcess::wantStdErr);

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
    setStatus ("Lade Modell (" + passLabel + ") ...");

    // ChildProcess::readProcessOutput uses fread, which blocks until the buffer is full.
    // Read byte by byte and hand over complete lines (\n or \r) so progress shows live.
    juce::MemoryOutputStream line;
    char c = 0;
    while (p->readProcessOutput (&c, 1) == 1)
    {
        line.writeByte (c);
        if (c == '\n' || c == '\r' || line.getDataSize() > 4096)
        {
            parseOutput (line.toUTF8());
            line.reset();
        }
        if (threadShouldExit() || cancelRequested)
            break;
    }
    if (line.getDataSize() > 0)
        parseOutput (line.toUTF8());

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
    const auto launcherFile = engine == Stems::orchestra ? Backend::orchestraLauncher()
                            : engine == Stems::deformer  ? Backend::deformerLauncher()
                                                         : Backend::launcher();
    if (! launcherFile.existsAsFile())
    {
        setStatus (juce::String ("Backend fehlt. Bitte scripts/install-backend-mac.sh im Terminal starten.")
                   + (engine == Stems::orchestra ? " (Orchester-Modus braucht die neue Version des Scripts.)"
                    : engine == Stems::deformer  ? " (DeFormer braucht die neue Version des Scripts.)" : ""));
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

    if (engine == Stems::orchestra)
    {
        runOrchestra (outDir, baseName, failWithLog);
        return;
    }
    if (engine == Stems::deformer)
    {
        runDeformer (outDir, baseName, failWithLog);
        return;
    }

    const bool wantsVocalModel = Stems::has (stemMask, Stems::vocals) || Stems::has (stemMask, Stems::instrumental);
    bool wantsInstrumentModel = false;
    for (auto t : { Stems::drums, Stems::bass, Stems::guitar, Stems::piano, Stems::other })
        wantsInstrumentModel = wantsInstrumentModel || Stems::has (stemMask, t);

    numPasses = (wantsVocalModel ? 1 : 0) + (wantsInstrumentModel ? 1 : 0);
    passIndex = 0;
    bool ok = numPasses > 0;

    // Pass 1: Gabox Mel-Band Roformer FV4 -> Vocals and/or Instrumental.
    auto vocalsDir = outDir.getChildFile (".pass_vocals");
    if (ok && wantsVocalModel)
    {
        passLabel = "Stimme";
        vocalsDir.createDirectory();
        juce::StringArray extra;
        if (! Stems::has (stemMask, Stems::instrumental))
            extra.addArray ({ "--single_stem", "Vocals" });
        else if (! Stems::has (stemMask, Stems::vocals))
            extra.addArray ({ "--single_stem", "Instrumental" });
        ok = runPass (Backend::vocalsModel, vocalsDir, extra);
        ++passIndex;
    }

    // Pass 2: BS-Roformer SW -> drums, bass, guitar, piano, other.
    auto instDir = outDir.getChildFile (".pass_instruments");
    if (ok && wantsInstrumentModel && ! cancelRequested)
    {
        passLabel = "Instrumente";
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

    // Keep only what was asked for. The SW model's own vocals are always dropped,
    // because FV4 is the better vocal model.
    juce::Array<juce::File> stems;
    for (auto& f : collectAndRename (vocalsDir, baseName))
    {
        auto t = Stems::typeFromFile (f);
        if (t >= 0 && Stems::fromVocalModel ((Stems::Type) t) && Stems::has (stemMask, (Stems::Type) t))
            stems.add (f);
    }
    for (auto& f : collectAndRename (instDir, baseName))
    {
        auto t = Stems::typeFromFile (f);
        if (t >= 0 && ! Stems::fromVocalModel ((Stems::Type) t) && Stems::has (stemMask, (Stems::Type) t))
            stems.add (f);
    }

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

    juce::Array<juce::File> out;
    for (auto& f : dir.findChildFiles (juce::File::findFiles, false, "*.wav"))
    {
        // audio-separator names files like "Song_(Vocals)_model.wav"
        auto name = f.getFileNameWithoutExtension();
        juce::String stem = name.fromLastOccurrenceOf ("_(", false, false).upToFirstOccurrenceOf (")", false, false);
        if (stem.isEmpty())
            stem = name;
        auto t = Stems::typeFromFile (juce::File ("/" + stem));
        stem = t >= 0 ? Stems::fileName ((Stems::Type) t)
                      : stem.substring (0, 1).toUpperCase() + stem.substring (1).toLowerCase();

        auto target = dir.getChildFile (baseName + " - " + stem + ".wav");
        out.add (f.moveFileTo (target) ? target : f);
    }

    auto rank = [] (const juce::File& f)
    {
        auto t = Stems::typeFromFile (f);
        return t < 0 ? (int) Stems::numTypes : t;
    };
    std::sort (out.begin(), out.end(), [&] (const juce::File& a, const juce::File& b) { return rank (a) < rank (b); });
    return out;
}

void SeparatorJob::runOrchestra (const juce::File& outDir, const juce::String& baseName, std::function<void()> failWithLog)
{
    juce::StringArray ids;
    for (int i = 0; i < Stems::numTypes; ++i)
        if (Stems::has (stemMask, (Stems::Type) i) && Stems::orchestraId ((Stems::Type) i).isNotEmpty())
            ids.add (Stems::orchestraId ((Stems::Type) i));

    numPasses = 1;
    passIndex = 0;
    passLabel = "Orchester";
    auto passDir = outDir.getChildFile (".pass_orchestra");
    passDir.createDirectory();

    // Mega 53 is large; overlap above 4 costs a lot of time for little gain.
    const bool ok = ! ids.isEmpty()
                 && runProcess ({ Backend::orchestraLauncher().getFullPathName(), inputFile.getFullPathName(),
                                  "--model_dir", Backend::modelDir().getFullPathName(),
                                  "--output_dir", passDir.getFullPathName(),
                                  "--stems", ids.joinIntoString (","),
                                  "--overlap", juce::String (juce::jmin (overlap, 4)) });

    finishSinglePass (passDir, outDir, baseName, ok, failWithLog);
}

void SeparatorJob::runDeformer (const juce::File& outDir, const juce::String& baseName, std::function<void()> failWithLog)
{
    juce::StringArray ids;
    for (int i = 0; i < Stems::numTypes; ++i)
        if (Stems::has (stemMask, (Stems::Type) i) && Stems::deformerId ((Stems::Type) i).isNotEmpty())
            ids.add (Stems::deformerId ((Stems::Type) i));

    numPasses = 1;
    passIndex = 0;
    passLabel = "DeFormer";
    auto passDir = outDir.getChildFile (".pass_deformer");
    passDir.createDirectory();

    // DeFormer works on 4 s windows and is slow on Apple Silicon (~45 s per window with DeFormer-S on an M1),
    // so keep the overlap low. Quality box Schnell / Ausgewogen + Hoch / Maximal -> 0 / 25 / 50 %.
    const double overlapFraction = overlap <= 2 ? 0.0 : overlap <= 8 ? 0.25 : 0.5;
    const bool ok = ! ids.isEmpty()
                 && runProcess ({ Backend::deformerLauncher().getFullPathName(), inputFile.getFullPathName(),
                                  "--model_dir", Backend::modelDir().getFullPathName(),
                                  "--output_dir", passDir.getFullPathName(),
                                  "--stems", ids.joinIntoString (","),
                                  "--overlap", juce::String (overlapFraction) });

    finishSinglePass (passDir, outDir, baseName, ok, failWithLog);
}

void SeparatorJob::finishSinglePass (const juce::File& passDir, const juce::File& outDir, const juce::String& baseName,
                                     bool ok, std::function<void()> failWithLog)
{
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

    juce::Array<juce::File> finalStems;
    for (auto& f : collectAndRename (passDir, baseName))
    {
        auto target = outDir.getChildFile (f.getFileName());
        finalStems.add (f.moveFileTo (target) ? target : f);
    }
    passDir.deleteRecursively();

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
