#pragma once
#include <juce_core/juce_core.h>

// Where the Python separation backend (audio-separator) lives on disk.
// The install scripts in /scripts put everything into this folder.
namespace Backend
{
    // ~/Library/Application Support/StemSplit
    juce::File supportDir();

    // Wrapper script created by the installer. It sets PATH (so ffmpeg is found
    // even when the DAW starts us with a minimal environment) and then runs
    // audio-separator from the private venv.
    juce::File launcher();

    // Launcher for the orchestra mode (MVSep Mega 53 via scripts/orchestra/separate.py).
    juce::File orchestraLauncher();

    // Launcher for the DeFormer mode (Meta DeFormer via scripts/deformer/separate.py).
    juce::File deformerLauncher();

    // Launcher for audio -> MIDI (Spotify Basic Pitch via scripts/midi/to_midi.py).
    juce::File midiLauncher();

    juce::File modelDir();

    // Where finished stems are written: ~/Music/StemSplit
    juce::File outputRoot();

    // Model files audio-separator downloads on first use.
    // Vocals: Gabox Mel-Band Roformer FV4. Drums/Bass/Guitar/Piano/Other: BS-Roformer SW.
    inline const char* vocalsModel      = "mel_band_roformer_vocals_fv4_gabox.ckpt";
    inline const char* instrumentsModel = "BS-Roformer-SW.ckpt";
}
