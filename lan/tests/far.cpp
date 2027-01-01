#include <atomic>
#include <memory>
#include <string>
#include <deque>
#include <mutex>
#include <vector>
#include <cmath>
#include <cstring>
#define private public
#include "../lan.h"
#undef private
#include <chrono>
#include <cstdio>
#include <thread>
#include <unistd.h>
#include "../third_party/libjuice/include/juice/juice.h"
using namespace lan;
static int64_t ns() { return 1000000000000+std::chrono::steady_clock::now().time_since_epoch().count(); }
int main(int c, char** v) {
    strcpy(service, "http://198.18.1.1:8787"); strcpy(stunHost,"198.18.1.1"); stunPort=3479;
    static Session s; s.setup('B',1); s.locals=1; static int got=0; s.packet=[](void*,int,Wire&){got++;};
    const bool host=!strcmp(v[1],"host"); auto t0=ns(); int st=0;
    if (host) { unlink("/tmp/code"); s.host(); s.sync(); s.openFar(); } else s.look();
    while (ns()-t0 < 40000000000) {
        s.update(ns(),false);
        if (host && !st && s.far.state==Far::OPEN) { FILE* f=fopen("/tmp/code.t","w"); fputs(s.far.code,f); fclose(f); rename("/tmp/code.t","/tmp/code"); st=1; }
        if (!host && !st) { char k[9]=""; if (FILE* f=fopen("/tmp/code","r")) { fgets(k,9,f); fclose(f); s.joinFar(k); st=1; t0=ns(); } }
        if (!host && s.far.state==Far::FAILED) { printf("guest: FAILED, trouble %d after %.1f s\n", s.far.trouble,(ns()-t0)/1e9); return 1; }
        if (!host && st==1 && s.role==GUEST) { printf("guest: in after %.1f s, %s\n",(ns()-t0)/1e9, s.far.relayed(1)?"relayed":"direct"); st=2; t0=ns(); }
        if (host && st==1 && s.guests()) { printf("host: somebody is in, %s\n", s.far.relayed(1)?"relayed":"direct"); st=2; t0=ns(); }
        if (st==2) { Wire w=s.body(); uint32_t x=1; for(int i=0;i<150;i++) w(x); s.ship(w,host?1:0); if (ns()-t0>3000000000) { printf("%s: %d packets came, at last %s\n",v[1],got,s.far.relayed(1)?"relayed":"direct"); {char a[300]="",b[300]=""; juice_get_selected_candidates((juice_agent_t*)s.far.link[1].agent,a,300,b,300); printf("%s local %s | remote %s\n",v[1],a,b);} s.leave(); usleep(300000); return 0; } }
        std::this_thread::sleep_for(std::chrono::milliseconds(8));
    }
    printf("%s: nothing\n", v[1]); return 1;
}
