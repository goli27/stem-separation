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

juce::File launcher()
{
   #if JUCE_WINDOWS
    return supportDir().getChildFile ("stemsplit-backend.cmd");
   #else
    return supportDir().getChildFile ("stemsplit-backend.sh");
   #endif
}

juce::File modelDir()   { return supportDir().getChildFile ("models"); }

juce::File outputRoot()
{
    return juce::File::getSpecialLocation (juce::File::userMusicDirectory).getChildFile ("StemSplit");
}
}
