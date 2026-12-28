#pragma once
#include "Browser.h"
#include "WindowOrder.h"

class FloatingEditor final : public juce::DocumentWindow {
public:
    FloatingEditor(int index,std::shared_ptr<juce::AudioPluginInstance> instance)
        :DocumentWindow("Reverb "+juce::String(index+1)+"  /  "+instance->getName(),style::ink,closeButton),
         plugin(std::move(instance)) {
        setUsingNativeTitleBar(true);
       #if !JUCE_MAC
        // Changing the desktop peer after embedding a native editor can invalidate it.
        setAlwaysOnTop(true);
       #endif
        auto* editor=plugin->createEditorIfNeeded();
        if(!editor) editor=new juce::GenericAudioProcessorEditor(*plugin);
        setResizable(editor->isResizable(),false);
        setContentOwned(editor,true);
        centreWithSize(getWidth(),getHeight());
        setTopLeftPosition(getX()+35*(index-1),getY()+30*(index-1));
    }
    ~FloatingEditor() override { windowOrder::attach(*this,nullptr); clearContentComponent(); }
    void closeButtonPressed() override { windowOrder::attach(*this,nullptr); setVisible(false); }
    std::shared_ptr<juce::AudioPluginInstance> plugin;
};

struct MixerSlider : juce::Slider {
    using Attachment=juce::AudioProcessorValueTreeState::SliderAttachment;
    std::unique_ptr<Attachment> attachment;
    void bind(Processor& p,juce::String id,int valueWidth=80,int valueHeight=24) {
        setName(p.state.getParameter(id)->getName(64));
        setComponentID(id);
        setSliderStyle(LinearHorizontal);
        setTextBoxStyle(TextBoxRight,false,valueWidth,valueHeight);
        setColour(thumbColourId,style::gold);
        setColour(trackColourId,style::gold);
        setColour(backgroundColourId,style::cream.withAlpha(.15f));
        setColour(textBoxOutlineColourId,juce::Colours::transparentBlack);
        setColour(textBoxTextColourId,style::cream);
        attachment=std::make_unique<Attachment>(p.state,id,*this);
    }
};
class ReturnPanel final : public juce::Component {
public:
    ReturnPanel(Processor& p,Browser& b,int i):owner(p),browser(b),index(i) {
        auto id="r"+juce::String(i+1);
        setComponentID(id);
        for(auto* button:{&name,&browse,&clear,&mute}) {
            addAndMakeVisible(button);
            button->setColour(juce::TextButton::buttonColourId,style::ink.brighter(.12f));
            button->setColour(juce::TextButton::textColourOffId,style::cream);
            button->setColour(juce::TextButton::buttonOnColourId,style::gold);
            button->setColour(juce::TextButton::textColourOnId,style::ink);
        }
        name.setComponentID(id+"Editor");
        name.setColour(juce::TextButton::buttonColourId,style::ink.darker(.35f));
        name.setColour(juce::TextButton::textColourOffId,style::gold);
        name.onClick=[this]{
            auto fx=owner.rack.slots[index].fx;
            if(!fx) { browser.open(index); return; }
            if(!window || window->plugin!=fx) window=std::make_unique<FloatingEditor>(index,fx);
            window->setVisible(true);
            windowOrder::attach(*window,this);
            window->toFront(true);
        };
        browse.onClick=[this]{browser.open(index);};
        clear.onClick=[this]{window.reset(); owner.install(index,{}); refresh();};
        mute.setClickingTogglesState(true);
        muteBinding=std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment>(p.state,id+"Mute",mute);
        addAndMakeVisible(hp); hp.bind(p,id+"HP");
        addAndMakeVisible(lp); lp.bind(p,id+"LP");
        hp.setTooltip("Airwindows BiquadHiLo high-pass. Fully left disables it.");
        lp.setTooltip("Airwindows BiquadHiLo low-pass. Fully right disables it.");
        addAndMakeVisible(delay); delay.bind(p,id+"Delay");
        delay.setTextBoxIsEditable(true);
        delay.setColour(juce::Slider::textBoxOutlineColourId,style::gold.withAlpha(.4f));
        delay.setTooltip("Click the value to enter 0 to "+juce::String(int(delay.getMaximum()))+" ms. Press Return to apply.");
        addAndMakeVisible(level); level.bind(p,id+"Level");
        if(i==1) { addAndMakeVisible(spread); spread.bind(p,"spread"); }
        compression.bind(p,id+"Comp",48,18);
        compOutput.bind(p,id+"CompOutput",48,18);
        compMix.bind(p,id+"CompMix",48,18);
        compression.setTooltip("ButterComp2 compression amount.");
        compOutput.setTooltip("ButterComp2 output gain. 100% is unity.");
        compMix.setTooltip("Blend the compressed and uncompressed reverb return. 0% bypasses ButterComp2.");
        for(auto* slider:{&compression,&compOutput,&compMix})
            addAndMakeVisible(*slider);
        refresh();
    }
    void refresh() {
        auto& slot=owner.rack.slots[index];
        if(window && (window->plugin!=slot.fx || owner.isBlind())) window.reset();
        if(window && window->isVisible()) windowOrder::attach(*window,this);
        const auto text=slot.loading?juce::String("Loading..."):slot.fx?slot.description.name:
            slot.description.name.isEmpty()?juce::String("+  Choose Reverb"):"Missing: "+slot.description.name;
        name.setButtonText(text);
        name.setTooltip(slot.fx?"Open the plugin editor":"Browse installed effects");
        name.setEnabled(!slot.loading);
        clear.setEnabled(slot.loading || slot.description.name.isNotEmpty() || slot.status.isNotEmpty());
        if(message!=slot.status) { message=slot.status; repaint(); }
    }
    void hideEditor() { window.reset(); }
    void resized() override {
        name.setBounds(14,46,256,38);
        browse.setBounds(14,94,100,26); mute.setBounds(120,94,70,26); clear.setBounds(196,94,74,26);
        delay.setBounds(81,129,197,26);
        level.setBounds(81,157,197,26);
        spread.setBounds(81,185,197,26);
        hp.setBounds(81,219,197,26);
        lp.setBounds(81,247,197,26);
        compression.setBounds(14,299,82,20);
        compOutput.setBounds(101,299,82,20);
        compMix.setBounds(188,299,82,20);
    }
    void paint(juce::Graphics& g) override {
        using namespace style;
        g.setColour(ink.brighter(.045f)); g.fillRoundedRectangle(getLocalBounds().toFloat(),10);
        g.setColour(cream.withAlpha(.15f)); g.drawRoundedRectangle(getLocalBounds().toFloat().reduced(.5f),10,1);
        g.setColour(cream); g.setFont(juce::FontOptions(18.f));
        g.drawText("Reverb "+juce::String(index+1),14,10,110,28,juce::Justification::left);
        g.setColour(gold); g.setFont(juce::FontOptions(11.f));
        g.drawText(index==0?"CENTRE":index==1?"VARIABLE":"HARD L / R",127,10,142,28,juce::Justification::right);
        g.drawText("PREDELAY",14,129,68,26,juce::Justification::left);
        g.drawText("RETURN",14,157,68,26,juce::Justification::left);
        g.drawText("SPREAD",14,185,68,26,juce::Justification::left);
        g.drawText("HIGH PASS",14,219,68,26,juce::Justification::left);
        g.drawText("LOW PASS",14,247,68,26,juce::Justification::left);
        g.setColour(cream.withAlpha(.15f)); g.drawHorizontalLine(214,14,270);
        if(index!=1) {
            g.setColour(cream.withAlpha(.2f)); g.drawLine(91,198,188,198,3);
            g.setColour(gold);
            for(float x:{index==0?139.5f:91.f,index==0?139.5f:188.f}) g.fillEllipse(x-5,193,10,10);
            g.setColour(cream); g.setFont(juce::FontOptions(14.f));
            g.drawText(index==0?"0 %":"100 %",198,185,80,26,juce::Justification::centred);
        }
        g.setColour(cream.withAlpha(.15f)); g.drawHorizontalLine(274,14,270);
        g.setColour(gold); g.setFont(juce::FontOptions(10.f));
        g.drawText("BUTTERCOMP2",14,275,256,13,juce::Justification::left);
        g.setColour(cream);
        g.drawText("Comp",14,288,82,13,juce::Justification::centred);
        g.drawText("Output",101,288,82,13,juce::Justification::centred);
        g.drawText("Mix",188,288,82,13,juce::Justification::centred);
        if(message.isNotEmpty()) {
            g.setColour(juce::Colour(0xffffb392)); g.setFont(juce::FontOptions(12.f));
            g.drawFittedText(message,12,318,260,21,juce::Justification::centred,2);
        }
    }
private:
    Processor& owner;
    Browser& browser;
    int index;
    juce::String message;
    juce::TextButton name,browse{"Browse"},clear{"Clear"},mute{"Mute"};
    MixerSlider delay,level,spread,hp,lp,compression,compOutput,compMix;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> muteBinding;
    std::unique_ptr<FloatingEditor> window;
};
