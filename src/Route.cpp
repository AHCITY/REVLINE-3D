#include "Content.h"
#include <algorithm>
#include <cmath>

namespace median {
// Uniform periodic cubic B-spline. The analytic derivative keeps cameras,
// traffic and the lateral model tangent to the same continuous road.
double Content::route(double s,bool derivative) const {
    const double u=s/spacing;
    const int n=static_cast<int>(knots.size());
    const int i=(static_cast<int>(std::fmod(std::floor(u),n))+n)%n;
    const double t=u-std::floor(u);
    const double a=knots[(i+n-1)%n], b=knots[i], c=knots[(i+1)%n], d=knots[(i+2)%n];
    const double p=-a+3*b-3*c+d, q=3*a-6*b+3*c, r=3*(c-a);
    if(derivative) return ((3*p*t+2*q)*t+r)/(6*spacing);
    return (((p*t+q)*t+r)*t+a+4*b+c)/6;
}

int Content::stage(double s) const {
    if(stages.empty()) return 0;
    return static_cast<int>(std::fmod(std::floor(std::max(0.,s)/stageLength),stages.size()));
}

float Content::condition(double s,bool wet) const {
    const float fixed=wet?rain:night;
    if(fixed>=0) return fixed;
    const auto ramp=[](float a,float b,float x) {
        float t=std::clamp((x-a)/(b-a),0.f,1.f);
        return t*t*(3-2*t);
    };
    if(!stages.empty()) {
        const int i=stage(s);
        const auto& a=stages[i];
        const auto& b=stages[(i+1)%stages.size()];
        const float t=ramp(.70f,1.f,static_cast<float>(std::fmod(std::max(0.,s)/stageLength,1.)));
        return wet?a.rain+t*(b.rain-a.rain):a.night+t*(b.night-a.night);
    }
    const float phase=static_cast<float>(std::fmod(std::max(0.,s),9240.));
    if(wet) return ramp(4720,5300,phase)*(1-ramp(6850,7550,phase));
    return .06f+.86f*ramp(550,6200,phase)*(1-ramp(7640,9210,phase));
}
} // namespace median
