#pragma once
#include <cstdint>

// Minimal host for the unmodified Airwindows BiquadHiLo processing file.
struct HiLo {
    void processReplacing(float**,float**,int32_t);
    void processDoubleReplacing(double**,double**,int32_t);
    double getSampleRate() const { return rate; }
    double rate=44100;
    float A=0,B=0;
	enum {
		hilp_freq, hilp_temp,
		hilp_a0, hilp_a1, hilp_b1, hilp_b2,
		hilp_c0, hilp_c1, hilp_d1, hilp_d2,
		hilp_e0, hilp_e1, hilp_f1, hilp_f2,
		hilp_aL1, hilp_aL2, hilp_aR1, hilp_aR2,
		hilp_cL1, hilp_cL2, hilp_cR1, hilp_cR2,
		hilp_eL1, hilp_eL2, hilp_eR1, hilp_eR2,
		hilp_total
    };
    double highpass[hilp_total]{},lowpass[hilp_total]{};
    uint32_t fpdL=0x12345678u,fpdR=0x87654321u;
    void apply(float** channels,int n,double sr,float hp,float lp);
};
