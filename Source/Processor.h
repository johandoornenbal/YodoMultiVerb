#pragma once
#include <JuceHeader.h>
#include "OutputMeter.h"
#include "MeterBallistics.h"
#include "LoudnessMatch.h"
#include "Host.h"
#include "EffectCatalog.h"

struct MatchState {
    std::atomic<float> db{0},inputLufs{0},outputLufs{0};
    std::atomic<bool> learned{false};
    void clear() { learned=false; db=0; inputLufs=0; outputLufs=0; }
};
class Processor final : public juce::AudioProcessor, private juce::Timer {
public:
    Processor() : AudioProcessor(BusesProperties()
        .withInput("Input",juce::AudioChannelSet::stereo(),true)
        .withOutput("Output",juce::AudioChannelSet::stereo(),true)),
        state(*this,nullptr,"YodoMultiVerbState",layout()) {


        rack.bind(state);
        matching=state.getRawParameterValue("match");
        original=state.getRawParameterValue("original");
        defaults=state.copyState();
        startTimerHz(10);
    }

    ~Processor() override { stopTimer(); alive.reset(); rack.release(); }
    Rack rack;
    std::shared_ptr<int> alive=std::make_shared<int>(0);
    std::atomic<float> *matching=nullptr,*original=nullptr;
    static juce::AudioProcessorValueTreeState::ParameterLayout layout() {
        juce::AudioProcessorValueTreeState::ParameterLayout p;
        auto number=[&](juce::String id,juce::String name,float lo,float hi,float def,bool ms=false) {
            auto attr=juce::AudioParameterFloatAttributes().withStringFromValueFunction([ms](float v,int){
                return juce::String(v,1)+(ms?" ms":" %");
            }).withValueFromStringFunction([](const juce::String& text){return text.trim().replaceCharacter(',','.').getFloatValue();});
            p.add(std::make_unique<juce::AudioParameterFloat>(juce::ParameterID{id,1},name,
                juce::NormalisableRange<float>(lo,hi,.1f),def,attr));
        };
        for(int i=1;i<=3;++i) {
            auto id="r"+juce::String(i),name="Reverb "+juce::String(i);
            for(bool high:{true,false}) {
                const float off=high?20.f:20000.f;
                const auto attr=juce::AudioParameterFloatAttributes()
                    .withStringFromValueFunction([off](float v,int){
                        return v==off?juce::String("Off"):juce::String(juce::roundToInt(v))+" Hz";
                    }).withValueFromStringFunction([off](const juce::String& text){
                        return text.trim().equalsIgnoreCase("off")?off:text.getFloatValue();
                    });
                p.add(std::make_unique<juce::AudioParameterFloat>(juce::ParameterID{id+(high?"HP":"LP"),1},
                    name+(high?" High-pass":" Low-pass"),juce::NormalisableRange<float>(
                        high?20.f:3000.f,high?350.f:20000.f,1.f),off,attr));
            }
            constexpr float maxDelayMs[]{50,250,500};
            number(id+"Delay",name+" Predelay",0,maxDelayMs[i-1],0,true);
            number(id+"Level",name+" Return",0,100,25);
            p.add(std::make_unique<juce::AudioParameterBool>(juce::ParameterID{id+"Mute",1},name+" Mute",false));
        }
        number("spread","Reverb 2 Spread",30,70,50);
        number("dry","Dry Level",0,100,100);
        p.add(std::make_unique<juce::AudioParameterBool>(juce::ParameterID{"match",1},"Level Match",true));
        p.add(std::make_unique<juce::AudioParameterBool>(juce::ParameterID{"original",1},"Original",false));
        number("deEssIntensity","DeEss Intensity",0,100,0);
        const auto db=juce::AudioParameterFloatAttributes()
            .withStringFromValueFunction([](float value,int){ return juce::String(value,1)+" dB"; })
            .withValueFromStringFunction([](const juce::String& text){ return text.getFloatValue(); });
        p.add(std::make_unique<juce::AudioParameterFloat>(juce::ParameterID{"deEssMax",1},
            "DeEss Max Reduction",juce::NormalisableRange<float>(-48.f,0.f,.1f),-24.f,db));
        number("deEssFrequency","DeEss Frequency",0,100,50);
        for(int i=1;i<=3;++i) {
            const auto id="r"+juce::String(i), name="Reverb "+juce::String(i)+" ButterComp2 ";
            number(id+"Comp",name+"Compression",0,100,0);
            number(id+"CompOutput",name+"Output",0,200,100);
            number(id+"CompMix",name+"Mix",0,100,0);
        }
        return p;
    }
    void prepareToPlay(double rate,int n) override {
        rack.prepare(*this,rate,n);
        meterTimeoutSeconds=std::max(.15,2.*n/rate);
        loudness.prepare(rate); learning=false; progress=0; command=0;
        gainSmooth.reset(rate,.02); blendSmooth.reset(rate,.005);
        gainSmooth.setCurrentAndTargetValue(targetGain());
        blendSmooth.setCurrentAndTargetValue(original->load()>.5f?0.:1.);
    }
    void process(juce::AudioBuffer<float>& b,bool bypass=false) {
        juce::ScopedNoDenormals guard;
        if(!rack.prepared || b.getNumChannels()<2 || !b.getNumSamples()) return;
        handleCommand();
        const auto blend=original->load()>.5f?0.:1.;
        if(comparisonChanged.exchange(false)) {
            gainSmooth.setCurrentAndTargetValue(targetGain());
            blendSmooth.setCurrentAndTargetValue(blend);
        }
        gainSmooth.setTargetValue(targetGain()); blendSmooth.setTargetValue(blend);
        for(int start=0;start<b.getNumSamples();start+=rack.capacity) {
            const int n=std::min(rack.capacity,b.getNumSamples()-start);
            rack.render(*this,b,start,n,bypass);
            for(int j=0;j<n;++j) {
                if(!bypass && loudness.learning()) {
                    loudness.sample(rack.dry.getSample(0,j),rack.dry.getSample(1,j),
                        b.getSample(0,start+j),b.getSample(1,start+j));
                    if(loudness.complete()) { finishLearn(); gainSmooth.setTargetValue(targetGain()); }
                }
                const double gain=gainSmooth.getNextValue(),mix=bypass?0.:blendSmooth.getNextValue();
                for(int c=0;c<2;++c)
                    b.setSample(c,start+j,static_cast<float>(rack.dry.getSample(c,j)*(1-mix)+b.getSample(c,start+j)*gain*mix));
            }
        }
        progress=loudness.seconds(); publishMeters(b);
    }
    void releaseResources() override { rack.release(); peaks[0]=0; peaks[1]=0; }
    void reset() override {
        rack.resetInput();
        for(auto& s:rack.slots) { s.filter=HiLo{}; s.compressor=ReturnCompressor{}; if(s.fx) s.fx->reset(); }
    }
    bool isBusesLayoutSupported(const BusesLayout& b) const override {
        return b.getMainInputChannelSet()==juce::AudioChannelSet::stereo()
            && b.getMainOutputChannelSet()==juce::AudioChannelSet::stereo();
    }
    template<class T> void publishMeters(juce::AudioBuffer<T>& b) {
        for(int c=0;c<2;++c) {
            const auto peak=static_cast<float>(b.getMagnitude(c,0,b.getNumSamples()));
            auto old=peaks[c].load(std::memory_order_relaxed);
            while(old<peak && !peaks[c].compare_exchange_weak(old,peak,std::memory_order_relaxed)) {}
        }
        meterSequence.fetch_add(1,std::memory_order_release);
    }
    void processBlock(juce::AudioBuffer<float>& b,juce::MidiBuffer&) override { process(b); }
    void processBlockBypassed(juce::AudioBuffer<float>& b,juce::MidiBuffer&) override { process(b,true); }
    const juce::String getName() const override { return "YodoMultiVerb"; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }

    double getTailLengthSeconds() const override {
        const juce::ScopedLock lock(getCallbackLock());
        return rack.tail();
    }
    void install(int index,juce::PluginDescription desc,juce::MemoryBlock bytes={},bool restoring=false) {
        const juce::ScopedLock lock(getCallbackLock());
        auto& s=rack.slots[index];
        const unsigned revision=++s.request;
        s.loading=false; s.status.clear();
        if(restoring && s.fx && s.description.isDuplicateOf(desc)) {
            if(bytes.getSize()) s.fx->setStateInformation(bytes.getData(),static_cast<int>(bytes.getSize()));
            s.fx->reset(); s.filter=HiLo{}; s.compressor=ReturnCompressor{}; s.previousDelay=-1;
            return;
        }
        if(restoring || desc.name.isEmpty()) {
            if(s.fx && rack.prepared) s.fx->releaseResources();
            s.fx.reset(); s.description=desc; s.saved=bytes;
            rack.updateLatency(*this);
        }
        if(desc.name.isEmpty()) { if(!restoring) markComparisonChanged(); return; }
        if(desc.name==JucePlugin_Name || desc.isInstrument) { s.status="Choose a stereo effect"; return; }
        s.loading=true;
        const std::weak_ptr<int> valid=alive;
        auto manager=rack.formats;
        manager->createPluginInstanceAsync(desc,rack.rate,rack.capacity,
            [this,index,revision,valid,manager,desc,bytes=std::move(bytes),restoring]
            (std::unique_ptr<juce::AudioPluginInstance> instance,const juce::String& error) {
                if(valid.expired()) return;
                const juce::ScopedLock guard(getCallbackLock());
                auto& slot=rack.slots[index];
                if(revision!=slot.request) return;
                slot.loading=false;
                if(!instance) { slot.status=error.isEmpty()?"Plugin unavailable":error; return; }
                auto buses=instance->getBusesLayout();
                if(buses.inputBuses.isEmpty() || buses.outputBuses.isEmpty()) {
                    slot.status="A stereo audio effect is required"; return;
                }
                for(auto* list:{&buses.inputBuses,&buses.outputBuses})
                    for(int i=0;i<list->size();++i)
                        list->getReference(i)=i==0?juce::AudioChannelSet::stereo():juce::AudioChannelSet::disabled();
                if(!instance->setBusesLayout(buses)) { slot.status="Stereo layout unsupported"; return; }
                instance->setRateAndBufferSizeDetails(rack.rate,rack.capacity);
                if(bytes.getSize()) instance->setStateInformation(bytes.getData(),static_cast<int>(bytes.getSize()));
                if(slot.fx && rack.prepared) slot.fx->releaseResources();
                slot.fx=std::move(instance); slot.description=desc; slot.saved.reset();
                if(rack.prepared) rack.prepareSlot(slot);
                rack.updateLatency(*this);
                if(!restoring) markComparisonChanged();
            });
    }
    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram(int) override {}
    const juce::String getProgramName(int) override { return "Default"; }
    void changeProgramName(int,const juce::String&) override {}
    bool hasEditor() const override { return true; }
    juce::AudioProcessorEditor* createEditor() override;
    void saveComparison(int slot) {
        {
            const juce::ScopedLock lock(getCallbackLock());
            comparisons[static_cast<size_t>(slot)]=captureSound();
            savedComparisons.fetch_or(1u << slot);
            lastComparison=slot;
        }
        markComparisonChanged();
    }
    void recallComparison(int slot) {
        {
            // JUCE's VST3 wrapper uses this lock around processBlock.
            const juce::ScopedLock lock(getCallbackLock());
            const auto& saved=comparisons[static_cast<size_t>(slot)];
            if(!saved.isValid()) return;
            restoreSound(saved.createCopy());
            comparisonChanged=true;
            lastComparison=slot;
        }
        markComparisonChanged();
    }
    bool hasComparison(int slot) const { return (savedComparisons.load() & (1u << slot)) != 0; }
    int selectedComparison() const { return lastComparison.load(); }
    bool isBlind() const { return blind.load(); }
    void startBlind() {
        if(!hasComparison(0) || !hasComparison(1)) return;
        blindFirstSlot=random.nextInt(2);
        blind=true;
        selectBlind(0);
    }
    void selectBlind(int choice) {
        if(isBlind()) recallComparison(blindFirstSlot ^ choice);
    }
    int selectedBlindChoice() const { return selectedComparison() ^ blindFirstSlot; }
    void revealComparison() { blind=false; }

    void getStateInformation(juce::MemoryBlock& dst) override {
        juce::ValueTree saved;
        {
            const juce::ScopedLock lock(getCallbackLock());
            saved=captureSound();
            saved.setProperty("uiSize",uiSize.load(),nullptr);
            saved.setProperty("lastComparison",lastComparison.load(),nullptr);
            for(size_t i=0;i<comparisons.size();++i) {
                if(!comparisons[i].isValid()) continue;
                juce::ValueTree slot(slotTypes[i]);
                slot.appendChild(comparisons[i].createCopy(),nullptr);
                saved.appendChild(slot,nullptr);
            }
        }
        if(auto xml=saved.createXml()) copyXmlToBinary(*xml,dst);
    }
    void setStateInformation(const void* data,int size) override {
        if(auto xml=getXmlFromBinary(data,size); xml && xml->hasTagName(state.state.getType())) {
            auto restored=juce::ValueTree::fromXml(*xml);
            const juce::ScopedLock lock(getCallbackLock());
            for(size_t i=0;i<comparisons.size();++i) {
                const auto slot=restored.getChildWithName(slotTypes[i]);
                comparisons[i]=slot.getChildWithName(defaults.getType());
                if(slot.isValid()) restored.removeChild(slot,nullptr);
            }
            savedComparisons=(comparisons[0].isValid()?1u:0u) | (comparisons[1].isValid()?2u:0u);
            const auto selected=static_cast<int>(restored.getProperty("lastComparison",-1));
            lastComparison=selected>=0 && selected<2 && hasComparison(selected)?selected:-1;
            blind=false; comparisonChanged=false;
            uiSize=juce::jlimit(1,3,static_cast<int>(restored.getProperty("uiSize",2)));
            restored.removeProperty("uiSize",nullptr);
            restored.removeProperty("lastComparison",nullptr);
            pending={};
            if(juce::MessageManager::getInstance()->isThisTheMessageThread()) restoreSound(restored);
            else pending=restored;
        }
    }

    double targetGain() const {
        return match.learned.load() && matching->load()>.5f ? std::pow(10.,match.db.load()/20.) : 1.;
    }
    void requestLearn() { command=learning.load()?2:1; }
    void resetMatch() {
        const juce::ScopedLock lock(getCallbackLock());
        match.clear(); learning=false; progress=0; learnResult=0; command=4;
        matchRevision.fetch_add(1);
    }
    MatchState match;
    std::atomic<int> learnResult{0};
    std::atomic<bool> learning{false};
    std::atomic<float> progress{0};
    std::atomic<int> command{0};
    std::atomic<uint32_t> matchRevision{0};
    std::atomic<int> uiSize{2};
    juce::AudioProcessorValueTreeState state;
    std::atomic<float> peaks[2]{};
    std::atomic<uint32_t> meterSequence{0};
    std::atomic<double> meterTimeoutSeconds{.15};
private:
    juce::ValueTree captureSound() {
        if(pending.isValid()) return pending.createCopy();
        auto saved=state.copyState();

        for(int i=0;i<3;++i) {
            auto& s=rack.slots[i];
            if(s.description.name.isEmpty()) continue;
            auto data=s.saved;
            if(s.fx) s.fx->getStateInformation(data);
            juce::ValueTree item("Return");
            item.setProperty("index",i,nullptr);
            item.setProperty("plugin",s.description.createXml()->toString(),nullptr);
            item.setProperty("preset",data.toBase64Encoding(),nullptr);
            saved.appendChild(item,nullptr);
        }
        saved.setProperty("matchDb",match.db.load(),nullptr);
        saved.setProperty("hasMatch",match.learned.load(),nullptr);
        saved.setProperty("inputLufs",match.inputLufs.load(),nullptr);
        saved.setProperty("outputLufs",match.outputLufs.load(),nullptr);
        return saved;
    }
    void restoreSound(juce::ValueTree restored) {

        for(int i=0;i<3;++i) {
            auto item=restored.getChildWithProperty("index",i);
            juce::PluginDescription desc;
            juce::MemoryBlock bytes;
            if(item.isValid()) {
                if(auto xml=juce::parseXML(item["plugin"].toString())) desc.loadFromXml(*xml);
                bytes.fromBase64Encoding(item["preset"].toString());
                restored.removeChild(item,nullptr);
            }
            install(i,desc,std::move(bytes),true);
        }
        rack.resetInput();
        rack.updateLatency(*this);
        for(const auto& child:defaults) {
            const auto id=child.getProperty("id");
            if(!restored.getChildWithProperty("id",id).isValid()) restored.addChild(child.createCopy(),-1,nullptr);
        }
        const auto db=static_cast<float>(restored.getProperty("matchDb",0.f));
        match.db=std::isfinite(db)?juce::jlimit(-24.f,24.f,db):0.f;
        match.learned=std::isfinite(db)&&static_cast<bool>(restored.getProperty("hasMatch",false));
        const auto in=static_cast<float>(restored.getProperty("inputLufs",0.f));
        const auto out=static_cast<float>(restored.getProperty("outputLufs",0.f));
        match.inputLufs=std::isfinite(in)?in:0.f; match.outputLufs=std::isfinite(out)?out:0.f;
        command=4; learning=false; progress=0; learnResult=0;
        state.replaceState(restored);
    }
    void markComparisonChanged() {
        updateHostDisplay(ChangeDetails{}.withNonParameterStateChanged(true));
    }

    static constexpr const char* slotTypes[]{"ComparisonA","ComparisonB"};
    std::array<juce::ValueTree,2> comparisons;
    std::atomic<unsigned> savedComparisons{0};
    std::atomic<int> lastComparison{-1};
    std::atomic<bool> blind{false},comparisonChanged{false};
    juce::Random random;
    int blindFirstSlot=0;

    void finishLearn() {
        const auto result=loudness.finish();
        if(result==LoudnessMatch::Result::success || result==LoudnessMatch::Result::limited) {
            match.db=static_cast<float>(loudness.trimDb);
            match.inputLufs=static_cast<float>(loudness.inputLufs); match.outputLufs=static_cast<float>(loudness.outputLufs);
            match.learned=true; matchRevision.fetch_add(1);
        }
        learnResult=static_cast<int>(result); learning=false;
    }

    void handleCommand() {
        switch(command.exchange(0)) {
            case 4: loudness.cancel(); learning=false; break;
            case 1: loudness.start(); learning=true; progress=0; learnResult=0; break;
            case 2: if(learning.load()) finishLearn(); break;
        }
    }
    void timerCallback() override {

        {
            const juce::ScopedLock lock(getCallbackLock());
            if(pending.isValid()) {
                auto tree=pending;
                pending={};
                restoreSound(tree);
            }
            for(auto& s:rack.slots)
                if(s.fx && s.latency!=s.fx->getLatencySamples()) { rack.updateLatency(*this); break; }
        }
        const auto revision=matchRevision.load();
        if(revision!=notifiedRevision) {
            notifiedRevision=revision;
            updateHostDisplay(ChangeDetails{}.withNonParameterStateChanged(true));
        }
    }
    LoudnessMatch loudness;
    juce::SmoothedValue<double> gainSmooth{1.},blendSmooth{1.};

    uint32_t notifiedRevision=0;

    juce::ValueTree pending;
    juce::ValueTree defaults;
};

namespace style {
const juce::Colour cream{0xfff4eddb}, ink{0xff252b29}, gold{0xffd7ac61}, muted{0xff858b80};

}
