#include "../Source/LastStand/ZoneMap.h"
#include <cassert>
#include <cstdio>
using namespace ZoneMap;
void expect(double x,double y,double u,double v,double tolerance=0.001)
{
    const Point p=Project(x,y);
    assert(std::hypot(u-p.x,v-p.y)<=tolerance);
}
int main()
{
    expect(151000,-202000,374,986);
    expect(228000,23500,645,499);
    expect(267000,-150000,574,866);
    expect(-12000,78000,106,405);
    expect(205000,111000,589,295,5);
    expect(274000,172500,602,162,6);
    const Point west[]={{322,214},{357,366},{302,656},{226,845}};
    const Point east[]={{528,217},{502,368},{469,727},{414,941}};
    for(int i=0;i<4;++i){
        double y=MetroGrid::Cross(ZoneSix::Bridges[i]);
        expect(ZoneSix::WestBank,y,west[i].x,west[i].y);
        expect(ZoneSix::EastBank,y,east[i].x,east[i].y);
        expect(150000,y,(west[i].x+east[i].x)/2,(west[i].y+east[i].y)/2,6);
    }
    // A positive determinant at all four corners implies no folds within
    // a bilinear cell (the determinant varies affinely in u and v).
    for(int i=0;i<Columns-1;++i) for(int j=0;j<Rows-1;++j)
    for(int r=j;r<=j+1;++r) for(int c=i;c<=i+1;++c){
        Point a=Image[r][i], b=Image[r][i+1], d=Image[j][c], e=Image[j+1][c];
        if((b.x-a.x)*(e.y-d.y)<=(b.y-a.y)*(e.x-d.x)){
            std::printf("Fold at %d %d\n",i,j);
            return 1;
        }
    }
    for(int x=-85000;x<=415000;x+=500) for(int y=-250000;y<=250000;y+=500){
        assert(Covered(x,y));
        Point p=Project(x,y);
        assert(p.x>=0 && p.x<=Width && p.y>=0 && p.y<=Height);
    }
    for (auto frame:{Fit(1600,900,864,1152),Fit(1600,900,1728,2304)}){
        assert(frame.left==462.5 && frame.top==0);
        Point plaza=frame.Screen(228000,23500);
        assert(plaza.x==462.5+645*900./1152 && plaza.y==499*900./1152);
        Point start=frame.Screen(125000,-168000), finish=frame.Screen(175000,-168000);
        assert(finish.x>start.x && finish.y>start.y);
    }
    const Frame portrait=Fit(600,1000,864,1152);
    assert(portrait.left==0 && portrait.top==100);
    assert(!Covered(416000,0) && !Covered(0,-250001));
}
