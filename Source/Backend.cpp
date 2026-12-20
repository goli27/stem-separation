#include "Backend.h"

namespace Backend
{
juce::File supportDir()
{
   #if JUCE_MAC
    return juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory)
               .getChildFile ("Application Support/StemSplit");
   #else
    return juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory)
               .getChildFile ("StemSplit");
   #endif
}

juce::File launcher()          { return supportDir().getChildFile ("stemsplit-backend.sh"); }
juce::File orchestraLauncher() { return supportDir().getChildFile ("stemsplit-orchestra.sh"); }
juce::File deformerLauncher()  { return supportDir().getChildFile ("stemsplit-deformer.sh"); }
juce::File midiLauncher()      { return supportDir().getChildFile ("stemsplit-midi.sh"); }

juce::File modelDir()   { return supportDir().getChildFile ("models"); }

juce::File outputRoot()
{
    return juce::File::getSpecialLocation (juce::File::userMusicDirectory).getChildFile ("StemSplit");
}
}
