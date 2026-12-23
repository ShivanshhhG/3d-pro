#pragma once
#include <cmath>
namespace MetroGrid
{
constexpr int Columns=20, Rows=25;
constexpr double West=-21000., Block=18000., Depth=9000., Inner=15000.;
constexpr double East=West+Columns*Block, Edge=Inner+Rows*Depth;
inline double Avenue(int i){return West+i*Block;}
inline double Cross(int i){return i==0?0.:(i<0?-1.:1.)*(Inner+(std::abs(i)-1)*Depth);}
// Fixed slot residues keep traffic stable as the camera crosses block boundaries.
inline int Nearest(int slot,int period,double index)
{
    return slot+period*int(std::round((index-slot)/period));
}
inline double Wrap(double value,double center,double span)
{
    return value-span*std::floor((value-center)/span+.5);
}
}
