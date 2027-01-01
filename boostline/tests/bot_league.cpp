// Real-physics league: mirrored teams, seeds and vehicles, no renderer or altered physics.
// The baseline is compiled from the nominated git revision with renamed symbols.
#include "../src/bot.h"
#define Bot LegacyBot
#define BallPath LegacyBallPath
#define Move LegacyMove
#define Role LegacyRole
#define Flight LegacyFlight
#define Ruse LegacyRuse
#define FIRST LEGACY_FIRST
#define SECOND LEGACY_SECOND
#define THIRD LEGACY_THIRD
#define F_HIT LEGACY_F_HIT
#define F_BOOMER LEGACY_F_BOOMER
#define F_PINCH LEGACY_F_PINCH
#define F_WHEELS LEGACY_F_WHEELS
#define F_SAVE LEGACY_F_SAVE
#define R_NONE LEGACY_R_NONE
#define R_MISS LEGACY_R_MISS
#define R_BUMP LEGACY_R_BUMP
#define BOT_SKILLS LEGACY_BOT_SKILLS
#define predictBall legacyPredictBall
#define timeCars legacyTimeCars
#define sharePlans legacySharePlans
#include "legacy/bot.h"
#undef Bot
#undef BallPath
#undef Move
#undef Role
#undef Flight
#undef Ruse
#undef FIRST
#undef SECOND
#undef THIRD
#undef F_HIT
#undef F_BOOMER
#undef F_PINCH
#undef F_WHEELS
#undef F_SAVE
#undef R_NONE
#undef R_MISS
#undef R_BUMP
#undef BOT_SKILLS
#undef predictBall
#undef timeCars
#undef sharePlans
#include <cstdio>
#include <cstdlib>
#include <algorithm>

void testLeagueSeed(uint32_t seed);
struct Stats {
    int goals=0, touches=0, passes=0, assists=0, pinch=0, teamPinch=0, bumpers=0, setups=0, saves=0, resets=0, aerials=0;
    int samples=0, keeperSamples=0, crowdSamples=0, spacingSum=0;
};
#include "player_proxy.h"
static void match(int n, int seconds, int seed, int orientation, int a, int b, float aLevel, float bLevel, int mix) {
    // -1 means original policy. Nonnegative values are profiles in the new code.
    int policy[2] = {a,b}; float level[2] = {aLevel,bLevel};
    if (orientation) { std::swap(policy[0],policy[1]); std::swap(level[0],level[1]); }
    int carPolicy[MAX_CARS];float carLevel[MAX_CARS];bool anyNew=false,anyOld=false;
    for(int i=0;i<2*n;i++){
        int slot=i%n, team=i/n;
        carPolicy[i]=policy[team];carLevel[i]=level[team];
        if(mix && slot){
            // Same independent lineup on each side, swapped candidate/benchmark only.
            constexpr int peers[]={-1,12,19,22,51,30};
            carPolicy[i]=peers[(seed+slot)%6];
            carLevel[i]=1.8f+.55f*((seed+slot)%5);
            if(mix==2 && (slot==n-1 || (n>=4 && slot==2))) carPolicy[i]=-2;
        }
        anyNew|=carPolicy[i]>=0;anyOld|=carPolicy[i]==-1;
    }
    uint8_t bodies[MAX_CARS]{};
    uint32_t rng = uint32_t(seed)*7919u+17;
    for(int i=0;i<n;i++) {rng=rng*1664525u+1013904223u; bodies[i]=bodies[n+i]=(rng>>16)%NUM_BODIES;}
    testLeagueSeed(uint32_t(seed)*7919u+17);
    physics::newMatch(n,n,bodies,.5f,0);
    Bot bots[MAX_CARS]; LegacyBot old[MAX_CARS];
    auto reset=[&]{
        for(int i=0;i<2*n;i++) {
            bots[i]=Bot(); old[i]=LegacyBot();
            bots[i].rng=old[i].rng=uint32_t(seed)*101u+77u*(i%n+1);
            const int selected=std::max(carPolicy[i],0);
            bots[i].profile=uint8_t(selected>=32 && selected<96 ? selected%32 : selected);
            bots[i].learned=selected>=32&&selected<96?selected/32:0;
            if(selected>=96&&selected<192){
                bots[i].profile=selected>=160?(n==4?19:31):(n==4?31:19);
                bots[i].squadPlan=uint8_t((selected-96)%32);
                bots[i].learned=selected>=128&&selected<160?2:0;
            }
            if(selected>=200&&selected<712&&selected!=255){
                bots[i].profile=n==4?31:19;
                bots[i].squadPlan=uint8_t((selected-200)%256);
                bots[i].learned=selected>=456?2:0;
            }
            if(selected>=800&&selected<840) {
                bots[i].profile=n==4?31:19;
                bots[i].touchPlan=uint8_t((selected-800)%8);
                bots[i].squadPlan=selected>=808&&selected<816?240:selected>=816&&selected<824?50:0;
                if(selected>=824&&selected<832) bots[i].learned=2;
                if(selected>=832) { // heterogeneous teams, explicit profile slots
                    constexpr uint8_t pool[]={31,19,22,7,20};
                    bots[i].profile=pool[i%n];
                }
            }
            bots[i].human=mix&&carPolicy[i]<0;
            old[i].human=mix&&carPolicy[i]!=-1;
        }
    };
    reset();
    BallPath p; LegacyBallPath q;
    Snapshot s; TickEvents ev; CarInput in[MAX_CARS]{};
    float correction[2]{};
    Stats st[2]; int last=-1, previous=-1, lastTime=-99999, prevTime=-99999, called=-1, calledAt=-99999, calledBy=-1;
    bool setup=false;
    physics::read(s);
    for(int t=0;t<seconds*TICK_HZ;t++){
        if(t%4==0 || (ev.lastTouch>=0 && ev.ballHit>100)){
            if(anyNew) { predictBall(s,p); timeCars(s,p,std::max(level[0],level[1])); sharePlans(s,p,bots); }
            if(anyOld) { legacyPredictBall(s,q); legacyTimeCars(s,q,std::max(level[0],level[1])); legacySharePlans(s,q,old); }
            for(int i=0;i<2*n;i++) if(carPolicy[i]==-1) old[i].think(s,q,i,carLevel[i],old); else if(carPolicy[i]>=0) bots[i].think(s,p,i,carLevel[i],bots);
        }
        for(int i=0;i<2*n;i++) {
            if(carPolicy[i]==-1) {old[i].act(s,i); in[i]=old[i].out;}
            else if(carPolicy[i]>=0){bots[i].act(s,i); in[i]=bots[i].out;}
            else in[i]=playerProxy(s,i,t,seed);
        }
        bool threatened= (anyNew) && p.goal>=0 && p.goalTime<2;
        physics::tick(in,s,ev);
        // Team pinches may be emitted on a later tick, after the physical contact is over.
        if(ev.hit==HIT_TEAM && ev.lastTouch>=0) st[ev.lastTouch/n].teamPinch++;
        if(ev.pinch>=0) st[ev.pinch/n].pinch++;
        const V3 raw = s.ballVel;
        if(ev.lastTouch>=0 && ev.ballHit>60){
            int i=ev.lastTouch, team=i/n; Stats& z=st[team];
            if(last!=i || t-lastTime>15){
                z.touches++;
                if(last!=i){previous=last; prevTime=lastTime;}
                if(i==called && i!=calledBy && t-calledAt<4*TICK_HZ) z.passes++;
                called=carPolicy[i]==-1?old[i].pass:carPolicy[i]>=0?bots[i].pass:-1;
                calledAt=t; calledBy=i;
                setup=carPolicy[i]==-1?old[i].viaBumper:carPolicy[i]>=0&&bots[i].viaBumper;
                if(s.cars[i].pos.z>300 && !s.cars[i].onGround) z.aerials++;
            }
            last=i; lastTime=t;
            if(threatened && p.goal==team && s.ballVel.y*(team?-1:1)>300) z.saves++;
            if(carPolicy[i]==-1) old[i].finish(s,ev,carLevel[i]); else if(carPolicy[i]>=0) bots[i].finish(s,ev,carLevel[i]);
        } else if(ev.lastTouch>=0) {
            int i=ev.lastTouch, team=i/n;
            if(carPolicy[i]==-1) old[i].finish(s,ev,carLevel[i]); else if(carPolicy[i]>=0) bots[i].finish(s,ev,carLevel[i]);
        }
        if (ev.lastTouch >= 0 && len(raw) > 0)
            correction[ev.lastTouch/n] += atan2f(len(cross(raw,s.ballVel)), dot(raw,s.ballVel)) * 180 / 3.14159265f;
        if(ev.bumper>=0 && last>=0){st[last/n].bumpers++; if(setup){st[last/n].setups++;setup=false;}}
        for(int i=0;i<2*n;i++) if(ev.reset>>i&1){st[i/n].resets++; if(carPolicy[i]==-1)old[i].fresh(s,i);else if(carPolicy[i]>=0)bots[i].fresh(s,i);}
        if(t%30==0 && n>=3) for(int team=0;team<2;team++){
            Stats& z=st[team];int keeper=-1,inside=0,fieldCount=0;float nearestSum=0;
            for(int i=0;i<2*n;i++)if(i/n==team&&!s.cars[i].demoed){
                inside+=arcade::inBox(team,s.cars[i].pos,0);
                if(s.cars[i].keeper)keeper=i;
            }
            for(int i=0;i<2*n;i++)if(i/n==team&&i!=keeper&&!s.cars[i].demoed){
                float near=1e9f;for(int j=0;j<2*n;j++)if(j/n==team&&j!=i&&j!=keeper&&!s.cars[j].demoed)
                    near=fminf(near,len(flat(s.cars[i].pos-s.cars[j].pos)));
                if(near<1e8f){nearestSum+=near;fieldCount++;}
            }
            z.samples++;z.keeperSamples+=keeper>=0;
            z.crowdSamples+=keeper>=0&&inside>=2&&!arcade::inBox(team,s.ballPos,0);
            z.spacingSum+=fieldCount?int(nearestSum/fieldCount):0;
        }
        if(ev.goalFor>=0){
            int team=ev.goalFor; st[team].goals++;
            if(last>=0 && last/n==team && previous>=0 && previous/n==team && previous!=last && t-prevTime<5*TICK_HZ) st[team].assists++;
            physics::kickoff(); physics::read(s); reset(); p=BallPath();q=LegacyBallPath(); ev=TickEvents();
            last=previous=called=calledBy=-1; lastTime=prevTime=calledAt=-99999;setup=false;
        }
    }
    auto out=[](const Stats& z){printf(",%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d",z.goals,z.touches,z.passes,z.assists,z.pinch,z.teamPinch,z.bumpers,z.setups,z.saves,z.resets,z.aerials);};
    printf("%d,%d,%d,%d,%d",n,seed,orientation,a,b);out(st[orientation]);out(st[1-orientation]);
    for(int k:{orientation,1-orientation})printf(",%d,%d,%d,%d",st[k].samples,st[k].keeperSamples,st[k].crowdSamples,st[k].spacingSum);
    if (getenv("BOT_ASSIST_STATS")) printf(",%d,%d",int(correction[orientation]*100),int(correction[1-orientation]*100));
    puts("");fflush(stdout);
}
int main(int argc,char**argv){
    if(argc!=9&&argc!=10){fprintf(stderr,"usage: bot_league size seconds first_seed pairs profile_a profile_b level_a level_b [mix 0/1/2]\n");return 2;}
    int n=atoi(argv[1]), seconds=atoi(argv[2]), seed=atoi(argv[3]), pairs=atoi(argv[4]), a=atoi(argv[5]), b=atoi(argv[6]);
    if(n<1||n>5||seconds<1||pairs<1)return 2;
    physics::init();
    for(int m=0;m<pairs;m++) for(int side=0;side<2;side++) match(n,seconds,seed+m,side,a,b,atof(argv[7]),atof(argv[8]),argc>9?atoi(argv[9]):0);
}
