#pragma once
#include <algorithm>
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

namespace ZoneSix
{
constexpr double Left=-85000,Right=415000,Limit=250000,WestBank=125000,EastBank=175000;
constexpr int Bridges[]={15,5,-9,-18};
inline bool Bridge(double y)
{
    for(int row:Bridges) if(std::abs(y-MetroGrid::Cross(row))<=1150.) return true;
    return false;
}
inline bool Water(double x,double y)
{
    return x>WestBank && x<EastBank && !Bridge(y);
}
inline bool Runway(double x,double y)
{
    return x>214000 && x<320000 && y<-97000 && y>-203000;
}
inline bool Mountains(double x,double y){return y>204000 && x<123000;}
inline bool RoadAllowed(double x,double y)
{
    if(x<Left || x>Right || std::abs(y)>Limit || Water(x,y) || Mountains(x,y) || Runway(x,y)) return false;
    if(!Bridge(y) && x>178000 && x<285000 && ((y>100000 && y<191000) || (y>-40000 && y<49000))) return false;
    if(x<-26400 && x>-75000 && std::abs(y)<14000) return false;
    return true;
}
inline double Ridge(double x,double y)
{
    double rise=std::clamp((y-204000.)/41000.,0.,1.)*std::clamp((123000.-x)/18000.,0.,1.);
    double rock=std::sin(x*.00011+y*.00016)*4100.+std::sin(x*.00023-y*.00018)*2600.
        +std::cos(y*.0007+x*.00052)*900.+std::sin(x*.0017-y*.0012)*310.;
    return rise*(20500.+rock);
}
}

namespace GrandPark
{
constexpr double Left=-55900, South=34100, Span=87800;
inline bool Inside(double x,double y)
{
    return x>=Left && x<=Left+Span && y>=South && y<=South+Span;
}
inline double Wave(double t)
{
    const double angle=6.28318530718*std::clamp(t,0.,1.);
    return std::sin(angle)*(.5-.5*std::cos(angle));
}
inline double AlongX(double y){return -3000.+12400.*Wave((y-South)/Span);}
inline double AlongY(double x){return 78000.+16100.*Wave((x-Left)/Span);}
inline double Height(double x,double y)
{
    const double u=(x-Left)/Span, v=(y-South)/Span;
    const double a=std::sin(3.14159265*u)*std::sin(3.14159265*v);
    const double shoulder=std::clamp((std::min(std::abs(x-AlongX(y)),std::abs(y-AlongY(x)))-640.)/5200.,0.,1.);
    const double rises=1250.*std::sin(16.*u+4.*v)+810.*std::cos(21.*v-3.*u)+210.*std::sin(45.*u+22.*v);
    return a*a*(3860.+820.*std::sin(10.*u+7.*v)+shoulder*shoulder*(3.-2.*shoulder)*rises);
}
}
