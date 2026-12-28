#pragma once
#include <cstdint>

// Minimal host for the Airwindows DeEss processing functions.
class DeEsser {
public:
    void apply(float** channels, int samples, double sampleRate,
               float intensity, float maxReductionDb, float frequency);

private:
    void processReplacing(float**, float**, int32_t);
    void processDoubleReplacing(double**, double**, int32_t);
    double getSampleRate() const { return rate; }

    double rate=44100;
    float A=0, B=.5f, C=.5f;
    double s1L=0, s2L=0, s3L=0, m1L=0, m2L=0;
    double s1R=0, s2R=0, s3R=0, m1R=0, m2R=0;
    double ratioAL=1, ratioBL=1, iirSampleAL=0, iirSampleBL=0;
    double ratioAR=1, ratioBR=1, iirSampleAR=0, iirSampleBR=0;
    bool flip=false;
    uint32_t noisesourceL=0, noisesourceR=850010;
    uint32_t fpdL=0x12345678u, fpdR=0x87654321u;
};
