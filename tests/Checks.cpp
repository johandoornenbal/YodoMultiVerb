#include "Browser.h"
#include "WindowOrder.h"
#include <iostream>
#include <stdexcept>
void check(bool value,const char* why) { if(!value) throw std::runtime_error(why); }
void set(Processor& p,juce::String id,float v) {
    auto* a=p.state.getParameter(id);
    a->setValueNotifyingHost(a->convertTo0to1(v));
}
struct Through : juce::AudioPluginInstance {
    Through():AudioPluginInstance(BusesProperties().withInput("In",juce::AudioChannelSet::stereo(),true)
                                              .withOutput("Out",juce::AudioChannelSet::stereo(),true)) {}
    void prepareToPlay(double,int) override {}
    void releaseResources() override {}
    void processBlock(juce::AudioBuffer<float>&,juce::MidiBuffer&) override {}
    const juce::String getName() const override { return "Through"; }
    void fillInPluginDescription(juce::PluginDescription&) const override {}
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    double getTailLengthSeconds() const override { return 0; }
    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram(int) override {}
    const juce::String getProgramName(int) override { return {}; }
    void changeProgramName(int,const juce::String&) override {}
    bool hasEditor() const override { return false; }
    juce::AudioProcessorEditor* createEditor() override { return nullptr; }
    void getStateInformation(juce::MemoryBlock&) override {}
    void setStateInformation(const void*,int) override {}
};
struct InputProbe final : Through {
    float peak=0;
    void processBlock(juce::AudioBuffer<float>& input,juce::MidiBuffer&) override {
        peak=std::max(peak,input.getMagnitude(0,input.getNumSamples()));
    }
};
void deEssRouting() {
    Processor p;
    std::array<std::shared_ptr<InputProbe>,3> probes;
    for(size_t i=0;i<probes.size();++i) {
        probes[i]=std::make_shared<InputProbe>();
        p.rack.slots[i].fx=probes[i];
        set(p,"r"+juce::String(i+1)+"Level",0);
        set(p,"r"+juce::String(i+1)+"Delay",float(i*5));
    }
    p.prepareToPlay(48000,37);
    juce::AudioBuffer<float> block(2,8192);
    juce::MidiBuffer midi;
    for(float intensity:{0.f,100.f}) {
        p.reset();
        set(p,"deEssIntensity",intensity);
        for(auto& probe:probes) probe->peak=0;
        for(int i=0;i<block.getNumSamples();++i) {
            // Fade in a sibilant tone so the peak measures sustained reduction.
            const float sample=.7f*std::min(1.f,i/4096.f)*std::sin(i*juce::MathConstants<float>::halfPi);
            block.setSample(0,i,sample);
            block.setSample(1,i,sample);
        }
        const float dryPeak=block.getMagnitude(0,block.getNumSamples());
        p.processBlock(block,midi);
        check(block.getMagnitude(0,block.getNumSamples())==dryPeak,"DeEss affected the dry path");
        for(const auto& probe:probes)
            check(intensity==0?probe->peak==dryPeak:probe->peak<dryPeak*.8f,
                "DeEss did not process the input to each reverb");
    }
}
void butterCompRouting() {
    Processor p;
    for(auto& slot:p.rack.slots) slot.fx=std::make_shared<Through>();
    set(p,"dry",0);
    juce::AudioBuffer<float> block(2,64);
    juce::MidiBuffer midi;
    p.prepareToPlay(48000,64);
    for(int i=1;i<=3;++i) {
        const auto id="r"+juce::String(i);
        check(p.rack.slots[i-1].compMix->load()==0,"ButterComp2 default mix");
        set(p,id+"Comp",75);
        set(p,id+"CompOutput",0);
        for(float mix:{0.f,50.f,100.f}) {
            set(p,id+"CompMix",mix);
            for(int c=0;c<2;++c)
                std::fill_n(block.getWritePointer(c),block.getNumSamples(),.5f);
            p.processBlock(block,midi);
            const float expected=.375f-.125f*mix*.01f;
            check(std::abs(block.getSample(0,63)-expected)<1e-6f,"ButterComp2 return isolation or wet blend");
        }
        set(p,id+"CompMix",0);
    }
}
void impulses(Processor& p) {
    for(float width:{30.f,50.f,70.f}) {
        set(p,"spread",width); set(p,"dry",0);
        for(int i=1;i<=3;++i) {
            set(p,"r"+juce::String(i)+"Delay",float(i)); set(p,"r"+juce::String(i)+"Level",100);
        }
        p.prepareToPlay(48000,37);
        juce::MidiBuffer m;
        juce::AudioBuffer<float> b(2,200);
        b.clear(); b.setSample(0,0,1);
        p.processBlock(b,m);
        for(int j=0;j<200;++j) {
            const float l=j==48?.5f:j==96?.5f+width*.005f:j==144?1.f:0.f;
            const float r=j==48?.5f:j==96?.5f-width*.005f:0.f;
            check(std::abs(b.getSample(0,j)-l)<1e-5 && std::abs(b.getSample(1,j)-r)<1e-5,"Predelay or stereo placement failed");
        }
        p.releaseResources();
    }
}
void screenshot(juce::Component& editor,juce::String name) {
    juce::Image image(juce::Image::ARGB,editor.getWidth(),editor.getHeight(),true);
    juce::Graphics g(image); editor.paintEntireComponent(g,true);
    auto stream=juce::File::getCurrentWorkingDirectory().getChildFile(name+".png").createOutputStream();
    check(stream!=nullptr,"Preview unavailable"); stream->setPosition(0); stream->truncate();
    check(juce::PNGImageFormat().writeImageToStream(image,*stream),"PNG error");
}
int main(int argc,char** argv) try {
    juce::ScopedJuceInitialiser_GUI gui;
   #if JUCE_MAC
    {
        juce::DocumentWindow host("FX chain",juce::Colours::black,0);
        juce::DocumentWindow child("Reverb",juce::Colours::black,0);
        juce::Component mixer;
        host.setContentNonOwned(&mixer,false);
        host.setBounds(100,100,400,300); child.setBounds(120,120,240,200);
        host.setVisible(true); child.setVisible(true);
        windowOrder::attach(child,&mixer);
        host.toFront(true);
        check(windowOrder::attached(child,mixer),"Reverb lost its FX window parent");
        windowOrder::attach(child,nullptr);
        check(!windowOrder::attached(child,mixer),"Reverb failed to detach");
        host.clearContentComponent();
    }
   #endif
    Processor p;
    check(p.rack.spread->load()==50,"Default spread");
    p.prepareToPlay(48000,256);
    juce::AudioBuffer<float> b(2,256); juce::MidiBuffer midi;
    b.clear(); b.setSample(0,0,.4f); p.processBlock(b,midi);
    check(b.getSample(0,0)==.4f,"Empty pass-through");
    std::unique_ptr<juce::AudioProcessorEditor> editor(p.createEditor());
    screenshot(*editor,"ui-preview");
    auto* panel=editor->getChildComponent(0);
    for(int i=0;i<3;++i) {
        const auto id="r"+juce::String(i+1);
        auto& slider=dynamic_cast<juce::Slider&>(*panel->findChildWithID(id)->findChildWithID(id+"Delay"));
        constexpr float maxima[]{50,250,500};
        check(slider.getMinimum()==0 && slider.getMaximum()==maxima[i],"Predelay limits");
        auto* label=dynamic_cast<juce::Label*>(slider.getChildComponent(0));
        check(label && label->isEditableOnSingleClick(),"Predelay readout is not editable");
        label->showEditor();
        label->getCurrentTextEditor()->setText(i==1?"123,4":"12.3 ms");
        label->hideEditor(false);
        check(std::abs(p.rack.slots[i].delay->load()-(i==1?123.4f:12.3f))<.001f,"Typed predelay");
        label->setText("999",juce::sendNotificationSync);
        check(p.rack.slots[i].delay->load()==maxima[i],"Predelay clamp");
        set(p,id+"Delay",0);
    }
    {
        auto old=p.state.copyState();
        for(const auto* id:{"deEssIntensity","deEssMax","deEssFrequency"})
            old.removeChild(old.getChildWithProperty("id",id),nullptr);
        for(int i=1;i<=3;++i)
            old.getChildWithProperty("id","r"+juce::String(i)+"Delay").setProperty("value",175.2f,nullptr);
        juce::MemoryBlock bytes;
        juce::AudioProcessor::copyXmlToBinary(*old.createXml(),bytes);
        Processor restored;
        set(restored,"deEssIntensity",80);
        restored.setStateInformation(bytes.getData(),int(bytes.getSize()));
        check(restored.rack.deEssIntensity->load()==0,"Legacy state must bypass DeEss");
        for(int i=0;i<3;++i)
            check(std::abs(restored.rack.slots[i].delay->load()-(i==0?50.f:175.2f))<.001f,"Legacy predelay recall");
    }
    auto click=[&](juce::String id){ dynamic_cast<juce::TextButton&>(*panel->findChildWithID(id)).onClick(); };
    click("saveA"); set(p,"spread",35); click("saveB"); click("blindCompare");
    for(auto* c:panel->getChildren()) if(c->isVisible())
        check(c->getComponentID().startsWith("blind") || c->getComponentID()=="reveal","Blind leak");
    click("blindOne"); float w=p.rack.spread->load(); click("blindTwo");
    check(p.rack.spread->load()!=w,"Blind recall"); click("reveal");
    editor.reset(); p.releaseResources();
    if(argc==1) {
        deEssRouting();
        butterCompRouting();
        for(auto& slot:p.rack.slots) slot.fx=std::make_shared<Through>();
        impulses(p);
        // Sweep one return at a time, keeping other channels out of the mix.
        for(int i=1;i<=3;++i) {
            for(int j=1;j<=3;++j) set(p,"r"+juce::String(j)+"Level",i==j?100:0);
            auto id="r"+juce::String(i);
            set(p,id+"Delay",0);
            for(float freq:{40.f,1000.f,15000.f}) {
                set(p,id+"HP",210); set(p,id+"LP",5000);
                p.prepareToPlay(48000,256);
                for(int k=0;k<40;++k) {
                    for(int j=0;j<256;++j) for(int c=0;c<2;++c)
                        b.setSample(c,j,.4f*std::sin((k*256+j)*freq*juce::MathConstants<float>::twoPi/48000));
                    p.processBlock(b,midi);
                }
                check(freq==1000?b.getMagnitude(0,256)>.38f:b.getMagnitude(0,256)<.005f,"BiquadHiLo response");
                p.releaseResources();
            }
            set(p,id+"HP",20); set(p,id+"LP",20000);
        }
        set(p,"dry",0);
        for(int i=1;i<=3;++i) {
            set(p,"r"+juce::String(i)+"Delay",0); set(p,"r"+juce::String(i)+"Level",0);
        }
        set(p,"r3Level",50); p.prepareToPlay(48000,256);
        p.requestLearn();
        for(int k=0;k<760;++k) {
            for(int j=0;j<256;++j) for(int c=0;c<2;++c) b.setSample(c,j,.2f*std::sin((k*256+j)*.11f));
            p.processBlock(b,midi);
        }
        p.requestLearn(); p.processBlock(b,midi);
        check(std::abs(p.match.db.load()-6.0206f)<.01f,"LUFS gain");
        return 0;
    }
    if(argc==4) {
        p.prepareToPlay(48000,256);
        editor.reset(p.createEditor());
        panel=editor->getChildComponent(0);
        auto& picker=dynamic_cast<Browser&>(*panel->findChildWithID("browser"));
        for(int i=0;i<3;++i) {
            picker.open(i,juce::File(argv[i+1]).getParentDirectory());
            if(i==0) screenshot(*editor,"browser");
            for(auto* c:picker.getChildren()) if(auto* box=dynamic_cast<juce::TextEditor*>(c)) {
                box->setText(juce::File(argv[i+1]).getFileNameWithoutExtension(),false);
                box->onTextChange(); box->onReturnKey(); break;
            }
        }
        bool done=false;
        std::function<void()> tick;
        tick=[&]{
            for(auto& slot:p.rack.slots) if(slot.loading) { juce::Timer::callAfterDelay(30,tick); return; }
            for(auto& slot:p.rack.slots) if(!slot.fx) {
                std::cerr<<slot.status<<std::endl; juce::MessageManager::getInstance()->stopDispatchLoop(); return;
            }
            set(p,"r1Delay",12); set(p,"r2Delay",24); set(p,"r3Delay",36);
            set(p,"dry",65); set(p,"spread",50);
            set(p,"r1HP",80); set(p,"r1LP",12000);
            set(p,"r2HP",140); set(p,"r2LP",8500);
            set(p,"r3HP",210); set(p,"r3LP",6800);
            for(int step=0;step<40;++step) {
                b.clear(); if(!step) { b.setSample(0,0,.64f); b.setSample(1,0,.55f); }
                p.processBlock(b,midi);
                if(step>10 && b.getMagnitude(0,256)>1e-6f) done=true;
            }
            if(std::getenv("MULTIVERB_SKIP_WINDOWS")) {
                juce::MessageManager::getInstance()->stopDispatchLoop();
                return;
            }
            p.requestLearn();
            for(int step=0;step<760;++step) {
                for(int j=0;j<256;++j) {
                    auto t=(step*256+j)/48000.;
                    b.setSample(0,j,float(.21*std::sin(2770*t)+.06*std::sin(1370*t)));
                    b.setSample(1,j,float(.17*std::sin(3110*t)));
                }
                p.processBlock(b,midi);
            }
            p.requestLearn(); p.processBlock(b,midi);
            done=done && p.match.learned.load();
            editor.reset(p.createEditor());
            panel=editor->getChildComponent(0);
            click("saveA"); set(p,"spread",60); click("saveB"); click("recallA");
            screenshot(*editor,"loaded");
            for(int i=1;i<=3;++i) {
                const auto id="r"+juce::String(i);
                dynamic_cast<juce::TextButton&>(*panel->findChildWithID(id)->findChildWithID(id+"Editor")).onClick();
            }
            juce::Timer::callAfterDelay(500,[&]{
                int windows=0;
                for(int i=0;i<juce::TopLevelWindow::getNumTopLevelWindows();++i)
                    if(juce::TopLevelWindow::getTopLevelWindow(i)->isVisible()) ++windows;
                std::cout<<windows<<" floating windows"<<std::endl;
                done=done && windows>=3;
                click("blindCompare");
                for(int i=0;i<juce::TopLevelWindow::getNumTopLevelWindows();++i)
                    if(juce::TopLevelWindow::getTopLevelWindow(i)->isVisible()) done=false;
                juce::MessageManager::getInstance()->stopDispatchLoop();
            });
        };
        juce::Timer::callAfterDelay(30,tick);
        juce::MessageManager::getInstance()->runDispatchLoop();
        p.releaseResources();
        check(done,"Three-reverb integration failed");
        return 0;
    }
    auto entries=effects::discover(*p.rack.formats,juce::File(argv[1]).getParentDirectory(),{});
    check(!entries.empty(),"VST3 discovery failed");
    juce::OwnedArray<juce::PluginDescription> types;
    entries.front().format->findAllTypesForFile(types,argv[1]);
    check(!types.isEmpty(),"VST3 scan failed");
    for(int i=0;i<3;++i) p.install(i,*types[0]);
    Processor copy;
    int phase=0;
    std::function<void()> poll;
    poll=[&]{
        auto& current=phase==0?p:copy;
        for(auto& s:current.rack.slots) if(s.loading) { juce::Timer::callAfterDelay(10,poll); return; }
        for(auto& s:current.rack.slots) if(!s.fx) {
            std::cerr<<s.status<<std::endl; phase=-1; juce::MessageManager::getInstance()->stopDispatchLoop(); return;
        }
        if(phase==0) {
            p.rack.slots[0].fx->getParameters()[0]->setValueNotifyingHost(.3f);
            juce::MemoryBlock data; p.getStateInformation(data); phase=1;
            copy.setStateInformation(data.getData(),int(data.getSize()));
            juce::Timer::callAfterDelay(10,poll);
        } else { phase=2; juce::MessageManager::getInstance()->stopDispatchLoop(); }
    };
    juce::Timer::callAfterDelay(10,poll);
    juce::MessageManager::getInstance()->runDispatchLoop();
    check(phase==2,"Live plugin load/restore failed");
    auto* a=copy.rack.slots[0].fx->getParameters()[0];
    check(std::abs(a->getValue()-.3f)<.001f,"Hosted preset recall");
    a->setValueNotifyingHost(.5f);
    impulses(copy);
    std::cout<<"Three VST3 instances restored and processed independently\n";
    return 0;
} catch(const std::exception& e) { std::cerr<<e.what()<<std::endl; return 1; }
