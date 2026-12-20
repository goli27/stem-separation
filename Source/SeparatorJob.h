#pragma once
#include <juce_core/juce_core.h>
#include "Stems.h"
#include <atomic>
#include <functional>

// Runs the audio-separator backend on one file in a background thread.
// All public getters are thread-safe so the editor can poll them from a Timer.
class SeparatorJob : private juce::Thread
{
public:
    enum class State { idle, running, finished, failed, cancelled };

    SeparatorJob();
    ~SeparatorJob() override;

    void start (const juce::File& input, int overlap, int stemMask, Stems::Engine engine);
    void cancel();

    State getState() const           { return state.load(); }
    double getProgress() const       { return progress.load(); }   // 0..1, or -1 if unknown
    juce::String getStatusText() const;
    juce::Array<juce::File> getResults() const;

private:
    void run() override;
    void setStatus (const juce::String&);
    void parseOutput (const juce::String& chunk);
    // Runs one audio-separator pass. Returns true on exit code 0.
    bool runPass (const juce::String& model, const juce::File& outDir, const juce::StringArray& extraArgs);
    bool runProcess (const juce::StringArray& args);
    void runOrchestra (const juce::File& outDir, const juce::String& baseName, std::function<void()> failWithLog);
    void runDeformer (const juce::File& outDir, const juce::String& baseName, std::function<void()> failWithLog);
    // Moves the stems a one-pass model wrote into the song folder and finishes the job.
    void finishSinglePass (const juce::File& passDir, const juce::File& outDir, const juce::String& baseName,
                           bool ok, std::function<void()> failWithLog);
    juce::Array<juce::File> collectAndRename (const juce::File& outDir, const juce::String& baseName);

    juce::File inputFile;
    int overlap = 8;
    int stemMask = 0;
    Stems::Engine engine = Stems::band;
    int passIndex = 0, numPasses = 2;
    juce::String passLabel;

    std::atomic<State> state { State::idle };
    std::atomic<double> progress { -1.0 };
    std::atomic<bool> cancelRequested { false };

    mutable juce::CriticalSection lock;
    juce::String status;
    juce::String logTail;
    juce::Array<juce::File> results;
    std::unique_ptr<juce::ChildProcess> process;
};
