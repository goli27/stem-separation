#pragma once
#include <juce_graphics/juce_graphics.h>

// The stems StemSplit can produce, and which model makes them.
//  Band mode:      Gabox Mel-Band Roformer FV4 (vocals, instrumental) + BS-Roformer SW (the rest)
//  Orchestra mode: MVSep Mega 53 (BS-Roformer) for instrument groups
namespace Stems
{
    enum Type
    {
        vocals = 0, instrumental, drums, bass, guitar, piano, other,
        strings, woodwind, brass, percussion, timpani, harp,
        numTypes
    };

    inline int bit (Type t)                 { return 1 << (int) t; }
    inline bool has (int mask, Type t)      { return (mask & bit (t)) != 0; }

    // Name used in file names and in the DAW.
    inline juce::String fileName (Type t)
    {
        static const char* names[] = { "Vocals", "Instrumental", "Drums", "Bass", "Guitar", "Piano", "Other",
                                       "Strings", "Woodwinds", "Brass", "Percussion", "Timpani", "Harp" };
        return names[t];
    }

    // Label shown in the plugin.
    inline juce::String displayName (Type t)
    {
        static const char* names[] = { "Stimme", "Begleitung", "Drums", "Bass", "Gitarre", "Piano", "Rest",
                                       "Streicher", "Holzbl\xc3\xa4ser", "Blechbl\xc3\xa4ser", "Percussion",
                                       "Pauken", "Harfe" };
        return juce::String::fromUTF8 (names[t]);
    }

    // macOS system colours (dark appearance). A stem keeps its colour everywhere.
    inline juce::Colour colour (Type t)
    {
        switch (t)
        {
            case vocals:       return juce::Colour (0xffff375f); // pink
            case instrumental: return juce::Colour (0xff5e5ce6); // indigo
            case drums:        return juce::Colour (0xffff9f0a); // orange
            case bass:         return juce::Colour (0xff64d2ff); // cyan
            case guitar:       return juce::Colour (0xff30d158); // green
            case piano:        return juce::Colour (0xffbf5af2); // purple
            case strings:      return juce::Colour (0xffac8e68); // brown
            case woodwind:     return juce::Colour (0xff63e6e2); // mint
            case brass:        return juce::Colour (0xffffd60a); // yellow
            case percussion:   return juce::Colour (0xffff9f0a); // orange (like drums)
            case timpani:      return juce::Colour (0xff5e5ce6); // indigo
            case harp:         return juce::Colour (0xff30d158); // green
            case other:
            case numTypes:
            default:           return juce::Colour (0xff98989d); // gray
        }
    }

    // Stem id understood by scripts/orchestra/separate.py, empty if not an orchestra stem.
    inline juce::String orchestraId (Type t)
    {
        switch (t)
        {
            case strings:    return "strings";
            case woodwind:   return "woodwind";
            case brass:      return "brass";
            case percussion: return "percussion";
            case timpani:    return "timpani";
            case harp:       return "harp";
            case piano:      return "piano";
            case vocals:     return "vocals";
            case instrumental: case drums: case bass: case guitar: case other: case numTypes:
            default:         return {};
        }
    }

    inline juce::Array<Type> typesFor (bool orchestra)
    {
        if (orchestra)
            return { strings, woodwind, brass, percussion, timpani, harp, piano, vocals };
        return { vocals, instrumental, drums, bass, guitar, piano, other };
    }

    // Stems produced by Gabox Mel-Band Roformer FV4 vs. BS-Roformer SW.
    inline bool fromVocalModel (Type t)     { return t == vocals || t == instrumental; }

    inline int defaultMask()
    {
        return bit (vocals) | bit (drums) | bit (bass) | bit (guitar) | bit (piano) | bit (other);
    }

    inline int defaultOrchestraMask()
    {
        return bit (strings) | bit (woodwind) | bit (brass) | bit (percussion);
    }

    // Find the stem type from a file name like "Song - Drums.wav".
    inline int typeFromFile (const juce::File& f)
    {
        auto name = f.getFileNameWithoutExtension();
        for (int i = 0; i < numTypes; ++i)
            if (name.endsWithIgnoreCase (" - " + fileName ((Type) i)) || name.equalsIgnoreCase (fileName ((Type) i)))
                return i;
        return -1;
    }
}
