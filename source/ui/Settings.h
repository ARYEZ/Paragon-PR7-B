#pragma once

#include <juce_data_structures/juce_data_structures.h>

// The small settings file in the user's application data folder, for a
// person's preferences rather than a project's: the finish (ui/Finish) and
// CHECK FOR UPDATES (ui/UpdatePanel). Its own file, so PR7-B and PR7-G each
// remember their own.
namespace ParagonSettings
{
    inline juce::PropertiesFile::Options options()
    {
        juce::PropertiesFile::Options options;
        options.applicationName = "Paragon PR7-B";
        options.folderName = "Paragon";
        options.filenameSuffix = "settings";
        options.osxLibrarySubFolder = "Application Support";
        return options;
    }
}
