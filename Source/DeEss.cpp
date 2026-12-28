#include "DeEss.h"
#include <algorithm>
#include <math.h>

using VstInt32=int32_t;
using DeEss=DeEsser;
#define __DeEss_H
#include "../third_party/airwindows/DeEssProc.cpp"

void DeEsser::apply(float** channels, int samples, double sampleRate,
                   float intensity, float maxReductionDb, float frequency) {
    if(intensity<=0 || maxReductionDb>=0) {
        if(A!=0) *this=DeEsser{};
        return;
    }
    rate=sampleRate;
    A=intensity*.01f;
    B=1.f+maxReductionDb/48.f;
    C=frequency*.01f;
    processReplacing(channels,channels,samples);
}
