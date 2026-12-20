#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>

// Synthetic camera stress cases, not measured characteristics of the MT9V03X.
enum class Noise { off, mild, mixed, strong, light, grain };
constexpr Noise presets[]={Noise::mild,Noise::mixed,Noise::strong,Noise::light,Noise::grain};
inline Noise nextNoise(Noise mode) {
    for (unsigned i=1;i<sizeof(presets)/sizeof(*presets);++i)
        if (presets[i-1]==mode) return presets[i];
    return presets[0];
}

struct NoiseSpec {
    const char *name;
    double drift;
    float shadow,glare,grain;
};
constexpr NoiseSpec noiseSpec(Noise mode) {
    // Peak exposure swing, shadow attenuation, glare blend and grain amplitude
    // in 8-bit gray levels. Only the last three are stress conditions.
    switch (mode) {
    case Noise::mild:   return {"mild",   .035, .22f, .20f,  4.f};
    case Noise::mixed:  return {"mixed",  .070, .34f, .40f, 12.f};
    case Noise::strong: return {"strong", .130, .61f, .73f, 30.f};
    case Noise::light:  return {"light",  .130, .61f, .73f,  0.f};
    case Noise::grain:  return {"grain",  .000, .00f, .00f, 30.f};
    default:            return {"off",    .000, .00f, .00f,  0.f};
    }
}
inline const char *noiseName(Noise mode) { return noiseSpec(mode).name; }

struct NoiseFrame {
    // The two isolated cases use the same components as the strong case.
    // A fixed seed and a fresh stream per simulated frame allow exact replay.
    static constexpr std::uint32_t seed=0x4bb7037du;
    std::uint32_t state;
    float sx, sy, exposure, shadow, glare, grain;

    NoiseFrame(Noise mode,int frame,double seconds,double width,double height)
        : state(seed+0x9e3779b9u*std::uint32_t(frame)),
          sx(float(7/width)),sy(float(5/height)) {
        auto spec=noiseSpec(mode);
        // Slow change in exposure plus a faster lamp ripple, in simulated time.
        double wave=.7*std::sin(6.283185307*1.13*seconds)+.3*std::sin(6.283185307*8.7*seconds);
        exposure=float(1+spec.drift*wave);
        shadow=spec.shadow;
        glare=spec.glare;
        grain=spec.grain;
    }

    // The light pattern stays on the floor as the car moves and turns.
    // Coordinates are in a nominal 7 x 5 m field, scaled to custom maps.
    static float fade(float t) {
        t=std::clamp(t,0.f,1.f);
        return t*t*(3-2*t);
    }
    static float spot(float x,float y) { return fade(1-x*x-y*y); }
    unsigned char pixel(unsigned char base,double worldX,double worldY) {
        float value=base;
        if (shadow>0) {
            float x=float(worldX)*sx, y=float(worldY)*sy;
            float beam=fade((.30f-std::abs(x-.32f*y-2.43f))/.16f);
            float band=fade((.27f-std::abs(y+.19f*x-3.04f))/.14f);
            float shade=std::max(beam,band);
            float reflection=std::max({spot((x-4.42f)/.53f,(y-4.77f)/.30f),
                spot((x-6.47f)/.42f,(y-1.20f)/.55f),
                spot((x-1.52f)/.51f,(y-.50f)/.32f)});
            value*=exposure*(1-shadow*shade);
            value+=(255-value)*glare*reflection;
        }
        if (grain>0) {
            state^=state<<13;
            state^=state>>17;
            state^=state<<5;
            // Sum of two uniform bytes gives zero-centred triangular read noise.
            int error=int(state&255)+int((state>>8)&255)-255;
            value+=error*(grain/255);
        }
        return static_cast<unsigned char>(std::clamp(value+.5f,0.f,255.f));
    }
};
