#include "../Source/LastStand/MetroGrid.h"
#include <cassert>
#include <set>
using namespace MetroGrid;
int main()
{
    assert(Avenue(0)==West && Avenue(20)==East && East-West==360000);
    assert(Cross(26)==Edge && Cross(-26)==-Edge && 2*Edge==480000);
    int blocks=0;
    for(int i=0;i<Columns;++i)
    for(int j=-26;j<26;++j)
    {
        const double span=Cross(j+1)-Cross(j);
        assert(span==9000 || span==15000);
        if(i<3 && (j==-1 || j==0)) continue;
        ++blocks;
        assert(Avenue(i)+1200 < Avenue(i+1)-1200);
        assert(Cross(j)+1250 < Cross(j+1)-1250);
    }
    assert(blocks==1034);
    for(int pos=-245000;pos<=343000;pos+=100)
    {
        for(int period : {3,5})
        {
            double index=period==3?(pos-West)/Block:
                (pos<0?-1.:1.)*std::fmax(0.,(std::abs(pos)-6000.)/Depth);
            std::set<int> seen;
            for(int k=0;k<period;++k) seen.insert(Nearest(k,period,index));
            assert(int(seen.size())==period && seen.count(int(std::round(index))));
        }
        for(double span : {49500.,28350.})
        {
            double offset=Wrap(901267,pos,span)-pos;
            assert(offset>=-span*.5 && offset<span*.5);
        }
    }
}
