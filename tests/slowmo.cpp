// Exercise the real shared slow-motion lifecycle with native time/camera boundaries replaced.
#include "include/vise_natives.hpp"
#include <cmath>
#include <cstdio>
#include <cstdint>
constexpr int VISE_LOG_INFO=0;
template<class... A> void logf(int,const char*,A...) {}
struct Handle { bool valid() const { return true; } };
struct Invoker { template<class T,class... A> T call(uint64_t,A...) { return T{}; } } g_inv;
namespace vise::game {
struct Player { static Player local(Invoker&) { return {}; } Handle ped_handle() { return {}; } };
}
struct Config { bool log=false; float slowmo_cooldown=2,slowmo_speed=.15f,slowmo_recover=.25f; } g_cfg;
double g_time=0;
namespace fine_time { bool enabled=false; void set(bool on) { enabled=on; } }
namespace slowmo {
bool active=false,riding=false;
double started=0,next_allowed=0,last_shot=-100,frozen_for=0;
float hold=0,last_set=1,scale=1;
constexpr float kFreezeScale=.01f;
int scale_writes=0;
bool read_scale(float& out) { out=scale; return true; }
void set_scale(float value) { scale=last_set=value; ++scale_writes; }
void release_cam() {}
void move_cam() {}
#include "slowmo_under_test.hpp"
}
int main()
{
    using namespace slowmo;
    int failures=0;
    auto check=[&](bool ok,const char* label) { std::printf("%s: %s\n",ok?"PASS":"FAIL",label); if(!ok) ++failures; };
    auto reset=[] { active=riding=false; g_cfg={}; g_time=0; scale=last_set=1; next_allowed=0; scale_writes=0; };
    auto start=[] { active=true; hold=1.5f; set_scale(g_cfg.slowmo_speed); };
    reset(); start(); g_time=.5; tick();
    check(active && scale==g_cfg.slowmo_speed && fine_time::enabled,"the slowdown holds and enables smooth physics steps");
    g_time=1.625; tick(); check(scale>g_cfg.slowmo_speed && scale<1,"the slowdown eases back to normal speed");
    g_time=2; tick(); check(!active && scale==1,"the slowdown finishes and restores its own time");
    reset(); start(); scale=.4f; tick(); check(!active && scale==.4f,"another system taking control keeps its time scale");
    reset(); start(); stop(); check(!active && scale==1 && !fine_time::enabled,"unloading releases the slowdown and smooth steps");
    reset(); start(); scale=.4f; stop(); check(!active && scale==.4f,"unloading leaves another system's time scale alone");
    return failures?1:0;
}
