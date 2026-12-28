#include "ReturnPanel.h"

class Panel final : public juce::Component, private juce::Timer {
public:
    explicit Panel(Processor& p) : processor(p) {

        for(int i=0;i<3;++i) {
            returns[i]=std::make_unique<ReturnPanel>(p,browser,i);
            addAndMakeVisible(*returns[i]);
        }
        dry.bind(p,"dry");
        addAndMakeVisible(dry);
        deEssIntensity.bind(p,"deEssIntensity");
        deEssMax.bind(p,"deEssMax");
        deEssFrequency.bind(p,"deEssFrequency");
        deEssIntensity.setTooltip("Airwindows DeEss intensity for all three reverb sends. 0% bypasses DeEss.");
        deEssMax.setTooltip("Maximum sibilance attenuation. 0 dB bypasses DeEss.");
        deEssFrequency.setTooltip("Adjust the Airwindows DeEss frequency focus.");
        for(auto* slider:{&deEssIntensity,&deEssMax,&deEssFrequency})
            addAndMakeVisible(*slider);
        reset.setButtonText("RESET MIX");
        reset.setComponentID("resetParameters");
        reset.setTooltip("Reset the mixer without unloading effects or changing their presets.");
        reset.onClick=[this] {
            for(auto* item:processor.getParameters()) {
                item->beginChangeGesture(); item->setValueNotifyingHost(item->getDefaultValue()); item->endChangeGesture();
            }
            processor.resetMatch();
        };
        for(auto* button:{&learnButton,&resetMatchButton,&enableMatchButton,&originalButton}) {
            addAndMakeVisible(*button);
            button->setColour(juce::TextButton::buttonColourId,style::ink.brighter(.15f));
            button->setColour(juce::TextButton::textColourOffId,style::cream);
        }
        learnButton.setComponentID("learnMatch"); resetMatchButton.setComponentID("resetMatch");
        enableMatchButton.setComponentID("matchEnabled"); originalButton.setComponentID("abOriginal");
        learnButton.onClick=[this] { processor.requestLearn(); refreshMatch(); };
        resetMatchButton.onClick=[this] { processor.resetMatch(); refreshMatch(); };
        enableMatchButton.setClickingTogglesState(true); originalButton.setClickingTogglesState(true);
        learnButton.setTooltip("Learn a fixed LUFS level match  from up to 15 seconds of audible audio. Finish after at least 3 seconds.");
        resetMatchButton.setTooltip("Clear only the learned adjustment. Mixer controls and A/B remain as set.");
        enableMatchButton.setTooltip("Enable or disable the saved level match.");
        originalButton.setTooltip("Compare original input with the processed path, using a short crossfade. Original is delayed to match effect latency.");
        addAndMakeVisible(matchReadout); addAndMakeVisible(matchStatus);
        matchReadout.setComponentID("matchReadout"); matchStatus.setComponentID("matchStatus");
        matchReadout.setColour(juce::Label::textColourId,style::gold);
        matchReadout.setFont(juce::FontOptions(13.f)); matchReadout.setJustificationType(juce::Justification::right);
        matchStatus.setColour(juce::Label::textColourId,style::cream.withAlpha(.7f));
        matchStatus.setFont(juce::FontOptions(11.f));
        enableMatchAttachment=std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment>(processor.state,"match",enableMatchButton);
        originalAttachment=std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment>(processor.state,"original",originalButton);
        refreshMatch();
        addAndMakeVisible(reset);
        reset.setColour(juce::TextButton::buttonColourId,style::ink);
        reset.setColour(juce::TextButton::textColourOffId,style::gold);
        addAndMakeVisible(leftMeter); addAndMakeVisible(rightMeter);
        lastMeterSequence=processor.meterSequence.load(std::memory_order_acquire);
        for(int c=0;c<2;++c) {
            targets[static_cast<size_t>(c)]=processor.peaks[c].exchange(0,std::memory_order_relaxed);
            ballistics[static_cast<size_t>(c)].resetPeak(targets[static_cast<size_t>(c)]);
        }
        leftMeter.setLevelDb(ballistics[0].getLevelDb()); rightMeter.setLevelDb(ballistics[1].getLevelDb());
        lastMeterTime=juce::Time::getMillisecondCounterHiRes();
        addAndMakeVisible(sizeChoice);
        sizeChoice.setComponentID("uiSize"); sizeChoice.setName("Interface size");
        sizeChoice.setTooltip("Interface size: Small 75%, Medium 100%, or Large 125%.");
        sizeChoice.addItem("Small (75%)",1);
        sizeChoice.addItem("Medium (100%)",2);
        sizeChoice.addItem("Large (125%)",3);
        sizeChoice.setColour(juce::ComboBox::backgroundColourId,style::ink);
        sizeChoice.setColour(juce::ComboBox::textColourId,style::gold);
        sizeChoice.setColour(juce::ComboBox::outlineColourId,style::gold.withAlpha(.4f));
        sizeChoice.setSelectedId(processor.uiSize.load(),juce::dontSendNotification);
        sizeChoice.onChange=[this] {
            processor.uiSize=sizeChoice.getSelectedId();
            processor.updateHostDisplay(juce::AudioProcessor::ChangeDetails{}.withNonParameterStateChanged(true));
            if(sizeChanged) sizeChanged();
        };
        for(auto* button : {&slotA,&slotB,&saveA,&saveB,&blindCompare,&blindOne,&blindTwo,&reveal}) {
            addChildComponent(*button);
            button->setColour(juce::TextButton::buttonColourId,style::ink.brighter(.15f));
            button->setColour(juce::TextButton::buttonOnColourId,style::gold.darker(.15f));
            button->setColour(juce::TextButton::textColourOffId,style::cream);
            button->setColour(juce::TextButton::textColourOnId,style::ink);
        }
        slotA.setComponentID("recallA"); slotB.setComponentID("recallB");
        saveA.setComponentID("saveA"); saveB.setComponentID("saveB");
        blindCompare.setComponentID("blindCompare"); blindOne.setComponentID("blindOne"); blindTwo.setComponentID("blindTwo"); reveal.setComponentID("reveal");
        slotA.setTooltip("Recall saved settings and LUFS compensation from slot A.");
        slotB.setTooltip("Recall saved settings and LUFS compensation from slot B.");
        saveA.setTooltip("Save the current settings and learned LUFS compensation to slot A.");
        saveB.setTooltip("Save the current settings and learned LUFS compensation to slot B.");
        blindCompare.setTooltip("Save both slots first. Then listen with the settings and meters hidden.");
        const auto save=[this](int slot) { processor.saveComparison(slot); refreshComparison(); };
        const auto recall=[this](int slot) { processor.recallComparison(slot); refreshComparison(); refreshMatch(); };
        saveA.onClick=[save] { save(0); }; saveB.onClick=[save] { save(1); };
        slotA.onClick=[recall] { recall(0); }; slotB.onClick=[recall] { recall(1); };
        blindCompare.onClick=[this] { processor.startBlind(); refreshComparison(); };
        blindOne.onClick=[this] { processor.selectBlind(0); refreshComparison(); };
        blindTwo.onClick=[this] { processor.selectBlind(1); refreshComparison(); };
        reveal.onClick=[this] { processor.revealComparison(); refreshComparison(); refreshMatch(); };

        addChildComponent(browser);
        refreshComparison();
        setSize(980,832); startTimerHz(60);
    }
    ~Panel() override { stopTimer();  }
    std::function<void()> sizeChanged;

    void resized() override {
        sizeChoice.setBounds(750,10,180,26);
        leftMeter.setBounds(48,132,315,177);
        rightMeter.setBounds(617,132,315,177);
        dry.setBounds(382,276,216,26);
        deEssIntensity.setBounds(256,308,148,26);
        deEssMax.setBounds(510,308,148,26);
        deEssFrequency.setBounds(767,308,148,26);
        for(int i=0;i<3;++i) returns[i]->setBounds(48+300*i,340,284,341);
        browser.setBounds(26,118,928,662);
        reset.setBounds(355,50,155,30);
        slotA.setBounds(540,54,36,23); saveA.setBounds(581,54,58,23);
        slotB.setBounds(649,54,36,23); saveB.setBounds(690,54,58,23);
        blindCompare.setBounds(770,54,160,23);
        blindOne.setBounds(339,397,82,38); blindTwo.setBounds(433,397,82,38); reveal.setBounds(527,397,114,38);
        learnButton.setBounds(48,731,140,28); resetMatchButton.setBounds(200,731,110,28);
        enableMatchButton.setBounds(322,731,110,28); originalButton.setBounds(444,731,140,28);
        matchReadout.setBounds(602,731,330,28); matchStatus.setBounds(48,766,884,20);
    }
    void paint(juce::Graphics& g) override {
        using namespace style;
        if(blindVisible) { g.fillAll(ink); return; }
        g.fillAll(cream);
        g.setColour(ink); g.setFont(juce::FontOptions(11.f));
        g.drawText("YODO AUDIO    /    THREE PARALLEL RETURNS",32,17,650,20,juce::Justification::left);
        g.setFont(juce::FontOptions(40.f)); g.drawText("YodoMultiVerb",30,40,440,55,juce::Justification::left);
        g.setGradientFill(juce::ColourGradient(juce::Colour(0xff343d36),0,108,juce::Colour(0xff1b2420),0,792,false));
        g.fillRoundedRectangle(16,108,948,682,16);
        g.setColour(gold.withAlpha(.2f)); g.drawRoundedRectangle({17.f,109.f,946.f,680.f},15,1);

        g.setColour(gold); g.setFont(juce::FontOptions(11.f));
        g.drawText("S T E R E O   F I E L D",370,138,240,20,juce::Justification::centred);
        g.drawText("DRY LEVEL",370,255,240,20,juce::Justification::centred);
        g.drawText("AIRWINDOWS DEESS",48,309,146,24,juce::Justification::left);
        g.setColour(cream.withAlpha(.85f));
        g.drawText("Intensity",204,309,50,24,juce::Justification::left);
        g.drawText("Max Reduction",424,309,84,24,juce::Justification::left);
        g.drawText("Frequency",700,309,65,24,juce::Justification::left);
        const float spread=processor.rack.spread->load()*.01f;
        for(int i=0;i<3;++i) {
            const float y=177.f+i*29;
            const float radius=i==0?0.f:i==1?spread*90.f:90.f;
            g.setColour(cream.withAlpha(.15f)); g.drawLine(400,y,580,y,1);
            g.setColour(gold); g.drawLine(490-radius,y,490+radius,y,1.5f);
            for(float x:{490-radius,490+radius}) {
                g.setColour(gold); g.fillEllipse(x-9,y-9,18,18);
                g.setColour(ink); g.drawText(juce::String(i+1),juce::roundToInt(x)-9,juce::roundToInt(y)-9,18,18,juce::Justification::centred);
            }
        }
        g.setColour(cream.withAlpha(.8f));
        g.drawText("Set each hosted reverb to 100% wet. Click its name to open the editor.",48,684,884,24,juce::Justification::centred);
        g.setColour(cream.withAlpha(.15f)); g.drawHorizontalLine(711,48,932);
        g.setColour(ink); g.setFont(juce::FontOptions(12.f));
        g.drawText("YODO AUDIO    /    PARALLEL REVERB",32,798,650,24,juce::Justification::left);
        g.drawText("STEREO   /   VST3 HOST",700,798,248,24,juce::Justification::right);
    }
private:
    void refreshComparison() {
        const auto isBlind=processor.isBlind();
        if(!visibilityReady || isBlind!=blindVisible) {
            blindVisible=isBlind;
            visibilityReady=true;
            tooltip.hideTip();

            browser.setVisible(false);
            if(isBlind) for(auto& panel:returns) panel->hideEditor();
            for(auto* child:getChildren()) if(child!=&browser) child->setVisible(isBlind==(child==&blindOne || child==&blindTwo || child==&reveal));
            repaint();
        }
        if(isBlind) {
            blindOne.setToggleState(processor.selectedBlindChoice()==0,juce::dontSendNotification);
            blindTwo.setToggleState(processor.selectedBlindChoice()==1,juce::dontSendNotification);
        }
        slotA.setEnabled(processor.hasComparison(0));
        slotB.setEnabled(processor.hasComparison(1));
        blindCompare.setEnabled(processor.hasComparison(0) && processor.hasComparison(1));
        slotA.setToggleState(processor.selectedComparison()==0,juce::dontSendNotification);
        slotB.setToggleState(processor.selectedComparison()==1,juce::dontSendNotification);
    }

    void refreshMatch() {
        const auto& match=processor.match;
        const bool learned=match.learned.load();
        const bool active=processor.learning.load();
        const float db=match.db.load();
        const auto trim=(db>=0?juce::String("+"):juce::String{})+juce::String(db,1)+" dB";
        matchReadout.setText(learned?"Match "+trim:"Match -- dB",juce::dontSendNotification);
        learnButton.setButtonText(active?"Finish Learning":"Learn Match");
        enableMatchButton.setButtonText(enableMatchButton.getToggleState()?"Match ON":"Match OFF");
        originalButton.setButtonText(originalButton.getToggleState()?"Listen: Original":"Listen: Processed");
        juce::String text;
        if(active) text= "Learning: "+juce::String(processor.progress.load(),1)+" / 15 s of audio";
        else if(processor.learnResult.load()==static_cast<int>(LoudnessMatch::Result::tooShort)) text="Not enough audio. Play at least 3 seconds and retry.";
        else if(processor.learnResult.load()==static_cast<int>(LoudnessMatch::Result::noOutput)) text="No measurable mixer output. Check the mixer settings and retry.";
        else if(learned) {
            text="Input "+juce::String(match.inputLufs.load(),1)+" / Mix "+juce::String(match.outputLufs.load(),1)+" LUFS";
            if(std::abs(match.inputLufs.load()-match.outputLufs.load()-db)>.1f) text+=" | Gain capped at 24 dB";
            if(originalButton.getToggleState()) text+=" | Listening to original";
            else if(!enableMatchButton.getToggleState()) text+=" | Compensation disabled";
            else text+=" | Fixed gain applied";
        } else text="Play a representative section, then Learn Match.";
        matchStatus.setText(text,juce::dontSendNotification);
    }
    void timerCallback() override {
        if(sizeChoice.getSelectedId()!=processor.uiSize.load()) {
            sizeChoice.setSelectedId(processor.uiSize.load(),juce::dontSendNotification);
            if(sizeChanged) sizeChanged();
        }
        refreshComparison();
        for(auto& panel:returns) panel->refresh();
        if(blindVisible) {

            lastMeterTime=juce::Time::getMillisecondCounterHiRes();
            return;
        }
        refreshMatch();
        const auto now=juce::Time::getMillisecondCounterHiRes();
        const auto elapsed=(now-lastMeterTime)*.001;
        lastMeterTime=now;
        const auto sequence=processor.meterSequence.load(std::memory_order_acquire);
        if(sequence!=lastMeterSequence) {
            lastMeterSequence=sequence; idleSeconds=0;
            for(int c=0;c<2;++c) targets[static_cast<size_t>(c)]=processor.peaks[c].exchange(0,std::memory_order_relaxed);
        } else {
            idleSeconds+=elapsed;
            if(idleSeconds>processor.meterTimeoutSeconds.load(std::memory_order_relaxed)) targets.fill(0);
        }
        for(size_t c=0;c<2;++c) ballistics[c].advance(targets[c],elapsed);
        leftMeter.setLevelDb(ballistics[0].getLevelDb()); rightMeter.setLevelDb(ballistics[1].getLevelDb());

        repaint(367,130,246,177);
    }
    OutputMeter leftMeter{"LEFT"},rightMeter{"RIGHT"};
    Processor& processor;

    Browser browser{processor};
    std::array<std::unique_ptr<ReturnPanel>,3> returns;
    MixerSlider dry,deEssIntensity,deEssMax,deEssFrequency;
    juce::ComboBox sizeChoice;
    juce::TextButton reset;
    juce::TextButton learnButton{"Learn Match"},resetMatchButton{"Reset Match"},enableMatchButton{"Match ON"},originalButton{"Listen: Processed"};
    juce::TextButton slotA{"A"},slotB{"B"},saveA{"Save A"},saveB{"Save B"};
    juce::TextButton blindCompare{"Blind Compare"},blindOne{"1"},blindTwo{"2"},reveal{"Reveal"};
    bool visibilityReady=false,blindVisible=false;
    juce::Label matchReadout,matchStatus;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> enableMatchAttachment,originalAttachment;
    juce::TooltipWindow tooltip{this,600};
    std::array<MeterBallistics,2> ballistics;
    std::array<float,2> targets{};
    uint32_t lastMeterSequence=0;
    double lastMeterTime=0,idleSeconds=0;
};
// Keep logical layout and hit testing together; host/HiDPI scaling remains independent.
class Editor final : public juce::AudioProcessorEditor {
public:
    explicit Editor(Processor& p) : AudioProcessorEditor(p), processor(p), panel(p) {
        addAndMakeVisible(panel);
        setResizable(false,false);
        panel.sizeChanged=[this] { applySize(); };
        applySize();
    }
private:
    void applySize() {
        const float scale=processor.uiSize.load()==1?.75f:processor.uiSize.load()==3?1.25f:1.f;
        panel.setTransform(juce::AffineTransform::scale(scale));
        panel.setBounds(0,0,980,832);
        setSize(juce::roundToInt(980*scale),juce::roundToInt(832*scale));
    }
    Processor& processor;
    Panel panel;
};
juce::AudioProcessorEditor* Processor::createEditor() { return new Editor(*this); }
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new Processor; }
