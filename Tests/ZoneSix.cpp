#include "../Source/LastStand/MetroGrid.h"
#include <cassert>
int main()
{
    using namespace ZoneSix;
    static_assert(Right-Left==500000 && Limit*2==500000);
    int crossings=0;
    for(int i=-26;i<=26;++i)
    {
        double y=MetroGrid::Cross(i);
        if (!RoadAllowed(150000,y)) continue;
        ++crossings;
        for(int x=120000;x<=180000;x+=100)
            for(int offset:{-900,0,900}) assert(RoadAllowed(x,y+offset));
        assert(Water(150000,y+1151));
    }
    assert(crossings==4);
    assert(!RoadAllowed(264000,-150000));
    assert(!RoadAllowed(228000,23500));
    assert(!RoadAllowed(205000,118500));
    assert(RoadAllowed(-3000,0));
    for(int x=-85000;x<=123000;x+=800)
    {
        assert(Ridge(x,204000)==0);
        assert(Ridge(x,249000)>=0);
        assert(Ridge(x,249000)<30000);
    }
    assert(Ridge(0,249000)>10000);
}
