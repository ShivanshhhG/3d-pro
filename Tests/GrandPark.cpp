#include "../Source/LastStand/MetroGrid.h"
#include <cassert>
#include <cstdio>
int main(){
    using namespace GrandPark;
    double grade=0,peak=0;
    for(int i=0;i<=878;++i){
        double x=Left+i*100,y=South+i*100;
        for(double offset:{-375.,0.,375.}){
            double a=AlongX(y)+offset,b=AlongY(x)+offset;
            assert(Inside(a,y)&&Inside(x,b));
            grade=std::max({grade,std::abs(Height(a+100,y)-Height(a,y))/100.,
                std::abs(Height(a,y+100)-Height(a,y))/100.,
                std::abs(Height(x+100,b)-Height(x,b))/100.,
                std::abs(Height(x,b+100)-Height(x,b))/100.});
            peak=std::max({peak,Height(a,y),Height(x,b)});
        }
    }
    std::printf("road high %.1f m, steepest axial slope %.1f%%\n",peak/100,grade*100);
    assert(peak>3000 && grade<.26);
    assert(AlongX(South)==MetroGrid::Avenue(1)&&AlongY(Left)==MetroGrid::Cross(8));
}
