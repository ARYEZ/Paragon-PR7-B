#include "UpdatePanel.h"

#include <juce_audio_processors/juce_audio_processors.h>

#include "ui/DockPanels.h"
#include "ui/ParagonLookAndFeel.h"
#include "ui/Settings.h"

using namespace paragon::updates;

namespace PluginUpdates
{
    juce::File downloadFolder()
    {
        return juce::File::getSpecialLocation (juce::File::userDocumentsDirectory)
            .getChildFile ("Paragon").getChildFile ("Paragon PR7-B").getChildFile ("Updates");
    }

    UpdateSource source()
    {
        UpdateSource s;
        s.repository = "ARYEZ/Paragon-PR7-B";
        s.product = "Paragon PR7-B";
        s.currentVersion = JucePlugin_VersionString;
        // As the release job names them: ParagonPR7-B-v0.25.0-Windows-VST3.zip, -macOS-VST3.zip, -Linux-VST3.zip.
        s.windowsAsset = "-Windows-VST3.zip";
        s.macAsset = "-macOS-VST3.zip";
        s.linuxAsset = "-Linux-VST3.zip";
        s.downloadFolder = downloadFolder();
        return s;
    }

    juce::File findPluginBundle (const juce::File& module)
    {
        // Windows: VST3\Paragon PR7-B.vst3\Contents\x86_64-win\Paragon PR7-B.vst3 (the module, a file)
        // macOS:   VST3/Paragon PR7-B.vst3/Contents/MacOS/Paragon PR7-B
        // Linux:   .vst3/Paragon PR7-B.vst3/Contents/x86_64-linux/Paragon PR7-B.so
        for (auto folder = module.getParentDirectory();; folder = folder.getParentDirectory())
        {
            if (folder.getFileExtension().equalsIgnoreCase (".vst3"))
                return folder;
            if (folder == folder.getParentDirectory())   // (the top of the drive)
                return {};
        }
    }

    juce::File loadedBundle()
    {
        // In a plug-in JUCE gives the plug-in's own module here, not the DAW's program.
        return findPluginBundle (juce::File::getSpecialLocation (juce::File::currentExecutableFile));
    }

    juce::File findBundleIn (const juce::File& folder)
    {
        if (folder.getChildFile (bundleName).isDirectory())
            return folder.getChildFile (bundleName);
        for (const auto& entry : juce::RangedDirectoryIterator (folder, true, bundleName, juce::File::findDirectories))
            return entry.getFile();
        return {};
    }

    HelperPlan installPlan (const juce::File& newBundle, const juce::File& loaded, const juce::File& folder)
    {
        HelperPlan plan;
        plan.copies.push_back ({ newBundle, loaded });   // the folder's contents into the folder (robocopy /E, cp -a)
        plan.waitForPid = currentProcessId();             // the DAW's: PR7-B runs inside it
        plan.waitSeconds = helperWaitSeconds;
        plan.log = folder.getChildFile ("update log.txt");
        return plan;   // (thenStart none: the DAW is restarted by the person, when they like)
    }

    juce::String hostName()
    {
        const juce::String name (juce::PluginHostType().getHostDescription());
        return name.isEmpty() || name == "Unknown" ? juce::String ("YOUR DAW") : name.toUpperCase();
    }
}

namespace
{
    // As SETTINGS styles its keys: the lit one in the accent.
    void styleKey (juce::TextButton& button, bool primary)
    {
        button.setColour (juce::TextButton::buttonColourId, primary ? ParagonColours::accentDim.withAlpha (0.6f) : juce::Colour (0xff151217));
        button.setColour (juce::TextButton::textColourOffId, primary ? ParagonColours::accent : ParagonColours::text);
    }

    // Only one helper per DAW session: a second would rewrite the script the first one is still reading.
    std::atomic<bool> helperStarted { false };

    constexpr auto autoKey = "updateCheckAuto", lastCheckKey = "updateLastCheck", newestKey = "updateNewest",
                   justInstalledKey = "updateJustInstalled", helperPidKey = "updateHelperPid", notesKey = "updateNotes";
}

//==============================================================================
UpdatePanel::UpdatePanel()
{
    notes.setMultiLine (true, true);
    notes.setReadOnly (true);
    notes.setScrollbarsShown (true);
    notes.setCaretVisible (false);
    notes.setFont (juce::FontOptions (14.0f));
    notes.setColour (juce::TextEditor::backgroundColourId, juce::Colour (0xff09070a));
    notes.setColour (juce::TextEditor::outlineColourId, ParagonColours::panelEdge);
    notes.setColour (juce::TextEditor::focusedOutlineColourId, ParagonColours::panelEdge);
    notes.setColour (juce::TextEditor::textColourId, ParagonColours::text);
    addChildComponent (notes);

    progressBar.setColour (juce::ProgressBar::backgroundColourId, juce::Colour (0xff09070a));
    progressBar.setColour (juce::ProgressBar::foregroundColourId, ParagonColours::accent);
    addChildComponent (progressBar);

    for (auto* key : { &updateNow, &downloadOnly, &later, &cancel, &checkAgain, &openFolder, &close })
    {
        styleKey (*key, key == &updateNow);
        addChildComponent (*key);
    }
    updateNow.setTooltip ("Download it now and install it when you close your DAW");
    downloadOnly.setTooltip ("Download the zip into Documents/Paragon/Paragon PR7-B/Updates, to install it yourself");
    setOpaque (true);
}

void UpdatePanel::show (State newState, const juce::String& newTitle, const juce::String& newSubtitle, const juce::String& newNotes, bool canDownload)
{
    state = newState;
    title = newTitle;
    subtitle = newSubtitle;
    notes.setText (newNotes, false);
    notes.setVisible (newNotes.isNotEmpty());

    const auto ready = state == State::ready;
    updateNow.setVisible (ready && canDownload);
    downloadOnly.setVisible (ready && canDownload);
    later.setVisible (ready);
    cancel.setVisible (state == State::checking || state == State::downloading);
    checkAgain.setVisible (state == State::upToDate || state == State::failed);
    openFolder.setVisible (state == State::downloaded || state == State::byHand || state == State::notInstalled);
    close.setVisible (! ready && ! cancel.isVisible());
    progressBar.setVisible (state == State::downloading);
    if (state != State::downloading)
    {
        stopTimer();
        progressSource.reset();
    }
    setVisible (true);
    resized();
    repaint();
}

void UpdatePanel::watchProgress (std::shared_ptr<std::atomic<double>> progress)
{
    progressSource = std::move (progress);
    shownProgress = 0.0;
    startTimerHz (15);
}

void UpdatePanel::timerCallback()
{
    if (progressSource != nullptr)
        shownProgress = progressSource->load();   // (-1: the size isn't known, and the bar runs without a number)
}

void UpdatePanel::paint (juce::Graphics& g)
{
    g.fillAll (ParagonColours::background);
    DockStyle::drawPanel (g, getLocalBounds().toFloat());

    auto area = textArea;
    g.setColour (state == State::failed || state == State::notInstalled ? ParagonColours::meterRed : ParagonColours::accent);
    g.setFont (juce::FontOptions (26.0f, juce::Font::bold));
    g.drawText (title, area.removeFromTop (36), juce::Justification::centredLeft, true);
    area.removeFromTop (6);
    g.setColour (ParagonColours::textDim);
    g.setFont (juce::FontOptions (14.5f));
    g.drawFittedText (subtitle, area, juce::Justification::topLeft, 4, 1.0f);
}

void UpdatePanel::resized()
{
    auto area = getLocalBounds().reduced (32, 24);
    textArea = area.removeFromTop (36 + 6 + 4 * 20);

    auto keys = area.removeFromBottom (36);
    area.removeFromBottom (14);
    for (auto* key : { &updateNow, &downloadOnly, &later, &checkAgain, &openFolder, &cancel, &close })
        if (key->isVisible())
        {
            key->setBounds (keys.removeFromLeft (key == &downloadOnly ? 180 : 150));
            keys.removeFromLeft (12);
        }
    if (progressBar.isVisible())
        progressBar.setBounds (area.removeFromTop (28).withWidth (juce::jmin (area.getWidth(), 640)));
    notes.setBounds (area);
}

//==============================================================================
PluginUpdater::PluginUpdater()
{
    styleKey (checkKey, false);
    checkKey.setComponentID ("checkForUpdates");
    checkKey.setTooltip ("Ask GitHub whether there's a newer Paragon PR7-B");
    checkKey.onClick = [this] { checkNow(); };

    autoToggle.setColour (juce::ToggleButton::textColourId, ParagonColours::text);
    autoToggle.setTooltip ("When a window opens, at most once a day: a newer version only lights the key and the SETTINGS tab");
    autoToggle.setToggleState (getAutoCheck(), juce::dontSendNotification);
    autoToggle.onClick = [this] { setAutoCheck (autoToggle.getToggleState()); };

    revealFolder = [] (const juce::File& f)
    {
        if (f.existsAsFile())
            f.revealToUser();
        else
            f.startAsProcess();   // (a folder opens in Explorer / Finder)
    };

    panel.later.onClick = [this] { hidePanel(); };
    panel.close.onClick = [this] { hidePanel(); };
    panel.checkAgain.onClick = [this] { checkNow(); };
    panel.updateNow.onClick = [this] { download (true); };
    panel.downloadOnly.onClick = [this] { download (false); };
    panel.openFolder.onClick = [this] { if (revealFolder) revealFolder (folderToOpen); };
    panel.cancel.onClick = [this]
    {
        // Cancelled jobs hand nothing back; the thread ends at its next read and a part-downloaded zip is deleted.
        if (checkJob != nullptr)
            checkJob->cancel();
        if (downloadJob != nullptr && ! downloadJob->isFinished())
        {
            downloadJob->cancel();
            showAnswer (answer, false);   // back to the notes and the three keys
            return;
        }
        hidePanel();
    };

    setLit (compareVersions (setting (newestKey), JucePlugin_VersionString) > 0);   // (found by another window today)
}

PluginUpdater::~PluginUpdater() = default;   // (the jobs cancel and wait for their threads)

void PluginUpdater::withSettings (const std::function<void (juce::PropertiesFile&)>& use) const
{
    if (testSettings != nullptr)
    {
        use (*testSettings);
        return;
    }
    juce::PropertiesFile file (ParagonSettings::options());   // (read fresh: other windows write it too)
    use (file);
    file.saveIfNeeded();
}

juce::String PluginUpdater::setting (const juce::String& key) const
{
    juce::String value;
    withSettings ([&] (juce::PropertiesFile& file) { value = file.getValue (key); });
    return value;
}

void PluginUpdater::setSettingsForTests (std::unique_ptr<juce::PropertiesFile> settings)
{
    testSettings = std::move (settings);
    autoToggle.setToggleState (getAutoCheck(), juce::dontSendNotification);
    setLit (compareVersions (setting (newestKey), JucePlugin_VersionString) > 0);
}

bool PluginUpdater::getAutoCheck() const
{
    bool on = true;
    withSettings ([&] (juce::PropertiesFile& file) { on = file.getBoolValue (autoKey, true); });
    return on;
}

void PluginUpdater::setAutoCheck (bool on)
{
    withSettings ([on] (juce::PropertiesFile& file) { file.setValue (autoKey, on); });
    autoToggle.setToggleState (on, juce::dontSendNotification);
}

void PluginUpdater::setLit (bool shouldBeLit)
{
    const auto changed = lit != shouldBeLit;
    lit = shouldBeLit;
    showKey();
    if (changed && onLitChanged)
        onLitChanged();
}

void PluginUpdater::showKey()
{
    checkKey.setButtonText (lit ? "UPDATE READY" : "CHECK FOR UPDATES");
    styleKey (checkKey, lit);
}

void PluginUpdater::hidePanel()
{
    panel.setVisible (false);
}

bool PluginUpdater::isChecking() const
{
    return checkJob != nullptr && ! checkJob->isFinished();
}

void PluginUpdater::checkNow()
{
    panel.show (UpdatePanel::State::checking, "CHECKING FOR UPDATES...", "Asking GitHub for Paragon PR7-B's releases.");
    startCheck (false);
}

bool PluginUpdater::checkIfDue()
{
    if (! getAutoCheck() || isChecking())
        return false;
    const auto now = juce::Time::currentTimeMillis();
    bool due = false;
    withSettings ([&] (juce::PropertiesFile& file)
    {
        const auto last = (juce::int64) file.getValue (lastCheckKey, "0").getLargeIntValue();
        due = now - last >= checkEveryMs || now < last;   // (a clock set back counts as due)
        if (due)
            file.setValue (lastCheckKey, juce::String (now));   // (before asking: other windows opening now don't ask too)
    });
    if (due)
        startCheck (true);
    return due;
}

void PluginUpdater::startCheck (bool quiet)
{
    checkJob.reset();   // (any earlier one gone first: its answer is no longer wanted)
    const auto source = PluginUpdates::source();
    checkJob = std::make_unique<Job<Answer>> ([source] (const std::atomic<bool>& cancelled) { return checkReleases (source, &cancelled); },
                                              [this, quiet] (Answer result) { showAnswer (result, quiet); });
}

void PluginUpdater::showAnswer (const Answer& result, bool quiet)
{
    answer = result;
    const juce::String current (JucePlugin_VersionString);
    if (result.reached)
    {
        withSettings ([&] (juce::PropertiesFile& file) { file.setValue (newestKey, result.newest); });
        setLit (result.newer);
    }
    if (quiet)
        return;

    using State = UpdatePanel::State;
    if (! result.reached)
    {
        panel.show (State::failed, "COULDN'T CHECK FOR UPDATES", result.error + ".");
    }
    else if (! result.newer)
    {
        panel.show (State::upToDate, "UP TO DATE: " + current, "Paragon PR7-B " + current + " is the newest version.");
    }
    else
    {
        const auto count = (int) result.since.size();
        auto subtitle = "You have " + current + ". What's new" + (count > 1 ? " in the " + juce::String (count) + " versions since:" : juce::String (":"));
        if (! result.asset.has_value())
            subtitle << "  " << result.noAsset;
        panel.show (State::ready, result.newest + " IS READY", subtitle, result.notesText (PluginUpdates::source().notesEndAt), result.asset.has_value());
    }
}

void PluginUpdater::download (bool install)
{
    if (! answer.asset.has_value())
        return;
    const auto asset = *answer.asset;
    const auto source = PluginUpdates::source();
    const auto version = answer.newest;
    auto progress = std::make_shared<std::atomic<double>> (0.0);

    panel.show (UpdatePanel::State::downloading, "DOWNLOADING " + version,
                asset.name + " (" + juce::File::descriptionOfSizeInBytes (asset.size) + ") into " + source.downloadFolder.getFullPathName());
    panel.watchProgress (progress);

    downloadJob.reset();   // (an earlier, cancelled one ended first: both would write the same file)
    downloadJob = std::make_unique<Job<Fetched>> (
        [asset, source, version, install, progress] (const std::atomic<bool>& cancelled)
        {
            Fetched fetched;
            fetched.zip = downloadAsset (asset, source.downloadFolder, source, fetched.error, &cancelled,
                                         [progress] (double p) { progress->store (p); });
            if (fetched.error.isEmpty() && install)
            {
                fetched.unpacked = source.downloadFolder.getChildFile (version);
                if (! extractZip (fetched.zip, fetched.unpacked, fetched.error))
                    fetched.unpacked = juce::File();
            }
            return fetched;
        },
        [this, install, version] (Fetched fetched) { downloadFinished (fetched, install, version); });
}

void PluginUpdater::downloadFinished (const Fetched& fetched, bool install, const juce::String& version)
{
    using State = UpdatePanel::State;
    if (fetched.error.isNotEmpty())
        panel.show (State::failed, "THE DOWNLOAD DIDN'T FINISH", fetched.error + ". Nothing was changed: CHECK AGAIN to try again.");
    else if (! install)
    {
        folderToOpen = fetched.zip;
        panel.show (State::downloaded, "DOWNLOADED " + version,
                    "Saved as " + fetched.zip.getFullPathName() + ". To install it, close your DAW, unzip it and copy the "
                    + juce::String (PluginUpdates::bundleName) + " folder into your VST3 folder, replacing the old one.");
    }
    else
        installFrom (fetched.unpacked, version, PluginUpdates::loadedBundle());
}

void PluginUpdater::installFrom (const juce::File& unpacked, const juce::String& version, const juce::File& loaded)
{
    using State = UpdatePanel::State;
    const auto host = PluginUpdates::hostName();
    const auto newBundle = PluginUpdates::findBundleIn (unpacked);
    if (newBundle == juce::File())
    {
        panel.show (State::failed, "THE ZIP HAS NO " + juce::String (PluginUpdates::bundleName).toUpperCase(),
                    "Nothing was changed. The release may be damaged: try again later, or download it from GitHub.");
        return;
    }

    const auto byHand = [&] (const juce::String& why)
    {
        folderToOpen = unpacked;
        panel.show (State::byHand, "INSTALL " + version + " BY HAND",
                    why + " Close " + host + ", then copy the " + juce::String (PluginUpdates::bundleName)
                        + " folder from the folder that just opened into your VST3 folder, replacing the old one.");
        if (revealFolder)
            revealFolder (unpacked);
    };

    if (loaded == juce::File())
    {
        byHand ("Paragon PR7-B couldn't tell which folder it was loaded from.");
        return;
    }
    // (The module's own folder too: the copy writes into Contents/<platform>/, and Program Files needs admin rights.)
    const auto moduleFolder = juce::File::getSpecialLocation (juce::File::currentExecutableFile).getParentDirectory();
    if (! canWriteTo (loaded) || (moduleFolder.isAChildOf (loaded) && ! canWriteTo (moduleFolder)))
    {
        byHand (loaded.getParentDirectory().getFullPathName() + " can't be changed without administrator rights.");
        return;
    }

    const auto waiting = "THE UPDATE INSTALLS WHEN YOU CLOSE " + host;
    const auto afterwards = juce::String (" Nothing changes until then; the next time you open Paragon PR7-B it says UPDATED TO ") + version + "."
                          + (thisPlatform() == Platform::windows ? " A small black window waits for " + host + " to close: leave it open." : juce::String());
    if (helperStarted.exchange (true))
    {
        panel.show (State::waiting, waiting, "An update is already waiting." + afterwards);
        return;
    }

    const auto folder = PluginUpdates::downloadFolder();
    juce::String error;
    if (! startHelper (PluginUpdates::installPlan (newBundle, loaded, folder), folder, error))
    {
        helperStarted = false;
        panel.show (State::failed, "COULDN'T START THE UPDATE", error + ". Nothing was changed.");
        return;
    }
    withSettings ([&] (juce::PropertiesFile& file)
    {
        file.setValue (justInstalledKey, version);
        file.setValue (helperPidKey, currentProcessId());
        file.setValue (notesKey, answer.notesText (PluginUpdates::source().notesEndAt));
    });
    panel.show (State::waiting, waiting, version + " is unpacked in " + unpacked.getFullPathName() + "." + afterwards);
}

bool PluginUpdater::showJustInstalled()
{
    juce::String version, notes;
    int pid = 0;
    withSettings ([&] (juce::PropertiesFile& file)
    {
        version = file.getValue (justInstalledKey);
        pid = file.getIntValue (helperPidKey);
        notes = file.getValue (notesKey);
    });
    if (version.isEmpty() || pid == currentProcessId())   // (nothing waiting, or the DAW that waits for it still runs)
        return false;
    withSettings ([] (juce::PropertiesFile& file)
    {
        file.removeValue (justInstalledKey);
        file.removeValue (helperPidKey);
        file.removeValue (notesKey);
    });

    const juce::String current (JucePlugin_VersionString);
    using State = UpdatePanel::State;
    if (compareVersions (current, version) >= 0)
        panel.show (State::installed, "UPDATED TO " + current, "Paragon PR7-B " + current + " is installed. What's new:", notes);
    else
    {
        folderToOpen = PluginUpdates::downloadFolder();
        panel.show (State::notInstalled, "THE UPDATE TO " + version + " DIDN'T INSTALL",
                    "This is still " + current + ". What happened is in update log.txt, in the folder OPEN FOLDER shows "
                    "(another program may have held the plug-in open). CHECK FOR UPDATES to try again, or install it by hand.");
    }
    return true;
}
