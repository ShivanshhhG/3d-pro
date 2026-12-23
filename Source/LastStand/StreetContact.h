#pragma once
#include <algorithm>
#include <cmath>

namespace StreetContact
{
// Clip a finite ray against a box in the participant's local coordinates.
inline bool Clip(double origin,double direction,double extent,double& start,double& end)
{
    if (std::abs(direction)<1.e-8) return std::abs(origin)<=extent;
    double a=(-extent-origin)/direction, b=(extent-origin)/direction;
    if (a>b) std::swap(a,b);
    start=std::max(start,a);
    end=std::min(end,b);
    return start<=end;
}

inline double Speed(double current,double throttle,bool brake,double dt)
{
    const double target=brake?0.:throttle*(throttle<0?620.:2250.);
    const double step=dt*(brake?3000.:throttle==0?570.:1250.);
    return current+std::clamp(target-current,-step,step);
}
}
