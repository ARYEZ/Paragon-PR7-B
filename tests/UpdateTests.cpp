// CHECK FOR UPDATES (0.25.0): engine/Updates.h (the studio's, PR7-S 0.299.1) with PR7-B's own source,
// finding the loaded .vst3 bundle, the install plan, and the SETTINGS page's updates page with an
// answer handed in. Adapted from PR7-S's tests/UpdateTests.cpp. `[.updates-live]` really asks
// GitHub (hidden: run it by hand).
#include <catch2/catch_test_macros.hpp>

#include <thread>

#include "PluginProcessor.h"
#include "engine/Updates.h"
#include "ui/DockPanels.h"
#include "ui/UpdatePanel.h"

using namespace paragon::updates;

namespace
{
    // Shaped like GitHub's answer for this repository (fields we don't read left out): a draft and a
    // prerelease that mustn't count, one release with no macOS zip yet.
    const char* releasesJson = R"([
      { "tag_name": "v0.27.0", "name": "Paragon PR7-B v0.27.0", "draft": true, "prerelease": false,
        "body": "a draft", "html_url": "https://example.com/draft", "assets": [] },
      { "tag_name": "v0.26.1-beta", "name": "beta", "draft": false, "prerelease": true,
        "body": "a prerelease", "html_url": "https://example.com/beta", "assets": [] },
      { "tag_name": "v0.26.0", "name": "Paragon PR7-B v0.26.0", "draft": false, "prerelease": false,
        "html_url": "https://github.com/ARYEZ/Paragon-PR7-B/releases/tag/v0.26.0",
        "body": "\n- **A bass EQ.** Bands from `31 Hz` and [a link](https://example.com).\n\n* one\n* two\n\n\n## Installing\n\nDownload the zip for your computer below.",
        "assets": [
          { "name": "ParagonPR7-B-v0.26.0-Linux-VST3.zip", "size": 9000000,
            "browser_download_url": "https://github.com/ARYEZ/Paragon-PR7-B/releases/download/v0.26.0/ParagonPR7-B-v0.26.0-Linux-VST3.zip" },
          { "name": "ParagonPR7-B-v0.26.0-Windows-VST3.zip", "size": 8000000,
            "browser_download_url": "https://github.com/ARYEZ/Paragon-PR7-B/releases/download/v0.26.0/ParagonPR7-B-v0.26.0-Windows-VST3.zip" } ] },
      { "tag_name": "v0.25.1", "name": "Paragon PR7-B v0.25.1", "draft": false, "prerelease": false,
        "body": "- **Seven** things.\n\n## Installing\nnot this", "html_url": "x",
        "assets": [ { "name": "ParagonPR7-B-v0.25.1-Windows-VST3.zip", "size": 10, "browser_download_url": "w" },
                    { "name": "ParagonPR7-B-v0.25.1-macOS-VST3.zip", "size": 10, "browser_download_url": "m" } ] },
      { "tag_name": "v0.25.0", "name": "Paragon PR7-B v0.25.0", "draft": false, "prerelease": false,
        "body": "ours", "html_url": "y", "assets": [] },
      { "tag_name": "v0.24.3", "name": "old", "draft": false, "prerelease": false, "body": "older", "html_url": "z", "assets": [] }
    ])";

    UpdateSource sourceAt (const juce::String& version)
    {
        auto s = PluginUpdates::source();
        s.currentVersion = version;
        return s;
    }

    // The updater with a settings file of its own (never the real one), opening no folders.
    struct TestUpdater
    {
        TestUpdater()
        {
            updater.setSettingsForTests (std::make_unique<juce::PropertiesFile> (file.getFile(), juce::PropertiesFile::Options()));
            updater.revealFolder = [this] (const juce::File& f) { revealed = f; };
        }

        const juce::TemporaryFile file { ".settings" };
        PluginUpdater updater;
        juce::File revealed;
    };
}

TEST_CASE ("0.25.0: versions compare number by number; PR7-B's own source", "[updates]")
{
    CHECK (compareVersions ("0.24.3", "0.25.0") < 0);
    CHECK (compareVersions ("0.9.10", "0.9.9") > 0);      // (not as text)
    CHECK (compareVersions ("v0.25.0", "0.25.0") == 0);
    CHECK (compareVersions ("1.2", "1.2.0") == 0);
    CHECK (versionOfTag ("v0.25.0") == "0.25.0");

    const auto source = PluginUpdates::source();
    CHECK (source.repository == "ARYEZ/Paragon-PR7-B");
    CHECK (source.product == "Paragon PR7-B");
    CHECK (source.currentVersion == JucePlugin_VersionString);
    CHECK (source.releasesUrl() == "https://api.github.com/repos/ARYEZ/Paragon-PR7-B/releases?per_page=30");
    // The zips as the release job names them (.github/workflows/build.yml).
    CHECK (source.assetEndingFor (Platform::windows) == "-Windows-VST3.zip");
    CHECK (source.assetEndingFor (Platform::mac) == "-macOS-VST3.zip");
    CHECK (source.assetEndingFor (Platform::linux) == "-Linux-VST3.zip");
    CHECK (source.downloadFolder.getFullPathName().endsWith (juce::File::addTrailingSeparator ("Paragon")
                                                             + juce::File::addTrailingSeparator ("Paragon PR7-B") + "Updates"));
    CHECK (source.downloadFolder.isAChildOf (juce::File::getSpecialLocation (juce::File::userDocumentsDirectory)));
}

TEST_CASE ("0.25.0: GitHub's releases read, drafts and prereleases left out", "[updates]")
{
    juce::String error;
    const auto releases = parseReleases (releasesJson, error);
    CHECK (error.isEmpty());
    REQUIRE (releases.size() == 4);
    CHECK (releases[0].version == "0.26.0");
    CHECK (releases[3].version == "0.24.3");
    CHECK (releases[0].assetEndingWith ("-Windows-VST3.zip")->name == "ParagonPR7-B-v0.26.0-Windows-VST3.zip");
    CHECK (releases[0].assetEndingWith ("-macOS-VST3.zip") == nullptr);

    juce::String limited;
    CHECK (parseReleases (R"({ "message": "API rate limit exceeded" })", limited).empty());
    CHECK (limited.contains ("rate limit"));
    juce::String bad;
    CHECK (parseReleases ("<html>", bad).empty());
    CHECK (bad.isNotEmpty());
}

TEST_CASE ("0.25.0: the answer: newer or not, the notes since ours, the zip for this computer", "[updates]")
{
    juce::String error;
    const auto releases = parseReleases (releasesJson, error);

    const auto ours = answerFrom (sourceAt ("0.25.0"), releases, Platform::windows);
    CHECK (ours.reached);
    CHECK (ours.newer);
    CHECK (ours.newest == "0.26.0");
    REQUIRE (ours.since.size() == 2);   // 0.26.0 and 0.25.1, not ours or older
    REQUIRE (ours.asset.has_value());
    CHECK (ours.asset->name == "ParagonPR7-B-v0.26.0-Windows-VST3.zip");
    CHECK (answerFrom (sourceAt ("0.25.0"), releases, Platform::linux).asset->name.endsWith ("-Linux-VST3.zip"));
    const auto mac = answerFrom (sourceAt ("0.25.0"), releases, Platform::mac);   // (0.26.0's macOS zip not up yet)
    CHECK (! mac.asset.has_value());
    CHECK (mac.noAsset.contains ("macOS"));

    // The notes stop where every release repeats the install text (.github/release-install.md).
    const auto notes = ours.notesText (PluginUpdates::source().notesEndAt);
    CHECK (notes.startsWith ("0.26.0\n- A bass EQ. Bands from 31 Hz and a link."));
    CHECK (notes.contains ("- one\n- two"));
    CHECK (notes.contains ("0.25.1\n- Seven things."));
    CHECK (! notes.contains ("Download the zip"));
    CHECK (! notes.contains ("not this"));

    CHECK (! answerFrom (sourceAt ("0.26.0"), releases, Platform::windows).newer);
    CHECK (! answerFrom (sourceAt ("0.30.0"), releases, Platform::windows).newer);   // (ahead of the releases: a build here)
}

TEST_CASE ("0.25.0: the loaded .vst3 bundle found from the plug-in's module", "[updates]")
{
    const juce::TemporaryFile temp;
    const auto vst3 = temp.getFile().getChildFile ("VST3");
    const auto bundle = vst3.getChildFile ("Paragon PR7-B.vst3");

    // Windows: the module inside the bundle is itself called "Paragon PR7-B.vst3" (a file): the folder is found, not it.
    const auto windowsModule = bundle.getChildFile ("Contents").getChildFile ("x86_64-win").getChildFile ("Paragon PR7-B.vst3");
    REQUIRE (windowsModule.create().wasOk());
    CHECK (PluginUpdates::findPluginBundle (windowsModule) == bundle);
    // macOS and Linux.
    CHECK (PluginUpdates::findPluginBundle (bundle.getChildFile ("Contents").getChildFile ("MacOS").getChildFile ("Paragon PR7-B")) == bundle);
    CHECK (PluginUpdates::findPluginBundle (bundle.getChildFile ("Contents").getChildFile ("x86_64-linux").getChildFile ("Paragon PR7-B.so")) == bundle);
    // A lone .vst3 file, not in a bundle, and a program in no bundle at all: none.
    CHECK (PluginUpdates::findPluginBundle (vst3.getChildFile ("Old single file.vst3")) == juce::File());
    CHECK (PluginUpdates::findPluginBundle (juce::File::getSpecialLocation (juce::File::currentExecutableFile)) == juce::File());
    CHECK (PluginUpdates::loadedBundle() == juce::File());   // (the tests aren't a .vst3)
    temp.getFile().deleteRecursively();
}

TEST_CASE ("0.25.0: the install plan waits for the DAW, copies the bundle over the loaded one, starts nothing", "[updates]")
{
    const juce::File newBundle (juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("Updates/0.26.0/Paragon PR7-B.vst3"));
    const juce::File loaded (juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("VST3/Paragon PR7-B.vst3"));
    const auto folder = newBundle.getParentDirectory().getParentDirectory();
    const auto plan = PluginUpdates::installPlan (newBundle, loaded, folder);
    REQUIRE (plan.copies.size() == 1);
    CHECK (plan.copies[0].from == newBundle);
    CHECK (plan.copies[0].to == loaded);
    REQUIRE (plan.waitForPid.has_value());
    CHECK (*plan.waitForPid == currentProcessId());   // (the plug-in's process is the DAW's)
    CHECK (plan.waitSeconds >= 24 * 60 * 60);         // (not the studio's 60 s: the DAW may stay open for hours)
    CHECK (plan.thenStart == juce::File());
    CHECK (plan.log == folder.getChildFile ("update log.txt"));

    // The scripts: a folder's contents copied (robocopy /E on Windows, cp -a elsewhere), no program started.
    const auto windows = helperScript (plan, Platform::windows);
    CHECK (windows.contains ("tasklist /FI \"PID eq " + juce::String (currentProcessId()) + "\""));
    CHECK (windows.contains ("robocopy "));
    CHECK (windows.contains (" /E "));
    CHECK (! windows.contains ("start \"\""));
    const auto sh = helperScript (plan, Platform::linux);
    CHECK (sh.contains ("while kill -0 " + juce::String (currentProcessId())));
    CHECK (sh.contains ("cp -a "));
    CHECK (! sh.contains ("nohup"));
    // Through cmd.exe, never the .cmd file's own association (the owner's PC has none set: PR7-S 0.299.1).
    CHECK (helperFileName (Platform::windows) == "update.cmd");
    CHECK (helperCommandLine ("C:\\Users\\me\\Documents\\Paragon\\Paragon PR7-B\\Updates\\update.cmd")
           == "/d /c \"\"C:\\Users\\me\\Documents\\Paragon\\Paragon PR7-B\\Updates\\update.cmd\"\"");
}

TEST_CASE ("0.25.0: a release's zip unpacked and its bundle found; a folder tried for writing", "[updates]")
{
    const juce::TemporaryFile temp;
    const auto folder = temp.getFile();
    REQUIRE (folder.createDirectory());
    CHECK (canWriteTo (folder));
    CHECK (folder.getNumberOfChildFiles (juce::File::findFilesAndDirectories) == 0);   // (the probe removed)
    CHECK (! canWriteTo (folder.getChildFile ("missing")));

    // Shaped as the release job zips it: the Paragon PR7-B.vst3 folder at the top.
    const auto source = folder.getChildFile ("source");
    const auto inner = source.getChildFile ("Paragon PR7-B.vst3").getChildFile ("Contents").getChildFile ("x86_64-win");
    REQUIRE (inner.createDirectory());
    inner.getChildFile ("Paragon PR7-B.vst3").replaceWithText ("the new plug-in");
    source.getChildFile ("Paragon PR7-B.vst3").getChildFile ("Contents").getChildFile ("Resources").getChildFile ("moduleinfo.json").replaceWithText ("{}");
    juce::ZipFile::Builder builder;
    for (const auto& entry : juce::RangedDirectoryIterator (source, true, "*", juce::File::findFiles))
        builder.addFile (entry.getFile(), 6, entry.getFile().getRelativePathFrom (source).replaceCharacter ('\\', '/'));
    const auto zip = folder.getChildFile ("ParagonPR7-B-v0.26.0-Windows-VST3.zip");
    {
        juce::FileOutputStream out (zip);
        REQUIRE (builder.writeToStream (out, nullptr));
    }
    const auto into = folder.getChildFile ("0.26.0");
    juce::String error;
    REQUIRE (extractZip (zip, into, error));
    const auto bundle = PluginUpdates::findBundleIn (into);
    CHECK (bundle == into.getChildFile ("Paragon PR7-B.vst3"));
    CHECK (bundle.getChildFile ("Contents/x86_64-win/Paragon PR7-B.vst3").loadFileAsString() == "the new plug-in");
    CHECK (PluginUpdates::findBundleIn (folder.getChildFile ("missing")) == juce::File());
    // One level down (a zip with a folder round it) is found too.
    const auto wrapped = folder.getChildFile ("wrapped");
    REQUIRE (bundle.copyDirectoryTo (wrapped.getChildFile ("ParagonPR7-B").getChildFile ("Paragon PR7-B.vst3")));
    CHECK (PluginUpdates::findBundleIn (wrapped) == wrapped.getChildFile ("ParagonPR7-B").getChildFile ("Paragon PR7-B.vst3"));

    juce::String brokenError;
    folder.getChildFile ("broken.zip").replaceWithText ("not a zip");
    CHECK (! extractZip (folder.getChildFile ("broken.zip"), folder.getChildFile ("b"), brokenError));
    CHECK (brokenError.isNotEmpty());
}

#if ! JUCE_WINDOWS
TEST_CASE ("0.25.0: the Linux helper waits for the process, then copies the new bundle over the old one", "[updates]")
{
    const juce::TemporaryFile temp;
    const auto folder = temp.getFile();
    const auto from = folder.getChildFile ("Updates").getChildFile ("0.26.0").getChildFile ("Paragon PR7-B.vst3");
    const auto to = folder.getChildFile ("VST3").getChildFile ("Paragon PR7-B.vst3");
    from.getChildFile ("Contents/x86_64-linux").createDirectory();
    from.getChildFile ("Contents/x86_64-linux/Paragon PR7-B.so").replaceWithText ("new");
    to.getChildFile ("Contents/x86_64-linux").createDirectory();
    to.getChildFile ("Contents/x86_64-linux/Paragon PR7-B.so").replaceWithText ("old");

    // A process the helper must wait for (standing in for the DAW): it says its own id, then sleeps.
    juce::ChildProcess sleeper;
    REQUIRE (sleeper.start (juce::StringArray { "/bin/sh", "-c", "echo $$; exec sleep 1" }));
    juce::String said;
    char buffer[1];   // (one byte at a time: JUCE reads the pipe with fread, which waits for the whole buffer)
    for (int i = 0; i < 100 && ! said.containsChar ('\n'); ++i)
    {
        const auto got = sleeper.readProcessOutput (buffer, (int) sizeof (buffer));
        if (got > 0)
            said += juce::String::fromUTF8 (buffer, got);
        else
            juce::Thread::sleep (10);
    }
    const auto sleeperId = said.trim().getIntValue();
    REQUIRE (sleeperId > 0);

    auto plan = PluginUpdates::installPlan (from, to, folder);
    plan.waitForPid = sleeperId;
    const auto script = folder.getChildFile ("update.sh");
    script.replaceWithText (helperScript (plan, Platform::linux), false, false, "\n");
    std::thread reaper ([&sleeper] { sleeper.waitForProcessToFinish (10000); });   // (a zombie still answers kill -0)
    const auto started = juce::Time::getMillisecondCounterHiRes();
    juce::ChildProcess helper;
    REQUIRE (helper.start (juce::StringArray { "/bin/sh", script.getFullPathName() }));
    helper.waitForProcessToFinish (20000);
    reaper.join();
    INFO (script.loadFileAsString() + "\n---\n" + plan.log.loadFileAsString());
    CHECK (juce::Time::getMillisecondCounterHiRes() - started > 500.0);   // (it waited for the "DAW")
    CHECK (helper.getExitCode() == 0);
    CHECK (to.getChildFile ("Contents/x86_64-linux/Paragon PR7-B.so").loadFileAsString() == "new");
    CHECK (plan.log.loadFileAsString().contains ("Copied."));
}
#endif

//==============================================================================
TEST_CASE ("0.25.0: SETTINGS' updates page and key, with the answer handed in", "[updates][ui]")
{
    TestUpdater test;
    auto& updater = test.updater;
    auto& panel = updater.getPanel();
    panel.setSize (1500, 600);
    int litChanges = 0;
    updater.onLitChanged = [&litChanges] { ++litChanges; };

    CHECK (updater.getCheckKey().getButtonText() == "CHECK FOR UPDATES");
    CHECK (! updater.isLit());
    CHECK (! panel.isVisible());
    CHECK (! updater.isChecking());

    juce::String error;
    const auto releases = parseReleases (releasesJson, error);

    // A quiet check finding nothing newer: nothing shown, nothing lit.
    updater.showAnswer (answerFrom (sourceAt (JucePlugin_VersionString), {}, thisPlatform()), true);
    CHECK (! panel.isVisible());
    CHECK (! updater.isLit());

    // A quiet check finding a newer one: the key lit, no page.
    updater.showAnswer (answerFrom (sourceAt ("0.24.3"), releases, Platform::windows), true);
    CHECK (! panel.isVisible());
    CHECK (updater.isLit());
    CHECK (litChanges == 1);
    CHECK (updater.getCheckKey().getButtonText() == "UPDATE READY");

    // Asked: the page with every newer version's notes and the three keys.
    updater.showAnswer (answerFrom (sourceAt ("0.24.3"), releases, Platform::windows), false);
    CHECK (panel.isVisible());
    CHECK (panel.getState() == UpdatePanel::State::ready);
    CHECK (panel.getTitle() == "0.26.0 IS READY");
    CHECK (panel.getSubtitle().contains ("3 versions since"));
    CHECK (panel.getNotes().contains ("A bass EQ."));
    CHECK (panel.getNotes().contains ("0.25.0\nours"));
    CHECK (panel.updateNow.isVisible());
    CHECK (panel.downloadOnly.isVisible());
    CHECK (panel.later.isVisible());
    CHECK (! panel.close.isVisible());
    CHECK (! panel.updateNow.getBounds().isEmpty());
    CHECK (! panel.updateNow.getBounds().intersects (panel.later.getBounds()));
    panel.later.onClick();   // LATER: back to SETTINGS
    CHECK (! panel.isVisible());

    // No zip for this computer yet: the notes, no UPDATE.
    updater.showAnswer (answerFrom (sourceAt ("0.24.3"), releases, Platform::mac), false);
    CHECK (panel.getState() == UpdatePanel::State::ready);
    CHECK (! panel.updateNow.isVisible());
    CHECK (panel.getSubtitle().contains ("macOS"));

    // Up to date (the version running), and a check that failed.
    updater.showAnswer (answerFrom (sourceAt (JucePlugin_VersionString), {}, thisPlatform()), false);
    CHECK (panel.getState() == UpdatePanel::State::upToDate);
    CHECK (panel.getTitle() == "UP TO DATE: " + juce::String (JucePlugin_VersionString));
    CHECK (panel.checkAgain.isVisible());
    CHECK (! panel.updateNow.isVisible());
    CHECK (! updater.isLit());
    Answer failed;
    failed.error = "Couldn't reach GitHub (no internet, or it's blocked)";
    updater.showAnswer (failed, false);
    CHECK (panel.getState() == UpdatePanel::State::failed);
    CHECK (panel.getSubtitle().contains ("Couldn't reach GitHub"));
    CHECK (! updater.isLit());   // (a failed check changes nothing)
}

TEST_CASE ("0.25.0: the daily check's setting, and a newer version found lights every window", "[updates][ui]")
{
    const juce::TemporaryFile file (".settings");
    juce::PropertiesFile::Options options;
    auto makeSettings = [&] { return std::make_unique<juce::PropertiesFile> (file.getFile(), options); };

    {
        PluginUpdater updater;
        updater.setSettingsForTests (makeSettings());
        CHECK (updater.getAutoCheck());   // (on unless turned off)
        CHECK (updater.getAutoToggle().getToggleState());
        updater.getAutoToggle().setToggleState (false, juce::dontSendNotification);
        updater.getAutoToggle().onClick();
        CHECK (! updater.getAutoCheck());
        CHECK (! updater.checkIfDue());   // (off: never asks)
        updater.setAutoCheck (true);

        // Asked less than a day ago: not due (so no network here).
        updater.setSettingsForTests (makeSettings());
        auto settings = makeSettings();
        settings->setValue ("updateLastCheck", juce::String (juce::Time::currentTimeMillis() - PluginUpdater::checkEveryMs / 2));
        settings->saveIfNeeded();
        updater.setSettingsForTests (std::move (settings));
        CHECK (! updater.checkIfDue());
        CHECK (! updater.isChecking());
    }

    // A newer version found by a check in one window: a window opened afterwards is lit too.
    auto settings = makeSettings();
    settings->setValue ("updateNewest", "99.0.0");
    settings->saveIfNeeded();
    PluginUpdater later;
    later.setSettingsForTests (std::move (settings));
    CHECK (later.isLit());
    CHECK (later.getCheckKey().getButtonText() == "UPDATE READY");
}

TEST_CASE ("0.25.0: after an update, UPDATED TO once; not while the DAW that waits for it runs", "[updates][ui]")
{
    const juce::TemporaryFile file (".settings");
    juce::PropertiesFile::Options options;
    const juce::String current (JucePlugin_VersionString);
    auto settingsWith = [&] (const juce::String& version, int pid)
    {
        auto settings = std::make_unique<juce::PropertiesFile> (file.getFile(), options);
        settings->setValue ("updateJustInstalled", version);
        settings->setValue ("updateHelperPid", pid);
        settings->setValue ("updateNotes", current + "\n- What's new.");
        settings->saveIfNeeded();
        return settings;
    };

    PluginUpdater updater;
    auto& panel = updater.getPanel();

    // Nothing waiting: nothing shown.
    updater.setSettingsForTests (std::make_unique<juce::PropertiesFile> (file.getFile(), options));
    CHECK (! updater.showJustInstalled());

    // The same DAW (this process) that started the helper: the copy hasn't happened yet, so nothing yet.
    updater.setSettingsForTests (settingsWith (current, currentProcessId()));
    CHECK (! updater.showJustInstalled());
    CHECK (! panel.isVisible());

    // The DAW restarted (another process id) and this is the new version: UPDATED TO, with the notes, once.
    updater.setSettingsForTests (settingsWith (current, currentProcessId() + 1));
    CHECK (updater.showJustInstalled());
    CHECK (panel.isVisible());
    CHECK (panel.getState() == UpdatePanel::State::installed);
    CHECK (panel.getTitle() == "UPDATED TO " + current);
    CHECK (panel.getNotes().contains ("What's new."));
    CHECK (panel.close.isVisible());
    panel.close.onClick();
    CHECK (! updater.showJustInstalled());   // (once)

    // Restarted, but still the old version: it didn't install; the folder with the log is offered.
    updater.setSettingsForTests (settingsWith ("99.0.0", currentProcessId() + 1));
    juce::File revealed;
    updater.revealFolder = [&revealed] (const juce::File& f) { revealed = f; };
    CHECK (updater.showJustInstalled());
    CHECK (panel.getState() == UpdatePanel::State::notInstalled);
    CHECK (panel.getTitle() == "THE UPDATE TO 99.0.0 DIDN'T INSTALL");
    CHECK (panel.getSubtitle().contains ("update log.txt"));
    REQUIRE (panel.openFolder.isVisible());
    panel.openFolder.onClick();
    CHECK (revealed == PluginUpdates::downloadFolder());
}

TEST_CASE ("0.25.0: UPDATE with no bundle in the zip, or no loaded bundle found: nothing changed, said why", "[updates][ui]")
{
    const juce::TemporaryFile temp;
    const auto unpacked = temp.getFile().getChildFile ("0.26.0");
    REQUIRE (unpacked.createDirectory());

    const juce::TemporaryFile file (".settings");
    PluginUpdater updater;
    updater.setSettingsForTests (std::make_unique<juce::PropertiesFile> (file.getFile(), juce::PropertiesFile::Options()));
    juce::File revealed;
    updater.revealFolder = [&revealed] (const juce::File& f) { revealed = f; };
    auto& panel = updater.getPanel();

    updater.installFrom (unpacked, "0.26.0", juce::File());
    CHECK (panel.getState() == UpdatePanel::State::failed);
    CHECK (panel.getTitle().contains ("PARAGON PR7-B.VST3"));

    // The bundle's there, but where PR7-B was loaded from isn't known (as in these tests): by hand,
    // with the unpacked folder opened.
    REQUIRE (unpacked.getChildFile ("Paragon PR7-B.vst3").createDirectory());
    updater.installFrom (unpacked, "0.26.0", PluginUpdates::loadedBundle());
    CHECK (panel.getState() == UpdatePanel::State::byHand);
    CHECK (panel.getTitle() == "INSTALL 0.26.0 BY HAND");
    CHECK (panel.getSubtitle().contains ("Paragon PR7-B.vst3"));
    CHECK (revealed == unpacked);
    CHECK (panel.openFolder.isVisible());
    temp.getFile().deleteRecursively();
}

TEST_CASE ("0.25.0: the key and the daily-check toggle sit on SETTINGS; the page covers it", "[updates][ui]")
{
    ParagonX1AudioProcessor processor;
    SettingsPage page (processor);
    page.setSize (1560, 560);
    auto& updater = page.getUpdater();
    CHECK (updater.getCheckKey().getParentComponent() == &page);
    CHECK (updater.getAutoToggle().getParentComponent() == &page);
    CHECK (updater.getCheckKey().isVisible());
    CHECK (page.getLocalBounds().contains (updater.getCheckKey().getBounds()));
    CHECK (! updater.getCheckKey().getBounds().intersects (updater.getAutoToggle().getBounds()));
    CHECK (updater.getPanel().getBounds() == page.getLocalBounds());
    CHECK (! updater.getPanel().isVisible());
}

TEST_CASE ("0.25.0: GitHub really asked (needs the internet)", "[.updates-live]")
{
    auto source = PluginUpdates::source();
    source.currentVersion = "0.1.0";
    const auto answer = checkReleases (source);
    INFO (answer.error);
    REQUIRE (answer.reached);
    CHECK (answer.newer);
    REQUIRE (answer.asset.has_value());
    CHECK (answer.asset->size > 1000000);
    std::printf ("Newest: %s, %d newer releases, this computer's zip: %s (%lld bytes)\n", answer.newest.toRawUTF8(),
                 (int) answer.since.size(), answer.asset->name.toRawUTF8(), (long long) answer.asset->size);
}

//==============================================================================
// GitHub's web pages when its API says no (Updates.cpp, the family's copy): the API answers 60 requests an hour
// per internet address, shared by every family app on the computer and PR7-U, which asks for all of them at once.
TEST_CASE ("Updates: the web pages stand in when GitHub's API says no", "[updates]")
{
    using namespace paragon::updates;
    const juce::String repo = "ARYEZ/Paragon-Example";

    // The latest release's page names its tag; a repository without one shows its releases list instead.
    REQUIRE (tagFromReleasePage ("<head><meta property=\"og:url\" content=\"/ARYEZ/Paragon-Example/releases/tag/v1.4.0\" />")
             == "v1.4.0");
    REQUIRE (tagFromReleasePage ("<meta property=\"og:url\" content=\"/ARYEZ/Paragon-Example/releases\" />").isEmpty());
    REQUIRE (tagFromReleasePage ("<html>nothing</html>").isEmpty());

    // The files list: every download link once (sizes aren't on the page).
    const auto files = assetsFromFilesList (
        "<a href=\"/ARYEZ/Paragon-Example/releases/download/v1.4.0/Example-v1.4.0-Windows-VST3.zip\" rel=\"nofollow\">"
        "<a href=\"/ARYEZ/Paragon-Example/releases/download/v1.4.0/Example-v1.4.0-Windows-VST3.zip\">"
        "<a href=\"/ARYEZ/Paragon-Example/archive/refs/tags/v1.4.0.zip\">"
        "<a href=\"/ARYEZ/Paragon-Example/releases/download/v1.4.0/Example-v1.4.0-Linux-VST3.zip\">");
    REQUIRE (files.size() == 2);
    CHECK (files[0].name == "Example-v1.4.0-Windows-VST3.zip");
    CHECK (files[0].url == "https://github.com/ARYEZ/Paragon-Example/releases/download/v1.4.0/Example-v1.4.0-Windows-VST3.zip");
    CHECK (files[0].size == 0);

    // The tag's CHANGELOG.md: each version's notes; nothing newer than the tag; the files on the tag's release.
    const juce::String changelog = "# Changelog\n\n## 1.5.0\n\n- Not out yet\n\n## 1.4.0\n\n- **New** sound\n- A fix\n\n"
                                   "## 1.3.2\n\n- Older\n\n## 1.2.0\n\n- Oldest\n";
    const auto releases = releasesFromChangelog (changelog, "v1.4.0", files, repo);
    REQUIRE (releases.size() == 3);
    CHECK (releases[0].version == "1.4.0");
    CHECK (releases[0].notes == "- **New** sound\n- A fix");
    CHECK (releases[0].page == "https://github.com/ARYEZ/Paragon-Example/releases/tag/v1.4.0");
    CHECK (releases[0].assets.size() == 2);
    CHECK (releases[1].version == "1.3.2");
    CHECK (releases[1].assets.empty());

    // The answer from them is the API's: every newer version's notes, the zip for this computer.
    UpdateSource source;
    source.repository = repo;
    source.product = "Paragon Example";
    source.currentVersion = "1.3.0";
    source.windowsAsset = "-Windows-VST3.zip";
    source.linuxAsset = "-Linux-VST3.zip";
    const auto answer = answerFrom (source, releases, Platform::windows);
    CHECK (answer.reached);
    CHECK (answer.newer);
    CHECK (answer.newest == "1.4.0");
    CHECK (answer.since.size() == 2);
    REQUIRE (answer.asset.has_value());
    CHECK (answer.asset->name == "Example-v1.4.0-Windows-VST3.zip");
    CHECK (answer.notesText().contains ("1.3.2"));

    // A CHANGELOG without the tag's section (or none at all): the release is still offered, without notes.
    const auto bare = releasesFromChangelog ({}, "v2.0.0", files, repo);
    REQUIRE (bare.size() == 1);
    CHECK (bare[0].version == "2.0.0");
    CHECK (bare[0].assets.size() == 2);

    CHECK (source.latestPageUrl() == "https://github.com/ARYEZ/Paragon-Example/releases/latest");
    CHECK (source.filesListUrl ("v1.4.0") == "https://github.com/ARYEZ/Paragon-Example/releases/expanded_assets/v1.4.0");
    CHECK (source.changelogUrl ("v1.4.0") == "https://raw.githubusercontent.com/ARYEZ/Paragon-Example/v1.4.0/CHANGELOG.md");
}
