// Smoke-test original effects and engine synthesis at both supported sample rates.
#ifdef BOOSTLINE
#include "../../boostline/src/audio.h"
#include "../../boostline/src/render.h"
#else
#include "../../driftline/src/audio.h"
#include "../../driftline/src/render.h"
#endif
#include "../menu_grid.h"
#include <cassert>
#include <cstdio>
#include <cmath>
int main(){
    using lineup_menu::next;
    assert(next(0,7,1,0,false)==1);
    assert(next(1,7,0,1,false)==3);
    assert(next(5,7,0,1,false)==5);
    assert(next(6,7,0,-1,false)==4);
    assert(next(3,7,1,0,false)==3);
#ifdef BOOSTLINE
    audio::volumes({.8f,.7f,1,0,.7f});audio::playMusic(false);
#else
    audio::volumes({.8f,.7f,1,0});
#endif
    for(int rate:{24000,48000}){
        float peak=0;audio::play(SFX_MOVE);audio::play(SFX_HIT);
#ifdef BOOSTLINE
        audio::engine(.7f,.8f,true,true);audio::scene(1,.8f,0);audio::play(SFX_CHEER);
#else
        audio::Engine e;e.speed=.7f;e.throttle=.8f;e.boost=1;e.drift=.6f;e.active=true;audio::engine(e);
        audio::Score s;s.racing=1;s.heat=.8f;audio::score(s);
#endif
        float buf[127];
        for(int k=0;k<rate/127;k++){audio::render(buf,127,rate);for(float f:buf){assert(std::isfinite(f));assert(std::fabs(f)<=1.0f);peak=std::max(peak,std::fabs(f));}}
        assert(peak>.025f);std::printf("%d Hz FX, engine and crowd peak %.3f\n",rate,peak);
    }
}
