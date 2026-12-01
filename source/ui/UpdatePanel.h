#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

#include "engine/Updates.h"

// CHECK FOR UPDATES (0.25.0, the owner asked; the studio's, PR7-S 0.296.0-0.299.1):
// the SETTINGS page's UPDATES key asks GitHub for PR7-B's releases, shows every
// newer version's notes, downloads the zip for this computer and installs it.
//
// engine/Updates.h / .cpp are the studio's, copied unchanged (PR7-S e2c3800). This
// is what's PR7-B's own: where its releases are, what its zips are called, which
// .vst3 bundle is the one loaded, and the page that shows it all.
//
// A plug-in can't replace itself while the DAW has it loaded (Windows locks the
// file), so UPDATE unpacks the zip and starts a small helper script that waits for
// the DAW to close (the plug-in runs inside the DAW, so its process is the DAW's),
// then copies the new Paragon PR7-B.vst3 over the loaded one. It restarts nothing.
namespace PluginUpdates
{
    inline constexpr auto bundleName = "Paragon PR7-B.vst3";

    // Documents/Paragon/Paragon PR7-B/Updates: the zips, the unpacked versions, the helper and its log.
    juce::File downloadFolder();

    // ARYEZ/Paragon-PR7-B, this build's version, the zips as the releases attach them
    // ("ParagonPR7-B-v0.25.0-Windows-VST3.zip" ...), the folder above.
    paragon::updates::UpdateSource source();

    // The .vst3 bundle holding a plug-in module: the nearest folder above it whose name
    // ends in .vst3. (On Windows the module inside the bundle is itself called
    // "Paragon PR7-B.vst3", but it's a file, not a folder above it.) None if it isn't in one.
    juce::File findPluginBundle (const juce::File& module);
    juce::File loadedBundle();   // the one this copy of PR7-B was loaded from

    // The Paragon PR7-B.vst3 folder in an unpacked release (at its top, or below), else none.
    juce::File findBundleIn (const juce::File& folder);

    // The helper's plan: wait for this process (the DAW's) to end, then copy the new bundle's
    // contents over the loaded one. Nothing is started afterwards.
    paragon::updates::HelperPlan installPlan (const juce::File& newBundle, const juce::File& loaded, const juce::File& folder);
    inline constexpr int helperWaitSeconds = 7 * 24 * 60 * 60;   // a DAW can stay open for days

    // The DAW's name in capitals ("CUBASE"), or "YOUR DAW" when JUCE doesn't know it.
    juce::String hostName();
}

//==============================================================================
// The page that covers SETTINGS while an update is being checked, shown,
// downloaded or installed: a title, a line or two under it, the notes of every
// newer version, a progress bar and the keys for each step.
class UpdatePanel final : public juce::Component,
                          private juce::Timer
{
public:
    enum class State { checking, upToDate, failed, ready, downloading, downloaded, waiting, byHand, installed, notInstalled };

    UpdatePanel();

    // `canDownload`: (ready) there's a zip for this computer, so UPDATE and DOWNLOAD ONLY are offered.
    void show (State, const juce::String& title, const juce::String& subtitle = {}, const juce::String& notes = {}, bool canDownload = true);
    void watchProgress (std::shared_ptr<std::atomic<double>> progress);   // (written by the download's thread)

    State getState() const noexcept { return state; }
    const juce::String& getTitle() const noexcept { return title; }
    const juce::String& getSubtitle() const noexcept { return subtitle; }
    juce::String getNotes() const { return notes.getText(); }

    juce::TextButton updateNow { "UPDATE" }, downloadOnly { "DOWNLOAD ONLY" }, later { "LATER" }, cancel { "CANCEL" },
                     checkAgain { "CHECK AGAIN" }, openFolder { "OPEN FOLDER" }, close { "CLOSE" };

    void paint (juce::Graphics&) override;
    void resized() override;

private:
    void timerCallback() override;

    State state = State::checking;
    juce::String title, subtitle;
    juce::TextEditor notes;
    double shownProgress = 0.0;
    juce::ProgressBar progressBar { shownProgress };
    std::shared_ptr<std::atomic<double>> progressSource;
    juce::Rectangle<int> textArea;
};

//==============================================================================
// The UPDATES section of SETTINGS: the CHECK FOR UPDATES key, the daily-check
// toggle and the page above, and the work behind them. One per window; what
// several windows share (the last check, a newer version found, an update
// waiting to install) is in the settings file.
class PluginUpdater
{
public:
    PluginUpdater();
    ~PluginUpdater();

    juce::TextButton& getCheckKey() noexcept { return checkKey; }
    juce::ToggleButton& getAutoToggle() noexcept { return autoToggle; }
    UpdatePanel& getPanel() noexcept { return panel; }

    // CHECK FOR UPDATES: asks GitHub on a thread of its own; the page shows the answer.
    void checkNow();
    // The quiet check, as a window opens: if it's on and none ran in the last day, asks
    // GitHub, and a newer version only lights the key (and the SETTINGS tab). True if it asked.
    bool checkIfDue();
    bool isChecking() const;
    // An answer, as a check hands it back (the tests hand one in). `quiet`: only light the key.
    void showAnswer (const paragon::updates::Answer&, bool quiet);

    // After an update, the first window opened once the DAW restarted: "UPDATED TO x.y.z"
    // (or, if the version didn't go up, that it didn't install and where the log is), once.
    // True if the page shows it. Nothing while the DAW that started the update still runs.
    bool showJustInstalled();

    // UPDATE, from an unpacked release: the helper started, or why not (shown on the page).
    void installFrom (const juce::File& unpacked, const juce::String& version, const juce::File& loaded);

    bool isLit() const noexcept { return lit; }
    bool getAutoCheck() const;
    void setAutoCheck (bool);

    std::function<void()> onLitChanged;                        // the SETTINGS tab's mark
    std::function<void (const juce::File&)> revealFolder;      // opens a folder (or shows a file) in Explorer / Finder

    void setSettingsForTests (std::unique_ptr<juce::PropertiesFile>);
    static constexpr juce::int64 checkEveryMs = 24 * 60 * 60 * 1000;

private:
    struct Fetched
    {
        juce::File zip, unpacked;
        juce::String error;
    };

    void withSettings (const std::function<void (juce::PropertiesFile&)>&) const;
    juce::String setting (const juce::String& key) const;
    void startCheck (bool quiet);
    void download (bool install);
    void downloadFinished (const Fetched&, bool install, const juce::String& version);
    void setLit (bool);
    void showKey();
    void hidePanel();

    juce::TextButton checkKey { "CHECK FOR UPDATES" };
    juce::ToggleButton autoToggle { "Check once a day when Paragon PR7-B opens" };
    UpdatePanel panel;
    paragon::updates::Answer answer;
    juce::File folderToOpen;
    bool lit = false;
    std::unique_ptr<juce::PropertiesFile> testSettings;
    std::unique_ptr<paragon::updates::Job<paragon::updates::Answer>> checkJob;
    std::unique_ptr<paragon::updates::Job<Fetched>> downloadJob;
};
