#pragma once
#include <JuceHeader.h>
#include "HiLo.h"
#include "DeEss.h"
#include "ButterComp2.h"

// The first stereo pair in history aligns the dry signal with plugin latency.
// The second pair feeds all three reverb predelays from the shared DeEss stage.
struct Rack {
    struct Slot {
        std::shared_ptr<juce::AudioPluginInstance> fx;
        juce::PluginDescription description;
        juce::MemoryBlock saved;
        juce::String status;
        HiLo filter;
        ReturnCompressor compressor;
        std::atomic<float> *compression=nullptr,*compOutput=nullptr,*compMix=nullptr;
        std::atomic<float> *hp=nullptr,*lp=nullptr;
        float previousDelay=-1;
        int latency=0;
        unsigned request=0;
        bool loading=false;
        std::atomic<float> *delay=nullptr,*level=nullptr,*mute=nullptr;
    };
    std::array<Slot,3> slots;
    std::shared_ptr<juce::AudioPluginFormatManager> formats=std::make_shared<juce::AudioPluginFormatManager>();
    juce::AudioBuffer<float> history,send,dry;
    DeEsser deEss;
    std::atomic<float> *deEssIntensity=nullptr,*deEssMax=nullptr,*deEssFrequency=nullptr;
    juce::MidiBuffer midi;
    double rate=44100;
    int capacity=512,pos=0,latency=0;
    bool prepared=false;
    std::atomic<float> *spread=nullptr,*dryLevel=nullptr;
    Rack() { juce::addDefaultFormatsToManager(*formats); }
    void bind(juce::AudioProcessorValueTreeState& state) {
        for(int i=0;i<3;++i) {
            auto prefix="r"+juce::String(i+1);
            slots[i].hp=state.getRawParameterValue(prefix+"HP");
            slots[i].lp=state.getRawParameterValue(prefix+"LP");
            slots[i].delay=state.getRawParameterValue(prefix+"Delay");
            slots[i].level=state.getRawParameterValue(prefix+"Level");
            slots[i].mute=state.getRawParameterValue(prefix+"Mute");
            slots[i].compression=state.getRawParameterValue(prefix+"Comp");
            slots[i].compOutput=state.getRawParameterValue(prefix+"CompOutput");
            slots[i].compMix=state.getRawParameterValue(prefix+"CompMix");
        }
        deEssIntensity=state.getRawParameterValue("deEssIntensity");
        deEssMax=state.getRawParameterValue("deEssMax");
        deEssFrequency=state.getRawParameterValue("deEssFrequency");
        spread=state.getRawParameterValue("spread");
        dryLevel=state.getRawParameterValue("dry");
    }
    void prepareSlot(Slot& s) {
        if(!s.fx) return;
        s.fx->setRateAndBufferSizeDetails(rate,capacity);
        s.fx->prepareToPlay(rate,capacity);
        s.filter=HiLo{}; s.compressor=ReturnCompressor{}; s.previousDelay=-1;
    }
    void updateLatency(juce::AudioProcessor& host) {
        int maximum=0;
        for(auto& s:slots) {
            s.latency=s.fx?s.fx->getLatencySamples():0;
            maximum=std::max(maximum,s.latency);
        }
        const int length=maximum+capacity+static_cast<int>(std::ceil(rate*.5))+2;
        if(history.getNumSamples()!=length) {
            history.setSize(4,length); history.clear(); pos=0;
        }
        if(maximum!=latency) {
            for(auto& s:slots) s.previousDelay=-1;
            latency=maximum;
            host.setLatencySamples(latency);
        }
    }
    void prepare(juce::AudioProcessor& host,double sr,int n) {
        rate=sr; capacity=std::max(1,n);
        send.setSize(2,capacity); dry.setSize(2,capacity);
        for(auto& s:slots) prepareSlot(s);
        updateLatency(host);
        resetInput(); prepared=true;
    }
    void resetInput() {
        history.clear(); pos=0; deEss=DeEsser{};
    }
    void release() {
        if(prepared) for(auto& s:slots) if(s.fx) s.fx->releaseResources();
        prepared=false;
    }
    double tail() const {
        double seconds=0;
        for(auto& s:slots) if(s.fx) seconds=std::max(seconds,.5+s.fx->getTailLengthSeconds());
        return seconds;
    }
    static void spatialise(float& l,float& r,float width) {
        if(width==1) return;
        const float mid=.5f*(l+r),side=.5f*(l-r)*width;
        l=mid+side; r=mid-side;
    }
    void render(juce::AudioProcessor& host,juce::AudioBuffer<float>& out,int offset,int n,bool bypass) {
        const int length=history.getNumSamples();
        bool any=false;
        for(auto& s:slots) any|=bool(s.fx);
        const float dryGain=any?dryLevel->load()*.01f:1.f;
        for(int c=0;c<2;++c)
            send.copyFrom(c,0,out,c,offset,n);
        auto channels=send.getArrayOfWritePointers();
        float* stereo[]{channels[0],channels[1]};
        deEss.apply(stereo,n,rate,deEssIntensity->load(),deEssMax->load(),deEssFrequency->load());
        for(int c=0;c<2;++c) {
            const auto* wet=send.getReadPointer(c);
            auto* wetRing=history.getWritePointer(c+2);
            auto* in=out.getWritePointer(c,offset);
            auto* ring=history.getWritePointer(c);
            auto* original=dry.getWritePointer(c);
            for(int j=0;j<n;++j) {
                const int index=(pos+j)%length;
                ring[index]=in[j];
                wetRing[index]=wet[j];
                original[j]=ring[(pos+j+length-latency)%length];
                in[j]=original[j]*dryGain;
            }
        }
        for(int i=0;i<3 && !bypass;++i) {
            auto& s=slots[i];
            if(!s.fx) continue;
            const float target=static_cast<float>(rate*.001*s.delay->load()+latency-s.latency);
            if(s.previousDelay<0) s.previousDelay=target;
            for(int c=0;c<2;++c) {
                auto* ring=history.getReadPointer(c+2);
                auto* dst=send.getWritePointer(c);
                for(int j=0;j<n;++j) {
                    const float d=s.previousDelay+(target-s.previousDelay)*((j+1.f)/n);
                    const int whole=static_cast<int>(d);
                    const int index=(pos+j+length-whole)%length;
                    dst[j]=ring[index]+(d-whole)*(ring[index?index-1:length-1]-ring[index]);
                }
            }
            s.previousDelay=target;
            juce::AudioBuffer<float> block(send.getArrayOfWritePointers(),2,n);
            midi.clear();
            {
                const juce::ScopedLock lock(s.fx->getCallbackLock());
                s.fx->setPlayHead(host.getPlayHead());
                s.fx->setNonRealtime(host.isNonRealtime());
                if(s.fx->isSuspended()) continue;
                s.fx->processBlock(block,midi);
            }
            float* channels[]{block.getWritePointer(0),block.getWritePointer(1)};
            s.filter.apply(channels,n,rate,s.hp->load(),s.lp->load());
            s.compressor.apply(channels,n,rate,s.compression->load(),s.compOutput->load(),s.compMix->load());
            if(s.mute->load()>.5f) continue;
            const float width=i==0?0.f:i==1?spread->load()*.01f:1.f;
            const float gain=s.level->load()*.01f;
            for(int j=0;j<n;++j) {
                auto l=block.getSample(0,j),r=block.getSample(1,j);
                spatialise(l,r,width);
                out.addSample(0,offset+j,l*gain);
                out.addSample(1,offset+j,r*gain);
            }
        }
        pos=(pos+n)%length;
    }
};
