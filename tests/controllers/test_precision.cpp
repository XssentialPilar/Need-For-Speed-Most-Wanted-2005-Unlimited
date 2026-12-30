#include "../../src/input/nfs_pad_precision.hpp"
#include <cstdio>
#include <cstdlib>
using namespace pad_precision;
#define CHECK(expr) do { if (!(expr)) { std::printf("FAIL line %d: %s\n",__LINE__,#expr); return 1; } } while(0)

int main() {
    Options options;
    float sweep[32768]{};
    for(int i=0;i<=32767;++i) {
        auto v = static_cast<std::int16_t>(i);
        const auto a = Filter({v,0,0,v,v,v}, options);
        CHECK(a.lt == a.rt && a.lt >= 0 && a.lt <= 1);
        CHECK(a.lx == a.ry && a.ly == 0 && a.rx == 0);
        CHECK(a.lt == Direction(a,false,2,false) && a.rt == Direction(a,true,2,false));
        CHECK(Direction(a,true,2,true)==0 && Direction(a,false,2,true)==0);
        CHECK(i <= 655 ? a.lt == 0 : a.lt > sweep[i-1]);
        sweep[i]=a.lt;
        CHECK(i <= 2621 ? a.lx == 0 : a.lx > 0);
    }
    CHECK(sweep[32767]==1);
    for(int i=32767;i>=0;--i) {
        auto v=static_cast<std::int16_t>(i);
        auto a=Filter({0,0,0,0,v,0}, options);
        CHECK(a.lt==sweep[i] && a.rt==0);
        a=Filter({0,0,0,0,0,v}, options);
        CHECK(a.rt==sweep[i] && a.lt==0);
    }
    std::puts("PASS LT RT 32768 input codes, both directions and independent release");
    float last=-2;
    for(int i=-32768;i<=32767;++i) {
        auto v=static_cast<std::int16_t>(i);
        auto a=Filter({v,0,0,v,0,0},options);
        CHECK(a.lx>=last && a.lx==a.ry && a.lx>=-1 && a.lx<=1);
        if (std::abs(i)>2622) CHECK(a.lx>last);
        if (i==-32768 || i==32767) CHECK(std::fabs(a.lx)==1);
        CHECK(Direction(a,false,0,true)==std::max(0.f,-a.lx));
        CHECK(Direction(a,true,1,false)==std::max(0.f,a.ry));
        last=a.lx;
        a=Filter({v,v,v,v,0,0},options);
        CHECK(a.lx==a.ly && a.lx==a.rx && a.ry==a.rx);
        CHECK(std::hypot(a.lx,a.ly)<=1.000001);
    }
    for(int i=-2550;i<=2550;i+=7) for(int j=-2550;j<=2550;j+=7) {
        if (std::hypot(i,j)>2550) continue;
        auto x=static_cast<std::int16_t>(i),y=static_cast<std::int16_t>(j);
        auto a=Filter({x,y,y,x,655,-1},options);
        CHECK(!a.lx && !a.ly && !a.rx && !a.ry && !a.lt && !a.rt);
    }
    auto a=Filter({250,24000,24000,-250,0,0},options);
    CHECK(!a.lx && !a.ry && a.ly>0 && a.rx>0);
    options.leftStick=.12f;
    options.rightTrigger=.10f;
    a=Filter({3000,0,3000,0,2000,2000},options);
    CHECK(a.lx==0 && a.rx>0 && a.lt>0 && a.rt==0);
    std::puts("PASS signed stick sweep, radial rest, diagonals and independent overrides");
    float reference=0;
    for(int hz : {30,60,120,240}) {
        Envelope e{};
        for(int i=0;i<=hz;++i) {
            e.Update(i*1000/hz,1,1,1,.14f,true,1,.85f);
            CHECK(e.low>0 && e.high>0 && e.low<=.85f && e.high<=.85f);
        }
        for(int i=1;i<=hz/10;++i) e.Update(1000+i*1000/hz,0,0,0,0,false,0,.85f);
        e.Update(1100,0,0,0,0,false,0,.85f);
        if(reference) CHECK(std::fabs(reference-e.low)<.00001f);
        reference=e.low;
        CHECK(e.high<e.low && e.low<.13f);
        e.Update(1300,0,0,0,0,false,0,.85f);
        CHECK(!e.low && !e.high);
    }
    MotorRate rate{};
    CHECK(!rate.Due(1,0,0) && rate.Due(2,4000,100));
    CHECK(!rate.Due(10,8000,100) && rate.Due(14,8000,100));
    CHECK(!rate.Due(44,8100,100) && rate.Due(74,8100,100));
    CHECK(rate.Due(75,0,0) && rate.Due(76,1,2500));
    std::puts("PASS motor decay at 30/60/120/240 Hz, peak cap, keepalive and instant stop/restart");
}
