#include "ButterComp2.h"
#include <math.h>

using VstInt32=int32_t;
using ButterComp2=ReturnCompressor;
#define __ButterComp2_H
#include "../third_party/airwindows/ButterComp2Proc.cpp"

void ReturnCompressor::apply(float** channels, int samples, double sampleRate,
                             float compression, float output, float mix) {
    if(mix<=0) {
        if(C!=0) *this=ReturnCompressor{};
        return;
    }
    rate=sampleRate;
    A=compression*.01f;
    B=output*.005f;
    C=mix*.01f;
    processReplacing(channels,channels,samples);
}
