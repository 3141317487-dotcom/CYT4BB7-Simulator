#include "generator.hpp"
#include <cassert>
#include <fstream>
#include <iostream>
int main(){
    int n=0;
    double maxw=0,maxh=0;
    for (int style=0;style<3;++style) for (int cross=0;cross<=4;++cross)
    for (int single=0;single<=3;++single) for(int eight=0;eight<=1;++eight)
    for (unsigned i=0;i<24;++i) {
        courses::Options o{style,cross,single,bool(eight),10000+i*3251};
        auto p=courses::generate(o);
        assert(p.crosses.size()==2u*cross && p.rings.size()==unsigned(2*eight+single));
        int pairs=0;
        for (size_t j=1;j<p.rings.size();++j) pairs+=p.rings[j].tangent.s==p.rings[j-1].tangent.s;
        assert(pairs==eight && p.minRadius>=.50);
        for (size_t j=0;j<p.crosses.size();j+=2) {
            auto a=p.crosses[j],b=p.crosses[j+1];
            assert((a.pose.p-b.pose.p).len()<1e-6);
            assert(std::abs(a.pose.forward().dot(b.pose.forward()))<1e-6);
            assert(b.s-a.s<3.9);
        }
        maxw=std::max(maxw,p.w);maxh=std::max(maxh,p.h);
        if (!i) {
            assert(p.text==courses::generate(o).text);
            std::ofstream("build/generated-check.txt")<<p.text;
            Track t("build/generated-check.txt");
            assert(std::abs(t.length-p.length)<.00001 && t.road.size()==p.road.size());
            assert(t.crossings.size()==p.crosses.size() && t.rings.size()==p.rings.size());
            assert(t.gray(t.at(0).p.x,t.at(0).p.y)==Track::white);
        }
        ++n;
    }
    std::cout<<"PASS "<<n<<" seeds/options, 120 raster reloads; max field "<<maxw<<" x "<<maxh<<"\n";
}
