#include "../Source/LastStand/StreetContact.h"
#include <cassert>

int main()
{
    double nearHit=0,farHit=500;
    assert(StreetContact::Clip(-300,1,25,nearHit,farHit));
    assert(nearHit==275 && farHit==325);
    assert(StreetContact::Clip(10,0,15,nearHit,farHit));
    assert(!StreetContact::Clip(20,0,15,nearHit,farHit));
    nearHit=0;
    farHit=200; // Wall between the camera and the target.
    assert(!StreetContact::Clip(-300,1,25,nearHit,farHit));
    double speed=0;
    for(int i=0;i<240;++i) speed=StreetContact::Speed(speed,1,false,1./60);
    assert(speed==2250);
    for(int i=0;i<60;++i) speed=StreetContact::Speed(speed,1,true,1./60);
    assert(speed==0);
    for(int i=0;i<60;++i) speed=StreetContact::Speed(speed,-1,false,1./60);
    assert(speed==-620);
}
