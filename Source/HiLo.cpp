#include "HiLo.h"
#include <cmath>

using VstInt32=int32_t;
using BiquadHiLo=HiLo;
#define __BiquadHiLo_H
#include "../third_party/airwindows/BiquadHiLoProc.cpp"

void HiLo::apply(float** channels,int n,double sr,float hp,float lp) {
    // Invert the Airwindows control curves. Zero in either raw control
    // disables that filter. Skip the entire stage (including dither) at unity.
    if(hp<=20 && (lp>=20000 || lp>=sr*.5)) {
        if(A!=0 || B!=0) *this=HiLo{};
        return;
    }
    rate=sr;
    A=hp<sr*.5 ? (hp-20.f)/330.f : 0.f;
    B=lp<sr*.5 ? 1.f-std::sqrt((lp-3000.f)/17000.f) : 0.f;
    processReplacing(channels,channels,n);
}
