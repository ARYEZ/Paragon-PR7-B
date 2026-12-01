#include <catch2/catch_test_macros.hpp>

#include "Parameters.h"
#include "PluginEditor.h"
#include "PluginProcessor.h"
#include "ui/EffectPanel.h"
#include "ui/Finish.h"
#include "ui/UpdatePanel.h"

namespace
{
    juce::Component* findById (juce::Component& parent, const juce::String& id)
    {
        if (parent.getComponentID() == id)
            return &parent;
        for (auto* child : parent.getChildren())
            if (auto* found = findById (*child, id))
                return found;
        return nullptr;
    }
}

// Hidden test (the "[.]" tag): renders the editor to a PNG for reviewing the
// UI without a DAW. Run with:
//   PARAGON_SNAPSHOT=editor.png ./ParagonX1Tests "[snapshot]"
// Optionally set PARAGON_SNAPSHOT_MODEL and PARAGON_SNAPSHOT_IR to file paths
// to show the amp and cabinet slots loaded, and PARAGON_SNAPSHOT_EFFECTS=1 to
// switch on the drive, delay and reverb. PARAGON_SNAPSHOT_PAGE=presets shows
// the rig browser, with a couple of example user rigs, and =settings the SETTINGS page. PARAGON_SNAPSHOT_WIDTH
// sets the window width (default 1280).
template <typename Type>
Type* findType (juce::Component& parent)
{
    if (auto* match = dynamic_cast<Type*> (&parent))
        return match;
    for (auto* child : parent.getChildren())
        if (auto* found = findType<Type> (*child))
            return found;
    return nullptr;
}

TEST_CASE ("Render the editor to a PNG", "[.][snapshot]")
{
    const auto path = juce::SystemStats::getEnvironmentVariable ("PARAGON_SNAPSHOT", "editor.png");

    ParagonX1AudioProcessor processor;
    processor.prepareToPlay (48000.0, 256);

    const auto showPresets = juce::SystemStats::getEnvironmentVariable ("PARAGON_SNAPSHOT_PAGE", {}) == "presets";

    // PARAGON_SNAPSHOT_FINISH=aurora (or neon, white): the Aurora finish;
    // otherwise Obsidian, the default (not saved as the preference).
    const auto finish = juce::SystemStats::getEnvironmentVariable ("PARAGON_SNAPSHOT_FINISH", {});
    Finish::set (finish == "aurora" || finish == "neon" || finish == "white" ? Finish::Type::aurora : Finish::Type::obsidian, false);
    const auto rigFolder = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("ParagonX1SnapshotRigs");
    rigFolder.deleteRecursively();
    processor.useRigFolder (rigFolder);

    if (const auto model = juce::SystemStats::getEnvironmentVariable ("PARAGON_SNAPSHOT_MODEL", {}); model.isNotEmpty())
        processor.loadAmpModel (juce::File (model));
    if (const auto ir = juce::SystemStats::getEnvironmentVariable ("PARAGON_SNAPSHOT_IR", {}); ir.isNotEmpty())
        processor.loadCabinetIR (juce::File (ir));
    REQUIRE (processor.waitForLoads (20000));

    if (juce::SystemStats::getEnvironmentVariable ("PARAGON_SNAPSHOT_EFFECTS", {}) == "1")
        for (const auto* id : { "driveOn", "delayOn", "reverbOn" })
            processor.getParameters().getParameter (id)->setValueNotifyingHost (1.0f);

    // PARAGON_SNAPSHOT_RIG=1: a saved rig loaded on the main page, as in the mockup.
    if (showPresets || juce::SystemStats::getEnvironmentVariable ("PARAGON_SNAPSHOT_RIG", {}) == "1")
    {
        processor.saveCurrentRigAs ("Cyber Drive");
        processor.saveCurrentRigAs ("Sunday Worship Clean");
        processor.loadRig (*processor.getRigLibrary().find (rigFolder.getChildFile (juce::String ("Cyber Drive") + Rig::fileExtension)));
        processor.getParameters().getParameter ("driveGain")->setValueNotifyingHost (0.8f);   // shows the * marker
    }

    // PARAGON_SNAPSHOT_FACTORY=name: that factory rig loaded (and selected on the PRESETS page).
    if (const auto factory = juce::SystemStats::getEnvironmentVariable ("PARAGON_SNAPSHOT_FACTORY", {}); factory.isNotEmpty())
        if (const auto* entry = processor.getRigLibrary().findFactory (factory))
            processor.loadRig (*entry);

    // PARAGON_SNAPSHOT_TUNER=1: the tuner on, hearing an A string 4 cents
    // sharp, and the expression pedal assigned to the wah.
    const auto showTuner = juce::SystemStats::getEnvironmentVariable ("PARAGON_SNAPSHOT_TUNER", {}) == "1";
    if (showTuner)
    {
        auto set = [&] (const char* id, float value)
        {
            auto* p = processor.getParameters().getParameter (id);
            p->setValueNotifyingHost (p->convertTo0to1 (value));
        };
        set ("tunerOn", 1.0f);
        set ("expressionTarget", 2.0f);
        set ("expression", 0.6f);
        set ("expressionMin", 0.2f);

        juce::AudioBuffer<float> buffer (2, 256);
        juce::MidiBuffer midi;
        const auto frequency = 110.0 * std::pow (2.0, 4.0 / 1200.0);
        for (int b = 0, n = 0; b < 100; ++b)
        {
            buffer.clear();
            for (int i = 0; i < 256; ++i, ++n)
                buffer.setSample (0, i, 0.3f * (float) std::sin (juce::MathConstants<double>::twoPi * frequency * n / 48000.0));
            processor.processBlock (buffer, midi);
        }
    }

    // PARAGON_SNAPSHOT_EQ=g1,g2,...,g9 switches the graphic EQ on with these band gains (dB).
    if (const auto eq = juce::SystemStats::getEnvironmentVariable ("PARAGON_SNAPSHOT_EQ", {}); eq.isNotEmpty())
    {
        const auto gains = juce::StringArray::fromTokens (eq, ",", {});
        processor.getParameters().getParameter ("eqOn")->setValueNotifyingHost (1.0f);
        for (int band = 0; band < juce::jmin (gains.size(), ParamIDs::eqBands.size()); ++band)
        {
            auto* p = processor.getParameters().getParameter (ParamIDs::eqBands[band]);
            p->setValueNotifyingHost (p->convertTo0to1 (gains[band].getFloatValue()));
        }
    }

    // PARAGON_SNAPSHOT_EXPRESSION=0..1 sets the expression pedal's position.
    if (const auto pedal = juce::SystemStats::getEnvironmentVariable ("PARAGON_SNAPSHOT_EXPRESSION", {}); pedal.isNotEmpty())
        processor.getParameters().getParameter ("expression")->setValueNotifyingHost (pedal.getFloatValue());

    // PARAGON_SNAPSHOT_PARAMS=id=value,id=value sets any parameters (plain values, e.g. modType=8).
    for (const auto& setting : juce::StringArray::fromTokens (juce::SystemStats::getEnvironmentVariable ("PARAGON_SNAPSHOT_PARAMS", {}), ",", {}))
        if (auto* p = processor.getParameters().getParameter (setting.upToFirstOccurrenceOf ("=", false, false)))
            p->setValueNotifyingHost (p->convertTo0to1 (setting.fromFirstOccurrenceOf ("=", false, false).getFloatValue()));

    std::unique_ptr<juce::AudioProcessorEditor> editor (processor.createEditor());
    // The rack shown (a window opens with it hidden, as PARAGON_SNAPSHOT_RACK=hidden draws it).
    if (auto* view = findType<MainView> (*editor))
        view->setRackShown (juce::SystemStats::getEnvironmentVariable ("PARAGON_SNAPSHOT_RACK", {}) != "hidden");
    if (showTuner)
        for (int i = 0; i < 12; ++i)   // let the editor's timers run: the tuner reads a few times
        {
            juce::Timer::callPendingTimersSynchronously();
            juce::Thread::sleep (40);
        }
    if (showPresets)
        if (auto* tab = dynamic_cast<juce::Button*> (findById (*editor, "presetsTab")))
            tab->onClick();
    if (juce::SystemStats::getEnvironmentVariable ("PARAGON_SNAPSHOT_PAGE", {}) == "settings")
        if (auto* tab = dynamic_cast<juce::Button*> (findById (*editor, "settingsTab")))
            tab->onClick();
    // PARAGON_SNAPSHOT_UPDATE=lit|ready|waiting|installed: CHECK FOR UPDATES with an answer handed in (a
    // made-up newer release): the key and the SETTINGS tab lit, the page with the notes, the update waiting
    // for the DAW to close, or UPDATED TO after it. (A settings file of its own, never the real one.)
    const juce::TemporaryFile updateSettings (".settings");
    if (const auto update = juce::SystemStats::getEnvironmentVariable ("PARAGON_SNAPSHOT_UPDATE", {}); update.isNotEmpty())
        if (auto* page = findType<SettingsPage> (*editor))
        {
            auto& updater = page->getUpdater();
            updater.setSettingsForTests (std::make_unique<juce::PropertiesFile> (updateSettings.getFile(), juce::PropertiesFile::Options()));
            updater.revealFolder = [] (const juce::File&) {};
            juce::String error;
            const auto releases = paragon::updates::parseReleases (R"([
              { "tag_name": "v0.26.0", "draft": false, "prerelease": false, "html_url": "x",
                "body": "- **Graphic EQ for bass.** The bands start at 31 Hz.\n- **Clean blend** on OD / DIST, so the lows stay solid.\n\n## Installing\nDownload the zip.",
                "assets": [ { "name": "ParagonPR7-B-v0.26.0-Windows-VST3.zip", "size": 8123456, "browser_download_url": "w" } ] },
              { "tag_name": "v0.25.1", "draft": false, "prerelease": false, "html_url": "y",
                "body": "- **Faster loading** of NAM models.\n\n## Installing\nDownload the zip.", "assets": [] } ])", error);
            auto source = PluginUpdates::source();
            source.currentVersion = "0.25.0";
            const auto answer = paragon::updates::answerFrom (source, releases, paragon::updates::Platform::windows);
            updater.showAnswer (answer, update == "lit");
            auto& panel = updater.getPanel();
            if (update == "waiting")
                panel.show (UpdatePanel::State::waiting, "THE UPDATE INSTALLS WHEN YOU CLOSE CUBASE",
                            "0.26.0 is unpacked in C:\\Users\\you\\Documents\\Paragon\\Paragon PR7-B\\Updates\\0.26.0. Nothing changes until then; the next time you "
                            "open Paragon PR7-B it says UPDATED TO 0.26.0. A small black window waits for CUBASE to close: leave it open.");
            else if (update == "installed")
                panel.show (UpdatePanel::State::installed, "UPDATED TO 0.26.0", "Paragon PR7-B 0.26.0 is installed. What's new:",
                            answer.notesText (source.notesEndAt));
        }
    // PARAGON_SNAPSHOT_BLOCK=n opens block n's knobs (0 = pitch, 1 = comp ... 7 = glitch ... 11 = lo-fi) in place of the graphic EQ.
    if (const auto block = juce::SystemStats::getEnvironmentVariable ("PARAGON_SNAPSHOT_BLOCK", {}); block.isNotEmpty())
        if (auto* chain = findType<SignalChain> (*editor))
            chain->onSelect (block.getIntValue());
    // PARAGON_SNAPSHOT_RACK_PAGE=n turns the shown block's controls to page n (OD / DIST has two).
    if (const auto rackPage = juce::SystemStats::getEnvironmentVariable ("PARAGON_SNAPSHOT_RACK_PAGE", {}); rackPage.isNotEmpty())
    {
        std::function<void (juce::Component&)> turn = [&] (juce::Component& parent)
        {
            for (auto* child : parent.getChildren())
            {
                if (auto* panel = dynamic_cast<EffectPanel*> (child); panel != nullptr && panel->isVisible())
                    panel->showPage (rackPage.getIntValue());
                turn (*child);
            }
        };
        turn (*editor);
    }
    if (const auto width = juce::SystemStats::getEnvironmentVariable ("PARAGON_SNAPSHOT_WIDTH", {}).getIntValue(); width > 0)
        editor->setSize (width, width * editor->getHeight() / editor->getWidth());
    editor->resized();
    // The FACEPLATE's meters settle as they would over a second of the timer;
    // PARAGON_SNAPSHOT_INPUT=0.3 plays a guitar at that peak into them.
    if (auto* faceplate = findType<Faceplate> (*editor))
    {
        const auto input = (float) juce::SystemStats::getEnvironmentVariable ("PARAGON_SNAPSHOT_INPUT", "0").getDoubleValue();
        // The same note also goes through the processor for half a second,
        // so the compressor's gain-reduction display shows it working.
        if (input > 0.0f)
        {
            juce::AudioBuffer<float> block (2, 256);
            juce::MidiBuffer midi;
            for (int start = 0; start < 24000; start += 256)
            {
                for (int i = 0; i < 256; ++i)
                {
                    const auto sample = input * (float) std::sin (juce::MathConstants<double>::twoPi * 110.0 * (start + i) / 48000.0);
                    block.setSample (0, i, sample);
                    block.setSample (1, i, sample);
                }
                processor.processBlock (block, midi);
            }
        }
        for (int tick = 0; tick < 30; ++tick)
        {
            const float peak[] = { input };
            processor.getFaceplateMeter().pushSamples (peak, 1);
            faceplate->updateMeters();
        }
    }
    const auto image = editor->createComponentSnapshot (editor->getLocalBounds());

    juce::File file (juce::File::getCurrentWorkingDirectory().getChildFile (path));
    file.deleteFile();
    juce::FileOutputStream stream (file);
    REQUIRE (stream.openedOk());
    REQUIRE (juce::PNGImageFormat().writeImageToStream (image, stream));
}
