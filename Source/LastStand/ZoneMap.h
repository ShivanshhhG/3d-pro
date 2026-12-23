#pragma once
#include "MetroGrid.h"

namespace ZoneMap
{
struct Point { double x,y; };
constexpr double Width=864., Height=1152.;

// Control mesh for the supplied portrait artwork. Columns and rows use world
// centimetres. Each point is an image pixel measured from the top left.
// Keep river banks, bridge decks and district centres as interpolation knots.
constexpr double East[]={ZoneSix::Left,-12000,65000,ZoneSix::WestBank,151000,
                          ZoneSix::EastBank,228000,267000,320000,ZoneSix::Right};
constexpr double North[]={ZoneSix::Limit,172500,141000,111000,78000,51000,23500,0,
                          -36500,-87000,-150000,-168000,-202000,-ZoneSix::Limit};
constexpr int Columns=sizeof(East)/sizeof(double), Rows=sizeof(North)/sizeof(double);
constexpr Point Image[Rows][Columns]={
    {{0,0},{126,0},{245,0},{343,0},{445,0},{544,0},{594,0},{650,0},{722,0},{864,0}},
    {{0,138},{122,157},{230,156},{320,153},{430,154},{530,156},{566,157},{591,162},{686,165},{864,164}},
    {{0,216},{128,222},{227,216},{322,214},{426,215},{528,217},{585,217},{636,216},{696,211},{864,209}},
    {{0,297},{121,296},{247,290},{341,289},{439,291},{531,295},{628,296},{673,294},{715,291},{864,290}},
    {{0,391},{106,405},{250,337},{360,334},{431,335},{510,336},{606,335},{663,333},{725,330},{864,325}},
    {{0,456},{121,458},{246,381},{357,366},{429,367},{502,368},{612,366},{668,365},{729,365},{864,364}},
    {{0,528},{133,524},{240,483},{337,467},{426,478},{519,485},{645,499},{692,493},{750,485},{864,471}},
    {{0,578},{148,581},{251,538},{325,520},{422,522},{530,530},{636,546},{692,543},{756,540},{864,534}},
    {{0,637},{143,639},{245,592},{314,575},{425,579},{548,591},{616,600},{679,602},{754,602},{864,606}},
    {{0,709},{130,724},{224,647},{302,656},{388,692},{469,727},{605,779},{690,816},{754,848},{864,879}},
    {{0,785},{120,799},{198,780},{243,806},{338,848},{428,887},{505,875},{574,866},{690,919},{864,960}},
    {{0,841},{104,849},{174,832},{226,845},{324,895},{414,941},{496,978},{563,1008},{665,1057},{864,1085}},
    {{0,997},{94,996},{157,971},{206,958},{374,986},{435,1018},{477,1040},{551,1073},{652,1111},{864,1125}},
    {{0,1152},{85,1152},{155,1152},{200,1152},{365,1152},{430,1152},{476,1152},{546,1152},{641,1152},{864,1152}}
};

inline bool Covered(double x,double y)
{
    return x>=ZoneSix::Left && x<=ZoneSix::Right && std::abs(y)<=ZoneSix::Limit;
}

inline Point Project(double x,double y)
{
    x=std::clamp(x,ZoneSix::Left,ZoneSix::Right);
    y=std::clamp(y,-ZoneSix::Limit,ZoneSix::Limit);
    int i=0,j=0;
    while(i<Columns-2 && x>East[i+1]) ++i;
    while(j<Rows-2 && y<North[j+1]) ++j;
    const double u=(x-East[i])/(East[i+1]-East[i]);
    const double v=(North[j]-y)/(North[j]-North[j+1]);
    auto mix=[](Point a,Point b,double t){return Point{a.x+(b.x-a.x)*t,a.y+(b.y-a.y)*t};};
    return mix(mix(Image[j][i],Image[j][i+1],u),mix(Image[j+1][i],Image[j+1][i+1],u),v);
}

// Apply the same letterboxing as the original texture to every projected point.
struct Frame
{
    double left,top,width,height;
    Point Screen(double x,double y) const
    {
        const Point p=Project(x,y);
        return {left+width*p.x/Width,top+height*p.y/Height};
    }
};
inline Frame Fit(double screenW,double screenH,double imageW,double imageH)
{
    const double scale=std::min(screenW/imageW,screenH/imageH);
    const double w=scale*imageW,h=scale*imageH;
    return {(screenW-w)*.5,(screenH-h)*.5,w,h};
}
}
