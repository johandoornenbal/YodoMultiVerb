#pragma once
#include <cstdint>

// Minimal host for the Airwindows ButterComp2 processing functions.
class ReturnCompressor {
public:
    void apply(float** channels, int samples, double sampleRate,
               float compression, float output, float mix);

private:
    void processReplacing(float**, float**, int32_t);
    void processDoubleReplacing(double**, double**, int32_t);
    double getSampleRate() const { return rate; }

    double rate=44100;
    float A=0, B=.5f, C=0;
    double controlAposL=1, controlAnegL=1, controlBposL=1, controlBnegL=1;
    double controlAposR=1, controlAnegR=1, controlBposR=1, controlBnegR=1;
    double targetposL=1, targetnegL=1, lastOutputL=0;
    double targetposR=1, targetnegR=1, lastOutputR=0;
    bool flip=false;
    uint32_t noisesourceL=0, noisesourceR=850010;
    uint32_t fpdL=0x12345678u, fpdR=0x87654321u;
};
