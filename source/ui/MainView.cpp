#include "MainView.h"

#include "Parameters.h"
#include "ui/Logo.h"
#include "dsp/effects/Modulation.h"

namespace
{
    // The mockup image is 1672 px wide; our canvas is 1600. Every position
    // below is measured off the mockup and scaled by this.
    constexpr float mockScale = (float) MainView::width / 1672.0f;

    juce::Rectangle<float> mockF (float left, float top, float right, float bottom)
    {
        return juce::Rectangle<float>::leftTopRightBottom (left, top, right, bottom) * mockScale;
    }

    juce::Rectangle<int> mock (float left, float top, float right, float bottom)
    {
        return mockF (left, top, right, bottom).toNearestInt();
    }

    juce::Point<float> mockPoint (float x, float y) { return juce::Point<float> (x, y) * mockScale; }

    // Header groups.
    const auto tabsGroup = mockF (336, 10, 795, 55);
    const auto rigGroup = mockF (838, 10, 1135, 55);
    const auto tempoGroup = mockF (1250, 13, 1413, 52);
    constexpr float tempoDividerX = 1338;

    // The pedal unit (component bounds include room for its glow).
    const auto pedalBounds = mock (126, 68, 1552, 564);

    // The 2 x 3 button cluster: column centres and row tops.
    constexpr float clusterX[] = { 918, 975, 1032 };
    constexpr float clusterLabelY[] = { 119, 160 };
    constexpr float clusterButtonY[] = { 136, 177 };

    // Footswitch pads' left edges; each is 154 wide.
    constexpr float footswitchX[] = { 228, 517, 807, 1090 };

    void styleInkLabel (juce::Label& label, float size)
    {
        label.setFont (juce::FontOptions (size, juce::Font::bold));
        label.setColour (juce::Label::textColourId, ParagonColours::ink);
        label.setJustificationType (juce::Justification::centred);
        label.setInterceptsMouseClicks (false, false);
    }
}

//==============================================================================
InkArrowButton::InkArrowButton (const juce::String& name, float direction) : juce::Button (name)
{
    path.addTriangle (0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 0.5f);
    path.applyTransform (juce::AffineTransform::rotation (juce::MathConstants<float>::twoPi * direction, 0.5f, 0.5f));
}

void InkArrowButton::paintButton (juce::Graphics& g, bool, bool down)
{
    auto p = path;
    const auto offset = down ? 1.0f : 0.0f;
    p.applyTransform (path.getTransformToScaleToFit (offset, offset, (float) getWidth() - 3.0f, (float) getHeight() - 3.0f, false));
    juce::DropShadow (juce::Colours::black.withAlpha (0.3f), down ? 2 : 4, {}).drawForPath (g, p);
    g.setColour (Finish::ink());
    g.fillPath (p);
}

//==============================================================================
GainColumn::GainColumn (const juce::String& title, juce::AudioProcessorValueTreeState& parameters,
                        const juce::String& parameterId, LevelMeterSource& meterSource)
    : attachment (parameters, parameterId, knob),
      meter (meterSource)
{
    titleLabel.setText (title, juce::dontSendNotification);
    titleLabel.setJustificationType (juce::Justification::centred);
    titleLabel.setFont (juce::FontOptions (14.5f, juce::Font::bold));

    // Set on the knob itself: the editor's look-and-feel is attached after the
    // knob's value box has already been created, so it wouldn't pick these up.
    knob.setColour (juce::Slider::textBoxTextColourId, ParagonColours::accent);
    knob.setColour (juce::Slider::textBoxOutlineColourId, juce::Colours::transparentBlack);
    knob.setTextBoxStyle (juce::Slider::TextBoxBelow, false, 80, 22);
    knob.setDoubleClickReturnValue (true, 0.0);   // double-click resets to 0 dB

    addAndMakeVisible (titleLabel);
    addAndMakeVisible (knob);
    addAndMakeVisible (meter);
}

void GainColumn::paint (juce::Graphics& g)
{
    DockStyle::drawPanel (g, getLocalBounds().toFloat());
}

void GainColumn::resized()
{
    // Proportions from the mockup: title, a compact knob, its value in
    // orange, then a tall slim meter.
    auto area = getLocalBounds();
    titleLabel.setBounds (area.withHeight (26).withY (14));
    knob.setBounds (juce::Rectangle<int> (76, 92).withCentre ({ area.getCentreX(), 86 }));
    meter.setBounds (juce::Rectangle<int> (46, 0).withX (area.getCentreX() - 26).withY (146).withBottom (area.getBottom() - 22));
}

//==============================================================================
MainView::MainView (ParagonX1AudioProcessor& processorToShow)
    : audioProcessor (processorToShow),
      inputColumn ("INPUT", processorToShow.getParameters(), ParamIDs::inputGain, processorToShow.getInputMeter()),
      outputColumn ("OUTPUT", processorToShow.getParameters(), ParamIDs::outputGain, processorToShow.getOutputMeter()),
      bypassAttachment (processorToShow.getParameters(), ParamIDs::bypass, bypassButton),
      tunerAttachment (processorToShow.getParameters(), ParamIDs::tunerOn, tunerPedal),
      muteAttachment (processorToShow.getParameters(), ParamIDs::tunerMute, mutePedal),
      rigLevelAttachment (processorToShow.getParameters(), ParamIDs::rigLevel, rigLevelKnob),
      presenceAttachment (processorToShow.getParameters(), ParamIDs::presence, presenceKnob),
      ampSlot ("AMP", "*.nam", "Load / Edit NAM Model",
               processorToShow.getParameters(), ParamIDs::ampOn),
      cabSlot ("CABINET", "*.wav;*.aif;*.aiff;*.flac", "Load / Edit IR",
               processorToShow.getParameters(), ParamIDs::cabOn),
      expressionPedal (processorToShow),
      tunerReader (processorToShow),
      faceplate (processorToShow),
      expressionPanel (processorToShow.getParameters()),
      eqPanel (processorToShow.getParameters()),
      // Each block in the red to pink to orange of the PR7 family's chains, by
      // its place in the chain: red first, orange last.
      signalChain (processorToShow.getParameters(), {
          { "PITCH", Icons::Type::pitch, ParagonColours::chainColour (pitchBlock, numBlocks), juce::String (ParamIDs::octOn) + "," + ParamIDs::freezeOn },
          { "COMP / GATE", Icons::Type::comp, ParagonColours::chainColour (compBlock, numBlocks), ParamIDs::compOn },
          { "FILTER / PITCH", Icons::Type::filterPitch, ParagonColours::chainColour (filterPitchBlock, numBlocks), ParamIDs::fpOn },
          { "OD / DIST", Icons::Type::drive, ParagonColours::chainColour (driveBlock, numBlocks), ParamIDs::driveOn },
          { "NAMP", Icons::Type::amp, ParagonColours::chainColour (ampBlock, numBlocks), ParamIDs::ampOn },
          { "CABINET IR", Icons::Type::cabinet, ParagonColours::chainColour (cabBlock, numBlocks), ParamIDs::cabOn },
          { "EQ", Icons::Type::eq, ParagonColours::chainColour (eqBlock, numBlocks), juce::String (ParamIDs::eqOn) + "," + ParamIDs::eqUltraLo + "," + ParamIDs::eqUltraHi },
          { "GLITCH", Icons::Type::glitch, ParagonColours::chainColour (glitchBlock, numBlocks), ParamIDs::glitchOn },
          { "MOD", Icons::Type::modulation, ParagonColours::chainColour (modBlock, numBlocks), ParamIDs::modOn },   // MODULATION: short, to fit twelve blocks
          { "DELAY", Icons::Type::delay, ParagonColours::chainColour (delayBlock, numBlocks), ParamIDs::delayOn },
          { "REVERB", Icons::Type::reverb, ParagonColours::chainColour (reverbBlock, numBlocks), ParamIDs::reverbOn },
          { "LO-FI", Icons::Type::loFi, ParagonColours::chainColour (loFiBlock, numBlocks), ParamIDs::lofiOn } }),
      rigBrowser (processorToShow),
      settingsPage (processorToShow)
{
    auto& state = processorToShow.getParameters();

    //==========================================================================
    // Header
    for (auto* tab : { &processorTab, &presetsTab, &settingsTab })
    {
        tab->setClickingTogglesState (true);
        tab->setRadioGroupId (100);
        addAndMakeVisible (*tab);
    }
    processorTab.setToggleState (true, juce::dontSendNotification);
    processorTab.setComponentID ("processorTab");
    presetsTab.setComponentID ("presetsTab");
    settingsTab.setComponentID ("settingsTab");
    processorTab.onClick = [this] { showPage (Page::processor); };
    presetsTab.onClick = [this] { showPage (Page::presets); };
    settingsTab.onClick = [this] { showPage (Page::settings); };

    previousRig.onClick = [this] { audioProcessor.stepRig (-1); };
    nextRig.onClick = [this] { audioProcessor.stepRig (1); };
    rigNameButton.getProperties().set (ParagonLookAndFeel::plainTextProperty, 19.0f);
    rigNameButton.setColour (juce::TextButton::textColourOffId, ParagonColours::accent);
    rigNameButton.setTooltip ("The current rig. * means it has changed since it was loaded or saved. Click to browse rigs.");
    rigNameButton.onClick = [this] { showPage (Page::presets); };

    // Tempo: shows the DAW's tempo, or the tapped one (in orange) once TAP
    // has been used. Clicking a tapped tempo goes back to following the DAW.
    tempoButton.getProperties().set (ParagonLookAndFeel::plainTextProperty, 14.0f);
    tempoButton.onClick = [this] { audioProcessor.clearTappedTempo(); refreshPerformance(); };
    tapButton.onClick = [this] { if (! headerTapHold.consumeHold()) tap(); };
    tapButton.addMouseListener (&headerTapHold, false);
    headerTapHold.onHold = [this] { toggleTuner(); };
    undoButton.onClick = [this] { audioProcessor.undo(); };
    redoButton.onClick = [this] { audioProcessor.redo(); };
    saveButton.onClick = [this] { saveRig(); };
    settingsButton.onClick = [this] { showPage (page == Page::settings ? Page::processor : Page::settings); };

    for (auto* component : std::initializer_list<juce::Component*> { &previousRig, &nextRig, &rigNameButton, &tempoButton, &tapButton,
                                                                      &undoButton, &redoButton, &saveButton, &settingsButton,
                                                                      &inputColumn, &outputColumn })
        addAndMakeVisible (component);

    //==========================================================================
    // The pedal unit
    display.onClick = [this] { showPage (Page::presets); };
    rigUp.onClick = [this] { audioProcessor.stepRig (-1); };
    rigDown.onClick = [this] { audioProcessor.stepRig (1); };

    for (auto* button : { &pedalSave, &pedalSaveAs, &bypassButton, &undoPedal, &redoPedal, &tunerPedal, &mutePedal, &tapPedal })
        button->getProperties().set (ParagonLookAndFeel::pedalButtonProperty, true);
    pedalSave.onClick = [this] { saveRig(); };
    pedalSaveAs.onClick = [this] { rigBrowser.promptSaveAs(); };
    bypassButton.setClickingTogglesState (true);
    bypassButton.setTooltip ("Bypass the whole plugin (the same as your DAW's bypass button)");

    undoPedal.setTooltip ("Undo the last change (Ctrl+Z)");
    redoPedal.setTooltip ("Redo (Ctrl+Shift+Z)");
    undoPedal.onClick = [this] { audioProcessor.undo(); };
    redoPedal.onClick = [this] { audioProcessor.redo(); };
    tunerPedal.setClickingTogglesState (true);
    tunerPedal.setTooltip ("Tuner: shows the note you're playing on the screen");
    mutePedal.setClickingTogglesState (true);
    mutePedal.setTooltip ("Mute the output while the tuner is on, so you can tune silently");
    tapPedal.setTooltip ("Tap the tempo for the delay (its light flashes in time). Hold to open the tuner.");
    tapPedal.onClick = [this] { if (! pedalTapHold.consumeHold()) tap(); };
    tapPedal.addMouseListener (&pedalTapHold, false);
    pedalTapHold.onHold = [this] { toggleTuner(); };

    // The cluster's labels are printed in red, as in the mockup.
    for (auto* label : { &undoLabel, &redoLabel, &bypassLabel, &tunerLabel, &muteLabel, &tapLabel })
    {
        styleInkLabel (*label, 9.5f);
        label->setColour (juce::Label::textColourId, ParagonColours::glow.darker (0.15f));
    }
    styleInkLabel (holdLabel, 8.0f);
    holdLabel.setColour (juce::Label::textColourId, ParagonColours::glow.darker (0.15f));

    for (auto* knob : { &rigLevelKnob, &presenceKnob })
    {
        knob->getProperties().set (ParagonLookAndFeel::pedalKnobProperty, true);
        knob->setDoubleClickReturnValue (true, 0.0);
        knob->setPopupDisplayEnabled (true, true, this);   // shows the value while dragging
    }
    rigLevelKnob.setTooltip ("This rig's volume, saved with the rig: use it to balance rigs. "
                             "The OUTPUT knob on the right is the overall volume.");
    presenceKnob.setTooltip ("Cut or boost the top end (above about 3.5 kHz) after the cabinet, like an amp's presence control.");
    styleInkLabel (rigLevelLabel, 12.5f);
    styleInkLabel (presenceLabel, 12.5f);

    ampSlot.onLoad = [this] (const juce::File& file) { audioProcessor.loadAmpModel (file); };
    ampSlot.onClear = [this] { audioProcessor.clearAmpModel(); };
    ampSlot.onTitleClicked = [this] { selectBlock (ampBlock); };
    cabSlot.onLoad = [this] (const juce::File& file) { audioProcessor.loadCabinetIR (file); };
    cabSlot.onClear = [this] { audioProcessor.clearCabinetIR(); };
    cabSlot.onTitleClicked = [this] { selectBlock (cabBlock); };
    rigSlot.onStep = [this] (int direction) { audioProcessor.stepRig (direction); };
    rigSlot.onOpen = [this] { showPage (Page::presets); };

    tunerReader.onReading = [this] (const TunerReader::Reading& reading)
    {
        tunerState.hasNote = reading.hasNote;
        tunerState.note = reading.note.name;
        tunerState.octave = reading.note.octave;
        tunerState.cents = reading.note.cents;
        tunerState.frequency = reading.frequency;
        refreshRig();
    };

    // The four footswitches, in signal-chain order. Footswitch 4 switches
    // delay and reverb together; clicking its name shows the delay's knobs.
    footswitches[0] = std::make_unique<Footswitch> (1, "COMP / GATE", state, juce::StringArray { ParamIDs::compOn });
    footswitches[0]->describe = [this]
    {
        const auto type = juce::roundToInt (rawValue (ParamIDs::compType));
        auto text = type == (int) effects::CompGate::Type::lumen    ? "Lumen  Comp " + valueText (ParamIDs::lumenCompression) + "  Release " + valueText (ParamIDs::lumenRelease)
                  : type == (int) effects::CompGate::Type::daybreak ? "Daybreak  Comp " + valueText (ParamIDs::compAmount)
                                                                     : valueText (ParamIDs::compThreshold) + "  " + valueText (ParamIDs::compRatio);
        if (audioProcessor.getParameters().getRawParameterValue (ParamIDs::gateThreshold)->load() > effects::CompGate::gateOffDb)
            text << "  + gate";
        return text;
    };
    footswitches[1] = std::make_unique<Footswitch> (2, "OD / DISTORTION", state, juce::StringArray { ParamIDs::driveOn });
    footswitches[1]->describe = [this]
    {
        const auto model = juce::roundToInt (rawValue (ParamIDs::driveType));
        auto text = model == (int) effects::Drive::Model::gotham ? "Gotham  Drive " + valueText (ParamIDs::gothamDrive) + "  Blend " + valueText (ParamIDs::gothamBlend)
                  : model == (int) effects::Drive::Model::halo   ? "Halo  Fuzz " + valueText (ParamIDs::haloFuzz)
                                                                 : "Obsidian  Drive " + valueText (ParamIDs::driveGain) + "  Blend " + valueText (ParamIDs::dualBlend);
        if (rawValue (ParamIDs::driveSplit) > 0.5f)
            text << "  + split";
        return text;
    };
    footswitches[2] = std::make_unique<Footswitch> (3, "MODULATION", state, juce::StringArray { ParamIDs::modOn });
    footswitches[2]->describe = [this]
    {
        return valueText (ParamIDs::modType) + "  " + valueText (rawValue (ParamIDs::modSync) > 0.5f ? ParamIDs::modSync : ParamIDs::modRate);
    };
    footswitches[3] = std::make_unique<Footswitch> (4, "REVERB / DELAY", state, juce::StringArray { ParamIDs::delayOn, ParamIDs::reverbOn });
    footswitches[3]->describe = [this]
    {
        const auto synced = audioProcessor.getParameters().getRawParameterValue (ParamIDs::delaySync)->load() > 0.5f;
        return valueText (ParamIDs::delayType) + " " + valueText (synced ? ParamIDs::delaySync : ParamIDs::delayTime)
             + "  " + valueText (ParamIDs::reverbType) + " " + valueText (ParamIDs::reverbMix);
    };
    const int footswitchBlocks[] = { compBlock, driveBlock, modBlock, delayBlock };
    for (size_t i = 0; i < footswitches.size(); ++i)
    {
        footswitches[i]->onSelect = [this, block = footswitchBlocks[i]] { selectBlock (block); };
        footswitches[i]->refresh();
    }

    addAndMakeVisible (pedal);   // first, so everything on the pedal sits on top of it
    processorPage = { &pedal, &display, &rigUp, &rigDown, &pedalSave, &pedalSaveAs, &bypassButton,
                      &undoPedal, &redoPedal, &tunerPedal, &mutePedal, &tapPedal,
                      &undoLabel, &redoLabel, &bypassLabel, &tunerLabel, &muteLabel, &tapLabel, &holdLabel,
                      &rigLevelKnob, &presenceKnob, &rigLevelLabel, &presenceLabel,
                      &ampSlot, &cabSlot, &rigSlot, &expressionPedal,
                      &faceplate, &expressionPanel };
    for (auto& footswitch : footswitches)
        processorPage.push_back (footswitch.get());
    for (auto* component : processorPage)
        addAndMakeVisible (component);

    //==========================================================================
    // Edit panels, one per block, shown in place of the rig summary. Each
    // starts with the block's on switch.
    using Group = EffectPanel::Group;
    // The compressor's TYPE shows only its own knobs: Classic's THRESHOLD and
    // RATIO, Daybreak's COMP, DETAIL, MIX and INTENSITY, or Lumen's
    // COMPRESSION, RELEASE and PAD.
    panels[pitchBlock] = std::make_unique<EffectPanel> (state, std::vector<Group> {
        { "TUNING", { { ParamIDs::pitchTune, "TUNING" } } },
        { "OCTAVER", { { ParamIDs::octOn, "ON" }, { ParamIDs::octSubTwo, "2 DOWN" }, { ParamIDs::octSubOne, "1 DOWN" },
                       { ParamIDs::octDry, "DRY" }, { ParamIDs::octUp, "1 UP" } } },
        { "FREEZE", { { ParamIDs::freezeOn, "FREEZE" }, { ParamIDs::freezeLevel, "LEVEL" }, { ParamIDs::freezeAttack, "ATTACK" },
                      { ParamIDs::freezeRelease, "RELEASE" } } } });
    const auto compIs = [this] (effects::CompGate::Type type)
    {
        return [this, type] { return juce::roundToInt (rawValue (ParamIDs::compType)) == (int) type; };
    };
    const auto classic = compIs (effects::CompGate::Type::classic), daybreak = compIs (effects::CompGate::Type::daybreak),
               lumen = compIs (effects::CompGate::Type::lumen);
    panels[compBlock] = std::make_unique<EffectPanel> (state, std::vector<Group> {
        { "COMPRESSOR", { { ParamIDs::compOn, "ON" }, { ParamIDs::compType, "TYPE" },
                          { ParamIDs::compThreshold, "THRESHOLD", classic, true }, { ParamIDs::compRatio, "RATIO", classic, true },
                          { ParamIDs::compAmount, "COMP", daybreak, true }, { ParamIDs::compDetail, "DETAIL", daybreak, true },
                          { ParamIDs::compMix, "MIX", daybreak, true }, { ParamIDs::compIntensity, "INTENSITY", daybreak, true },
                          { ParamIDs::lumenCompression, "COMPRESSION", lumen, true }, { ParamIDs::lumenRelease, "RELEASE", lumen, true },
                          { ParamIDs::lumenPad, "PAD -15", lumen, true },
                          { ParamIDs::compLevel, "LEVEL" } } },
        { "NOISE GATE", { { ParamIDs::gateThreshold, "THRESHOLD" } } } });
    panels[compBlock]->setMeter ([this] { return audioProcessor.getCompGainReductionDb(); });
    const auto fpIs = [this] (effects::FilterPitch::Type type)
    {
        return [this, type] { return juce::roundToInt (rawValue (ParamIDs::fpType)) == (int) type; };
    };
    // MAGNETAR has its own DRY and FX levels instead of MIX, as on its pedal.
    const auto magnetar = fpIs (effects::FilterPitch::Type::magnetar);
    panels[filterPitchBlock] = std::make_unique<EffectPanel> (state, std::vector<Group> {
        { "FILTER / PITCH", { { ParamIDs::fpOn, "ON" }, { ParamIDs::fpType, "TYPE" },
                              { ParamIDs::fpSensitivity, "SENSITIVITY", fpIs (effects::FilterPitch::Type::autoWah) },
                              { ParamIDs::fpResonance, "RESONANCE", [autoWah = fpIs (effects::FilterPitch::Type::autoWah),
                                                                      talkBox = fpIs (effects::FilterPitch::Type::talkBox)] { return autoWah() || talkBox(); } },
                              { ParamIDs::fpInterval, "INTERVAL", fpIs (effects::FilterPitch::Type::pitchShifter) },
                              { ParamIDs::fpXpProgram, "PROGRAM", fpIs (effects::FilterPitch::Type::whammyWah) },
                              { ParamIDs::magnetarDry, "DRY", magnetar, true }, { ParamIDs::magnetarFx, "FX", magnetar, true },
                              { ParamIDs::magnetarDecay, "DECAY", magnetar, true }, { ParamIDs::magnetarQ, "Q", magnetar, true },
                              { ParamIDs::magnetarSens, "SENS", magnetar, true },
                              { ParamIDs::fpMix, "MIX", [magnetar] { return ! magnetar(); }, true } } } });
    // Each model's knobs, in the order of the pedal it's modelled on; OUTPUT is shared.
    const auto isGotham = [this] { return juce::roundToInt (rawValue (ParamIDs::driveType)) == (int) effects::Drive::Model::gotham; };
    const auto isObsidian = [this] { return juce::roundToInt (rawValue (ParamIDs::driveType)) == (int) effects::Drive::Model::obsidian; };
    const auto isHalo = [this] { return juce::roundToInt (rawValue (ParamIDs::driveType)) == (int) effects::Drive::Model::halo; };
    const auto isSplit = [this] { return rawValue (ParamIDs::driveSplit) > 0.5f; };
    // Too many for one row at full size, so two pages: the pedal itself, then
    // its EQ and SPLIT.
    panels[driveBlock] = std::make_unique<EffectPanel> (state, std::vector<Group> {
        { "OD / DISTORTION", { { ParamIDs::driveOn, "ON" }, { ParamIDs::driveType, "MODEL" },
                               { ParamIDs::dualBlend, "BLEND", isObsidian, true }, { ParamIDs::dualLevel, "LEVEL", isObsidian, true },
                               { ParamIDs::driveGain, "DRIVE", isObsidian, true }, { ParamIDs::dualMod, "MOD", isObsidian, true },
                               { ParamIDs::dualGrowl, "GROWL", isObsidian, true }, { ParamIDs::dualBite, "BITE", isObsidian, true },
                               { ParamIDs::gothamLevel, "LEVEL", isGotham, true }, { ParamIDs::gothamBlend, "BLEND", isGotham, true },
                               { ParamIDs::gothamDrive, "DRIVE", isGotham, true }, { ParamIDs::gothamPresence, "PRESENCE", isGotham, true },
                               { ParamIDs::haloFuzz, "FUZZ", isHalo, true },
                               { ParamIDs::driveLevel, "OUTPUT" } }, 0 },
        { "EQ", { { ParamIDs::dualBass, "BASS", isObsidian, true }, { ParamIDs::dualMid, "MID", isObsidian, true },
                  { ParamIDs::dualTreble, "TREBLE", isObsidian, true },
                  { ParamIDs::gothamTreble, "TREBLE", isGotham, true }, { ParamIDs::gothamBass, "BASS", isGotham, true } }, 1 },
        { "SPLIT", { { ParamIDs::driveSplit, "SPLIT" }, { ParamIDs::driveSplitHz, "SPLIT HZ", isSplit },
                     { ParamIDs::driveSplitLows, "LOWS", isSplit } }, 1 } });
    panels[driveBlock]->setPages ({ "PEDAL", "EQ / SPLIT" });
    // The DI's POINT and PHASE only matter once some DI is blended in.
    const auto diBlended = [this] { return rawValue (ParamIDs::ampDiBlend) > 0.0f; };
    panels[ampBlock] = std::make_unique<EffectPanel> (state, std::vector<Group> {
        { "AMP (NAM)", { { ParamIDs::ampOn, "ON" }, { ParamIDs::ampNormalise, "NORMALISE" }, { ParamIDs::presence, "PRESENCE" },
                         { ParamIDs::rigLevel, "RIG LEVEL" } } },
        { "DI", { { ParamIDs::ampDiBlend, "BLEND" }, { ParamIDs::ampDiPoint, "POINT", diBlended },
                  { ParamIDs::ampDiPhase, "PHASE", diBlended } } } });
    panels[cabBlock] = std::make_unique<EffectPanel> (state, std::vector<Group> {
        { "CABINET (IR)", { { ParamIDs::cabOn, "ON" }, { ParamIDs::presence, "PRESENCE" } } } });
    // AEON (the flanger) adds its pedal's MANUAL and RES.
    const auto isAeon = [this] { return juce::roundToInt (rawValue (ParamIDs::modType)) == (int) effects::Modulation::Type::flanger; };
    panels[modBlock] = std::make_unique<EffectPanel> (state, std::vector<Group> {
        { "MODULATION", { { ParamIDs::modOn, "ON" }, { ParamIDs::modType, "TYPE" }, { ParamIDs::modSync, "SYNC" },
                          { ParamIDs::modManual, "MANUAL", isAeon, true },
                          { ParamIDs::modRate, "RATE", [this] { return rawValue (ParamIDs::modSync) < 0.5f; } },
                          { ParamIDs::modDepth, "DEPTH" },
                          { ParamIDs::modRes, "RES", isAeon, true },
                          { ParamIDs::modMix, "MIX", [this] {
                              return effects::Modulation::usesMix ((effects::Modulation::Type) juce::roundToInt (rawValue (ParamIDs::modType))); } } } } });
    panels[delayBlock] = std::make_unique<EffectPanel> (state, std::vector<Group> {
        { "DELAY", { { ParamIDs::delayOn, "ON" }, { ParamIDs::delayType, "TYPE" }, { ParamIDs::delaySync, "SYNC" },
                     { ParamIDs::delayTime, "TIME", [this] { return rawValue (ParamIDs::delaySync) < 0.5f; } },
                     { ParamIDs::delayFeedback, "FEEDBACK" }, { ParamIDs::delayTone, "TONE" }, { ParamIDs::delayMix, "MIX" }, { ParamIDs::delayDuck, "DUCK" },
                     { ParamIDs::delayPingPong, "PING-PONG" } } } });
    panels[reverbBlock] = std::make_unique<EffectPanel> (state, std::vector<Group> {
        { "REVERB", { { ParamIDs::reverbOn, "ON" }, { ParamIDs::reverbType, "TYPE" }, { ParamIDs::reverbSize, "SIZE" },
                      { ParamIDs::reverbPreDelay, "PRE-DELAY" }, { ParamIDs::reverbTone, "TONE" }, { ParamIDs::reverbMix, "MIX" },
                      { ParamIDs::reverbDuck, "DUCK" } } } });
    // GLITCH's LENGTH is a time, or a note value while synced: the one that
    // applies shows.
    const auto glitchSynced = [this] { return rawValue (ParamIDs::glitchSync) > 0.5f; };
    const auto glitchFree = [this] { return rawValue (ParamIDs::glitchSync) <= 0.5f; };
    panels[glitchBlock] = std::make_unique<EffectPanel> (state, std::vector<Group> {
        { "GLITCH", { { ParamIDs::glitchOn, "ON" }, { ParamIDs::glitchMode, "MODE" }, { ParamIDs::glitchPosition, "POSITION" },
                      { ParamIDs::glitchSync, "SYNC" },
                      { ParamIDs::glitchTime, "LENGTH", glitchFree, true }, { ParamIDs::glitchDivision, "LENGTH", glitchSynced, true },
                      { ParamIDs::glitchDensity, "DENSITY" }, { ParamIDs::glitchPitch, "PITCH" }, { ParamIDs::glitchChaos, "CHAOS" },
                      { ParamIDs::glitchMix, "MIX" } } } });
    panels[loFiBlock] = std::make_unique<EffectPanel> (state, std::vector<Group> {
        { "LO-FI", { { ParamIDs::lofiOn, "ON" }, { ParamIDs::lofiType, "TYPE" }, { ParamIDs::lofiAmount, "AMOUNT" },
                     { ParamIDs::lofiNoise, "NOISE" }, { ParamIDs::lofiMix, "MIX" }, { ParamIDs::lofiLevel, "LEVEL" } } } });
    // Each panel's header and accents in its block's colour in the chain.
    const Icons::Type headers[] = { Icons::Type::pitch, Icons::Type::comp, Icons::Type::filterPitch, Icons::Type::drive,
                                    Icons::Type::amp, Icons::Type::cabinet, Icons::Type::eq, Icons::Type::glitch,
                                    Icons::Type::modulation, Icons::Type::delay, Icons::Type::reverb, Icons::Type::loFi };
    const char* titles[] = { "PITCH", "COMP / GATE", "FILTER / PITCH", "OD / DISTORTION", "AMP (NAM)", "CABINET (IR)", "GRAPHIC EQ", "GLITCH", "MODULATION", "DELAY", "REVERB", "LO-FI" };
    for (size_t i = 0; i < panels.size(); ++i)
    {
        if (panels[i] == nullptr)
            continue;
        panels[i]->setHeader (headers[i], ParagonColours::chainColour ((int) i, numBlocks), titles[i]);
        addChildComponent (*panels[i]);
    }
    eqPanel.setAccent (ParagonColours::chainColour (eqBlock, numBlocks));
    addChildComponent (eqPanel);

    closePanel.setTooltip ("Back to the graphic EQ");
    closePanel.setColour (juce::TextButton::buttonColourId, juce::Colour (0xff151217));
    closePanel.onClick = [this] { selectBlock (eqBlock); };
    addChildComponent (closePanel);


    // Clicking a block in the chain means "edit this": it brings a hidden
    // rack back. (Stomping a footswitch doesn't.)
    signalChain.onSelect = [this] (int block)
    {
        setRackShown (true);
        selectBlock (block);
    };
    addAndMakeVisible (signalChain);

    rackButton.setComponentID ("rackButton");
    rackButton.setTooltip ("Hide the rack to keep the window small; click a block in the signal chain to bring it back");
    rackButton.setColour (juce::TextButton::buttonColourId, juce::Colour (0xff151217));
    rackButton.onClick = [this] { setRackShown (! rackShown); };
    processorPage.push_back (&rackButton);
    addAndMakeVisible (rackButton);
    addChildComponent (rigBrowser);
    addChildComponent (settingsPage);

    selectBlock (eqBlock);   // the dock shows the graphic EQ until another block is picked

    audioProcessor.rigBroadcaster.addChangeListener (this);
    audioProcessor.statusBroadcaster.addChangeListener (this);
    changeListenerCallback (nullptr);
    Finish::changes().addChangeListener (this);
    applyFinish();
    applyRackView();

    // CHECK FOR UPDATES: a mark on the SETTINGS tab when a newer version is ready. In a DAW (not
    // in the tests, where the processor isn't loaded as a plug-in): after an update, the first
    // window opens on SETTINGS saying UPDATED TO (once); and the quiet daily check.
    auto& updater = settingsPage.getUpdater();
    updater.onLitChanged = [this] { repaint (settingsTab.getBounds().expanded (8)); };
    if (audioProcessor.wrapperType != juce::AudioProcessor::wrapperType_Undefined)
    {
        if (updater.showJustInstalled())
            showPage (Page::settings);
        updater.checkIfDue();
    }

    // The modified marker, tempo and undo state can change from the audio
    // thread or the host, so poll them. 30 Hz for the TAP light's flash.
    startTimerHz (30);
    timerCallback();

    setWantsKeyboardFocus (true);
}

MainView::~MainView()
{
    Finish::changes().removeChangeListener (this);
    audioProcessor.statusBroadcaster.removeChangeListener (this);
    audioProcessor.rigBroadcaster.removeChangeListener (this);
}

juce::String MainView::valueText (const char* parameterId) const
{
    return audioProcessor.getParameters().getParameter (parameterId)->getCurrentValueAsText();
}

float MainView::rawValue (const char* parameterId) const
{
    return audioProcessor.getParameters().getRawParameterValue (parameterId)->load();
}

void MainView::selectBlock (int block)
{
    // The selected block's knobs fill the middle of the dock; the graphic EQ is the default.
    selectedBlock = block;
    const auto rackVisible = page == Page::processor && rackShown;
    faceplate.setVisible (rackVisible);
    expressionPanel.setVisible (rackVisible);
    for (size_t i = 0; i < panels.size(); ++i)
        if (panels[i] != nullptr)
            panels[i]->setVisible ((int) i == block && rackVisible);
    eqPanel.setVisible (block == eqBlock && rackVisible);
    closePanel.setVisible (block != eqBlock && rackVisible);
    layoutDock();

    // The FACEPLATE: the block as hardware, each its own.
    struct About { const char* title; Icons::Type icon; juce::String onIds; const char* typeId; };
    const About about[] = {
        { "PITCH", Icons::Type::pitch, juce::String (ParamIDs::octOn) + "," + ParamIDs::freezeOn, "" },
        { "COMP / GATE", Icons::Type::comp, ParamIDs::compOn, ParamIDs::compType },
        { "FILTER / PITCH", Icons::Type::filterPitch, ParamIDs::fpOn, ParamIDs::fpType },
        { "OD / DIST", Icons::Type::drive, ParamIDs::driveOn, ParamIDs::driveType },
        { "NAMP", Icons::Type::amp, ParamIDs::ampOn, "" },
        { "CABINET IR", Icons::Type::cabinet, ParamIDs::cabOn, "" },
        { "GRAPHIC EQ", Icons::Type::eq, juce::String (ParamIDs::eqOn) + "," + ParamIDs::eqUltraLo + "," + ParamIDs::eqUltraHi, "" },
        { "GLITCH", Icons::Type::glitch, ParamIDs::glitchOn, ParamIDs::glitchMode },
        { "MODULATION", Icons::Type::modulation, ParamIDs::modOn, ParamIDs::modType },
        { "DELAY", Icons::Type::delay, ParamIDs::delayOn, ParamIDs::delayType },
        { "REVERB", Icons::Type::reverb, ParamIDs::reverbOn, ParamIDs::reverbType },
        { "LO-FI", Icons::Type::loFi, ParamIDs::lofiOn, ParamIDs::lofiType } };
    static_assert (std::size (about) == numBlocks);
    const auto& shown = about[(size_t) juce::jlimit (0, numBlocks - 1, block)];
    const auto unit = [block]
    {
        switch (block)
        {
            case pitchBlock:       return Faceplate::Unit::pitch;
            case compBlock:        return Faceplate::Unit::dynamics;
            case filterPitchBlock: return Faceplate::Unit::filterPitch;
            case driveBlock:       return Faceplate::Unit::drive;
            case ampBlock:         return Faceplate::Unit::amp;
            case cabBlock:         return Faceplate::Unit::cabinet;
            case eqBlock:          return Faceplate::Unit::eq;
            case glitchBlock:      return Faceplate::Unit::glitch;
            case modBlock:         return Faceplate::Unit::modulation;
            case delayBlock:       return Faceplate::Unit::delay;
            case reverbBlock:      return Faceplate::Unit::reverb;
            case loFiBlock:        return Faceplate::Unit::loFi;
            default:               return Faceplate::Unit::other;
        }
    }();
    faceplate.setBlock (unit, shown.title, shown.icon, ParagonColours::chainColour (block, numBlocks), shown.onIds, shown.typeId);

    const int footswitchBlocks[] = { compBlock, driveBlock, modBlock, delayBlock };
    for (size_t i = 0; i < footswitches.size(); ++i)
        footswitches[i]->setSelected (footswitchBlocks[i] == block || (i == 3 && block == reverbBlock));

    signalChain.setSelected (block);
}

void MainView::showPage (Page newPage)
{
    page = newPage;
    auto& tab = newPage == Page::processor ? processorTab : newPage == Page::presets ? presetsTab : settingsTab;
    tab.setToggleState (true, juce::dontSendNotification);

    for (auto* component : processorPage)
        component->setVisible (newPage == Page::processor);
    rigBrowser.setVisible (newPage == Page::presets);
    settingsPage.setVisible (newPage == Page::settings);
    selectBlock (selectedBlock);
}

void MainView::refreshRig()
{
    const auto rig = audioProcessor.getCurrentRig();
    const auto* entry = audioProcessor.findCurrentRigEntry();
    const auto modified = audioProcessor.isRigModified();
    const auto bypassed = audioProcessor.getParameters().getRawParameterValue (ParamIDs::bypass)->load() > 0.5f;

    const auto headerText = rig.name + (modified ? " *" : "");
    if (rigNameButton.getButtonText() != headerText)
        rigNameButton.setButtonText (headerText);

    display.setContents ({ entry != nullptr ? entry->rig.number : 0, rig.name,
                           entry != nullptr ? Rig::bankName (entry->rig.bank) : juce::String(), modified, bypassed, tunerState });
    rigSlot.setRig (entry != nullptr ? entry->rig.getSlotName() : juce::String(), rig.name, modified);
}

void MainView::timerCallback()
{
    // The rig details change rarely: 5 times a second is plenty for them.
    if (ticks++ % 6 == 0)
        refreshRig();

    refreshPerformance();
}

void MainView::refreshPerformance()
{
    // Tempo: the tapped tempo in orange, or the DAW's.
    const auto tapped = audioProcessor.getTappedBpm() > 0.0;
    const auto tempo = juce::String (audioProcessor.getTempoBpm(), 1) + " BPM";
    if (tempoButton.getButtonText() != tempo)
        tempoButton.setButtonText (tempo);
    tempoButton.setColour (juce::TextButton::textColourOffId, tapped ? ParagonColours::accent : ParagonColours::text);
    tempoButton.setTooltip (tapped ? "Tapped tempo, used by the delay when it's synced. Click to follow your DAW's tempo again."
                                   : "Your DAW's tempo, used by the delay when it's synced. Use TAP to set your own.");

    // TAP's light flashes on each beat, like a hardware unit's.
    const auto beatMs = 60000.0 / audioProcessor.getTempoBpm();
    tapPedal.setToggleState (std::fmod (juce::Time::getMillisecondCounterHiRes(), beatMs) < beatMs * 0.25,
                             juce::dontSendNotification);

    const auto canUndo = audioProcessor.canUndo(), canRedo = audioProcessor.canRedo();
    undoButton.setEnabled (canUndo);
    redoButton.setEnabled (canRedo);
    undoPedal.setToggleState (canUndo, juce::dontSendNotification);   // lit while there's something to undo
    redoPedal.setToggleState (canRedo, juce::dontSendNotification);

    // The tuner runs only while it's switched on.
    auto& parameters = audioProcessor.getParameters();
    const auto tunerOn = parameters.getRawParameterValue (ParamIDs::tunerOn)->load() > 0.5f;
    const auto muted = parameters.getRawParameterValue (ParamIDs::tunerMute)->load() > 0.5f;
    tunerReader.setActive (tunerOn);
    if (tunerState.active != tunerOn || tunerState.muted != muted)
    {
        tunerState.active = tunerOn;
        tunerState.muted = muted;
        if (! tunerOn)
            tunerState.hasNote = false;
        refreshRig();
    }
}

void MainView::tap()
{
    audioProcessor.tapTempo();
    refreshPerformance();
}

void MainView::toggleTuner()
{
    if (auto* tuner = audioProcessor.getParameters().getParameter (ParamIDs::tunerOn))
    {
        tuner->beginChangeGesture();
        tuner->setValueNotifyingHost (tuner->getValue() > 0.5f ? 0.0f : 1.0f);
        tuner->endChangeGesture();
    }
    refreshPerformance();
}

bool MainView::keyPressed (const juce::KeyPress& key)
{
    // Ctrl+Z / Ctrl+Shift+Z / Ctrl+Y (Cmd on a Mac). DAWs often keep the
    // keyboard for themselves, so these work when the plugin window has focus.
    const auto modifiers = key.getModifiers();
    if (! modifiers.isCommandDown())
        return false;

    const auto keyCode = juce::CharacterFunctions::toUpperCase ((juce::juce_wchar) key.getKeyCode());
    if (keyCode == 'Z')
    {
        if (modifiers.isShiftDown())
            audioProcessor.redo();
        else
            audioProcessor.undo();
        return true;
    }
    if (keyCode == 'Y')
    {
        audioProcessor.redo();
        return true;
    }
    return false;
}

void MainView::saveRig()
{
    // Factory rigs and never-saved sounds need a name first.
    if (! audioProcessor.saveCurrentRig())
        rigBrowser.promptSaveAs();
    refreshRig();
}

void MainView::layoutDock()
{
    // The rack, as on the PR7-V: one wide unit across the dock, the "brain"
    // to go with the floorboard. The selected block's display on the left
    // (the faceplate), its real controls in the middle, EXPRESSION ASSIGN at
    // the right end.
    faceplate.setBounds (mock (12, 568, 1662, 822));
    faceplate.setRackDisplayWidth (mockF (0, 0, 380, 0).getWidth(), mockF (0, 0, 270, 0).getWidth());
    expressionPanel.setRack (true);
    expressionPanel.setBounds (faceplate.getSideArea() + faceplate.getPosition());
    expressionPanel.toFront (false);

    const auto controls = faceplate.getControlArea() + faceplate.getPosition();
    for (auto& panel : panels)
        if (panel != nullptr)
        {
            panel->setRack (true);
            panel->setBounds (controls);
            if (panel->isVisible())
                panel->toFront (false);
        }

    // The GRAPHIC EQ has its own rack layout, on the face at full size (the
    // display shows its curve).
    eqPanel.setRack (true);
    eqPanel.setBounds (controls);
    if (eqPanel.isVisible())
        eqPanel.toFront (false);

    // GRAPHIC EQ (back to the default block): one of the unit's keys, top
    // right over the controls' row of keys.
    closePanel.getProperties().set (ParagonLookAndFeel::pedalButtonProperty, true);
    closePanel.setBounds (controls.getRight() - 108, controls.getY(), 108, 24);
    if (closePanel.isVisible())
        closePanel.toFront (false);
}

void MainView::applyFinish()
{
    for (auto* label : { &rigLevelLabel, &presenceLabel })
        label->setColour (juce::Label::textColourId, Finish::ink());
    // The cluster's names: beside the neon rims red is hard to read, so
    // they're printed in the unit's ink (white on Obsidian, dark on Aurora).
    // HOLD TO TUNER stays red.
    for (auto* label : { &undoLabel, &redoLabel, &bypassLabel, &tunerLabel, &muteLabel, &tapLabel })
        label->setColour (juce::Label::textColourId, Finish::ink());
    holdLabel.setColour (juce::Label::textColourId, Finish::printedRed());
    pedal.refinish();
    expressionPedal.refinish();
    expressionPanel.refinish();
    repaint();
}

void MainView::setRackShown (bool shown)
{
    if (shown == rackShown)
        return;
    rackShown = shown;
    applyRackView();
}

void MainView::applyRackView()
{
    const auto shown = rackShown;
    rackButton.setButtonText (shown ? "HIDE RACK" : "SHOW RACK");
    selectBlock (selectedBlock);   // shows or hides the rack's parts
    if (getHeight() != heightFor (shown))
    {
        setSize (width, heightFor (shown));   // lays it out again
        if (onHeightChanged)
            onHeightChanged();
    }
}

void MainView::changeListenerCallback (juce::ChangeBroadcaster* source)
{
    if (source == &Finish::changes())
    {
        applyFinish();
        return;
    }

    refreshRig();
    ampSlot.setStatus (audioProcessor.getAmpStatus());
    cabSlot.setStatus (audioProcessor.getCabStatus());
}

void MainView::paint (juce::Graphics& g)
{
    // Background: near black, with a faint red warmth behind the unit.
    g.fillAll (ParagonColours::background);
    const auto centre = pedalBounds.getCentre().toFloat();
    g.setGradientFill (juce::ColourGradient (ParagonColours::glow.withAlpha (0.07f), centre,
                                             ParagonColours::glow.withAlpha (0.0f), centre.translated (760.0f, 0.0f), true));
    g.fillRect (getLocalBounds());

    // Header: emblem and name, as in the mockup's top bar.
    auto emblem = mockF (33, 13, 73, 50);
    juce::Path triangle;
    triangle.addTriangle (emblem.getTopLeft(), emblem.getTopRight(), { emblem.getCentreX(), emblem.getBottom() });
    g.setColour (ParagonColours::glow.withAlpha (0.3f));
    g.strokePath (triangle, juce::PathStrokeType (5.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    g.setColour (ParagonColours::glow);
    g.strokePath (triangle, juce::PathStrokeType (2.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    triangle.applyTransform (juce::AffineTransform::scale (0.5f, 0.5f, emblem.getCentreX(), emblem.getCentreY() - 3.0f));
    g.strokePath (triangle, juce::PathStrokeType (1.5f));

    const auto nameArea = mockF (84, 10, 330, 55);
    const auto nameFont = juce::FontOptions (21.0f);
    g.setFont (nameFont);
    g.setColour (ParagonColours::text);
    g.drawText ("PARAGON", nameArea, juce::Justification::centredLeft, false);
    const auto nameWidth = (float) juce::GlyphArrangement::getStringWidthInt (nameFont, "PARAGON ");
    Logo::drawMark (g, nameArea.withTrimmedLeft (nameWidth).withSizeKeepingCentre (nameArea.getWidth() - nameWidth, 17.0f),
                   juce::Justification::centredLeft, { ParagonColours::glow, ParagonColours::glow, {}, {}, 1.0f, true });

    // Framed groups: the tabs, the rig selector and the tempo.
    for (const auto& group : { tabsGroup, rigGroup, tempoGroup })
    {
        g.setColour (juce::Colour (0xff0d0a0e));
        g.fillRoundedRectangle (group, 5.0f);
        g.setColour (ParagonColours::panelEdge);
        g.drawRoundedRectangle (group.reduced (0.5f), 5.0f, 1.0f);
    }
    g.drawVerticalLine (juce::roundToInt (tempoDividerX * mockScale), tempoGroup.getY() + 6.0f, tempoGroup.getBottom() - 6.0f);
    for (auto x : { 505.0f, 650.0f })
        g.drawVerticalLine (juce::roundToInt (x * mockScale), tabsGroup.getY() + 8.0f, tabsGroup.getBottom() - 8.0f);

    g.setColour (ParagonColours::panelEdge);
    g.drawHorizontalLine (juce::roundToInt (64.0f * mockScale), 0.0f, (float) getWidth());
}

void MainView::paintOverChildren (juce::Graphics& g)
{
    if (! settingsPage.getUpdater().isLit())
        return;
    // A small neon dot at the tab's top right, like a light on the unit.
    const auto tab = settingsTab.getBounds().toFloat();
    const auto dot = juce::Rectangle<float> (9.0f, 9.0f).withCentre ({ tab.getRight() - 12.0f, tab.getY() + 10.0f });
    g.setColour (ParagonColours::accent.withAlpha (0.35f));
    g.fillEllipse (dot.expanded (3.0f));
    g.setColour (ParagonColours::accent);
    g.fillEllipse (dot);
}

void MainView::resized()
{
    // Header
    processorTab.setBounds (mock (338, 12, 505, 53));
    presetsTab.setBounds (mock (507, 12, 650, 53));
    settingsTab.setBounds (mock (652, 12, 793, 53));
    previousRig.setBounds (mock (846, 14, 886, 51));
    nextRig.setBounds (mock (1087, 14, 1127, 51));
    rigNameButton.setBounds (mock (888, 14, 1085, 51));
    tempoButton.setBounds (mock (1252, 15, 1336, 50));
    tapButton.setBounds (mock (1340, 15, 1411, 50));
    undoButton.setBounds (mock (1444, 14, 1482, 50));
    redoButton.setBounds (mock (1496, 14, 1534, 50));
    saveButton.setBounds (mock (1551, 14, 1589, 50));
    settingsButton.setBounds (mock (1611, 14, 1649, 50));

    // Side strips
    inputColumn.setBounds (mock (12, 72, 118, 556));
    outputColumn.setBounds (mock (1558, 72, 1662, 556));

    // The pedal unit. Its own drawing is positioned relative to its bounds.
    pedal.setBounds (pedalBounds);
    const auto origin = pedalBounds.getPosition().toFloat();
    const auto local = [origin] (juce::Rectangle<float> r) { return r - origin; };

    PedalBody::Geometry geometry;
    // The face plate sits inside the rim with about as much rim showing
    // below it as above (the rim's top ends level with the pedal bay's bottom, 547).
    geometry.face = local (mockF (164, 94, 1338, 534));
    geometry.pedalBay = local (mockF (1347, 86, 1535, 547));
    geometry.sections = { local (mockF (174, 240, 1325, 388)), local (mockF (174, 396, 1325, 524)) };
    geometry.insets = { local (mockF (253, 250, 572, 382)), local (mockF (622, 250, 941, 382)), local (mockF (991, 250, 1310, 382)) };
    geometry.badge = local (mockF (212, 117, 410, 207));

    // Printed lines: SAVE ... SAVE AS, and the bracket tying TUNER and
    // MUTE to "HOLD TO TUNER", like the mockup's BACK / CTRL bracket.
    geometry.printedInk.startNewSubPath (mockPoint (551, 218) - origin);
    geometry.printedInk.lineTo (mockPoint (637, 218) - origin);
    geometry.printedRed.startNewSubPath (mockPoint (clusterX[0], 199) - origin);
    geometry.printedRed.lineTo (mockPoint (clusterX[0], 210) - origin);
    geometry.printedRed.lineTo (mockPoint (1000, 210) - origin);
    geometry.printedRed.startNewSubPath (mockPoint (clusterX[1], 199) - origin);
    geometry.printedRed.lineTo (mockPoint (clusterX[1], 210) - origin);
    geometry.printedRed.addEllipse (juce::Rectangle<float> (3.0f, 3.0f).withCentre (mockPoint (clusterX[2], 203) - origin));
    pedal.setGeometry (std::move (geometry));

    display.setBounds (mock (425, 108, 800, 202));
    rigUp.setBounds (mock (833, 130, 855, 150));
    rigDown.setBounds (mock (833, 168, 855, 188));
    pedalSave.setBounds (mock (485, 209, 551, 227));
    pedalSaveAs.setBounds (mock (637, 209, 721, 227));

    // The cluster: a red label printed above each small button.
    const auto placeInCluster = [] (juce::Label& label, juce::Button& button, int column, int row)
    {
        const auto x = clusterX[column];
        label.setBounds (mock (x - 30, clusterLabelY[row], x + 30, clusterLabelY[row] + 14));
        button.setBounds (mock (x - 18, clusterButtonY[row], x + 18, clusterButtonY[row] + 19));
    };
    placeInCluster (undoLabel, undoPedal, 0, 0);
    placeInCluster (redoLabel, redoPedal, 1, 0);
    placeInCluster (bypassLabel, bypassButton, 2, 0);
    placeInCluster (tunerLabel, tunerPedal, 0, 1);
    placeInCluster (muteLabel, mutePedal, 1, 1);
    placeInCluster (tapLabel, tapPedal, 2, 1);
    holdLabel.setBounds (mock (996, 207, 1070, 220));

    rigLevelKnob.setBounds (mock (1080, 98, 1194, 212));
    rigLevelLabel.setBounds (mock (1077, 196, 1197, 214));
    presenceKnob.setBounds (mock (1203, 98, 1317, 212));
    presenceLabel.setBounds (mock (1200, 196, 1320, 214));

    // AMP, CABINET and RIG share the row equally (the small EXPRESSION
    // screen that sat at its right end went in 0.7.0; the dock's is the one).
    ampSlot.setBounds (mock (253, 250, 572, 382));
    cabSlot.setBounds (mock (622, 250, 941, 382));
    rigSlot.setBounds (mock (991, 250, 1310, 382));

    for (size_t i = 0; i < footswitches.size(); ++i)
        footswitches[i]->setBounds (mock (footswitchX[i] - 48, 400, footswitchX[i] + 164, 520));

    // Exactly where the artwork was cut from the mockup, plus headroom above
    // for the toe to rise into.
    expressionPedal.setBounds (mock (1342, 46, 1553, 562));

    // The dock: the rack (see layoutDock).
    layoutDock();

    // With the rack hidden, the chain moves up into its place.
    const auto rackGap = rackShown ? 0 : rackHeight;
    signalChain.setBounds (mock (12, 832, 1662, 930).translated (0, -rackGap));
    // HIDE RACK / SHOW RACK: top right of the chain's strip, level with its title.
    rackButton.setBounds (signalChain.getRight() - 16 - 96, signalChain.getY() + 5, 96, 18);
    rackButton.toFront (false);

    // Other pages cover the pedal and the dock.
    const auto pageArea = mock (126, 72, 1548, 822).withTrimmedBottom (rackGap);   // between the INPUT and OUTPUT strips
    rigBrowser.setBounds (pageArea);
    settingsPage.setBounds (pageArea);
}
