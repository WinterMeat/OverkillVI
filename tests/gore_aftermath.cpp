#include <string>
// Replay the exported bite call through the real aftermath code; replace only game boundaries.
#define VISE_CALL
#include "include/vise_natives.hpp"
#include "cut_push.hpp"
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <tuple>
#include <type_traits>
#include <vector>
#include "gore_abi_under_test.hpp"
namespace vise {
struct NativeHandle { uint64_t lo=0,hi=0; bool valid() const { return lo!=0; } };
struct Vec3 { float x=0,y=0,z=0; };
namespace game { struct Player { template<class T> static Player local(T&) { return {}; } NativeHandle ped_handle() { return {99}; } }; struct Protagonist { static constexpr uint32_t kPersCharLucia=0xD058819Fu; }; }
}
constexpr int VISE_LOG_INFO=0,VISE_LOG_WARN=1;
template<class... A> void logf(int,const char*,A...) {}
struct Config { bool enabled=true,dying=true,fatal_cuts=true,log=false,blood_pools=false; int dying_level=5; float your_bleed=0,bleed_seconds=15,survive_small=100,survive_large=0; } g_cfg;
bool protagonist(const vise::NativeHandle& h) { return h.lo==99; }
double g_time=1;
struct Rng { float next() { return .5f; } } g_rng;
struct Fake { bool up=false,stubborn=false; float lie=0,heading=0,clip=180; int turns=0; int health=100,injured=0,ragdolls=0,submits=0,result=1; bool frozen=false,halted=false,exists=true,dying=false,protected_ped=false,limp=false,loaded=true,plays=true,playing=false,car=false,water=false; int started=0,stopped=0,screams=0; uint64_t screamer=0; int kind=-1; float pain=0; double last_scream=-1,closest=1e9,ends=0; int full=0,over=0,hushed=0,deaf=0; uint32_t bone=1; bool lucia=false; float speed=0; int fire=0,yelps=0; bool fire_ok=true,fire_on=false; std::string cries; } fake;
namespace fire_voice { bool allow(bool on) { return fake.fire_on=on&&fake.fire_ok; } }
struct Invoker {
 template<class T,class... A> T call(uint64_t hash,A...) {
  using namespace vise::natives;
  if constexpr(std::is_same_v<T,vise::Vec3>) { if(hash==ENTITY::GET_ENTITY_VELOCITY) return {fake.speed,0,0}; return {}; }
  else if constexpr(std::is_same_v<T,uint32_t>) return hash==PLAYER::_GET_PLAYER_CHARACTER_HASH && fake.lucia ? 0xD058819Fu : 0x072B3FF4u;
  else if constexpr(std::is_same_v<T,bool>) {
   if(hash==ENTITY::DOES_ENTITY_EXIST) return fake.exists;
   if(hash==PED::IS_PED_DEAD_OR_DYING) return fake.dying || fake.health<=0;
   if(hash==PED::IS_PED_RAGDOLL) return fake.limp;
   if(hash==STREAMING::HAS_ANIM_DICT_LOADED) return fake.loaded;
   if(hash==ENTITY::IS_ENTITY_PLAYING_ANIM) return fake.playing;
   if(hash==PED::IS_PED_IN_ANY_VEHICLE) return fake.car;
   if(hash==ENTITY::IS_ENTITY_IN_WATER) return fake.water;
   if(hash==PED::_REQUEST_RAGDOLL_FOR_PED) { ++fake.ragdolls; if(!fake.stubborn) fake.up=false; return true; }
   return hash==PED::IS_PED_HUMAN;
  } else if constexpr(std::is_same_v<T,float>) return hash==ENTITY::GET_ENTITY_HEADING ? fake.heading : hash==ENTITY::GET_ENTITY_ANIM_CURRENT_TIME ? (fake.frozen ? .3f : float(std::fmod(g_time/2.5,1.))) : T{};
  else if constexpr(std::is_same_v<T,int32_t>) return hash==MISC::GET_GAME_TIMER ? int32_t((fake.halted?1:g_time)*1000) : hash==ENTITY::GET_ENTITY_MAX_HEALTH ? 100 : fake.health;
  else return T{};
 }
 template<class... A> void invoke_void(uint64_t hash,A... a) {
  if(hash==vise::natives::TASK::PLAY_ENTITY_SCRIPTED_ANIM) { ++fake.started; fake.playing=fake.plays; }
  if constexpr(sizeof...(A)==2) if(hash==vise::natives::ENTITY::SET_ENTITY_HEADING) [&](auto,auto to) { if constexpr(std::is_same_v<decltype(to),float>) { fake.heading=to; ++fake.turns; } }(a...);
  if(hash==vise::natives::TASK::STOP_ANIM_TASK) { ++fake.stopped; fake.playing=false; }
  if constexpr(sizeof...(A)==4) if(hash==vise::natives::AUDIO::PLAY_PAIN) [&](auto h,auto k,auto p,auto) { if constexpr(std::is_same_v<decltype(h),vise::NativeHandle>) { ++fake.screams; fake.screamer=h.lo; fake.kind=int(k); fake.pain=float(p); if(fake.last_scream>=0) fake.closest=(std::min)(fake.closest,g_time-fake.last_scream); fake.last_scream=g_time; if(g_time<fake.ends) ++fake.over; fake.ends=g_time+(k==1?(fake.lucia?4.265:10.118):p>0?(fake.lucia?2.773:3.863):(fake.lucia?.44:.825)); fake.full+=p>0; fake.fire+=k==1; fake.cries+=k==1?'F':p>0?'S':'y'; if(k==1&&!fake.fire_on) ++fake.over; } }(a...);
  if(hash==vise::natives::AUDIO::STOP_CURRENT_PLAYING_AMBIENT_SPEECH) ++fake.hushed;
  if(hash==0xA7167B7E74C34F7Eull) { ++fake.injured; fake.dying=true; }
  if constexpr(sizeof...(A)>=2) {
   auto args=std::tuple<A...>(a...);
   if constexpr(std::is_same_v<std::tuple_element_t<1,decltype(args)>,int32_t>)
    if(hash==vise::natives::ENTITY::SET_ENTITY_HEALTH && --fake.deaf<0) fake.health=std::get<1>(args);
  }
 }
} g_inv;
namespace game {
constexpr uint32_t invalid_ped=0x1ffff;
enum { Head=0,LHand=3,LForearm=4,LUpperArm=5,RHand=6,RForearm=7,RUpperArm=8,LFoot=9,LCalf=10,LThigh=11,RFoot=12,RCalf=13,RThigh=14 };
constexpr uint64_t burst_mask=(1ull<<Head)|(1ull<<LUpperArm)|(1ull<<RUpperArm)|(1ull<<LThigh)|(1ull<<RThigh);
bool available=true;
struct Pool { uintptr_t storage=4096; uint32_t stride=1,capacity=2; };
bool read_pool(Pool&) { return true; }
bool pool_id(Pool&,uint32_t i,uint32_t& id) { id=i+1; return true; }
bool to_handle(void* p,vise::NativeHandle& out) { out={reinterpret_cast<uintptr_t>(p)-4095}; return true; }
int submit(uint32_t,uint32_t,uint64_t,const cut_push::Push&) { ++fake.submits; return fake.result; }
}
struct Tracked { uint32_t id=0; int health=0,max_health=0; uint64_t cut=0; double hold_until=0,dead_at=0; vise::NativeHandle self{}; };
std::vector<Tracked> g_peds;
int g_bursts=0;
struct BonePart { uint32_t bone; int limb; const char* name; };
constexpr BonePart kBones[]={{1,game::LHand,"hand"},{2,game::LForearm,"forearm"},{3,-1,"torso"},{4,game::Head,"head"}};
constexpr uint32_t joaat32(const char* s) { uint32_t h=0; for(;*s;++s) { h+=uint32_t(*s>='A'&&*s<='Z'?*s+32:*s); h+=h<<10; h^=h>>6; } h+=h<<3; h^=h>>11; return h+(h<<15); }
double g_over=0; float g_pose=0; bool g_slow=false; // slow: the pose goes from the fall to the clip over a second, seen from where you face
int g_late=0; float g_past[3]={}; float shown() { return g_late?g_past[g_late-1]:fake.heading; } // the bones may be frames older than the heading
float lying() { if(fake.limp) { g_over=g_time; g_pose=fake.lie-fake.heading; return fake.lie; } if(!g_slow) return shown()+fake.clip; const float t=(std::min)(1.f,float(g_time-g_over)); return shown()+g_pose+t*std::remainder(fake.clip-g_pose,360.f); } // limp: as you fell; else as the clip lies for where you face
bool bone_position(vise::NativeHandle h,uint32_t bone,vise::Vec3& p) {
 if(h.lo==99) { const float a=lying()/57.29578f, r=bone==joaat32("SKEL_Head")?.6f:0; p={5+r*std::cos(a),5+r*std::sin(a),fake.up?.9f:0.f}; return true; }
 p={bone==fake.bone?0.f:20.f,0,bone!=joaat32("SKEL_Pelvis")?0.f:fake.up?.9f:.2f}; return true; }
bool spared(vise::NativeHandle) { return fake.protected_ped; }
void owned_forget(const vise::NativeHandle&) {} // mission characters: none here
void spill(vise::NativeHandle,vise::Vec3,bool,int) {}
#include "gore_aftermath_under_test.hpp"
int main()
{
 int failures=0;
 auto check=[&](bool ok,const char* name) { std::printf("%s: %s\n",ok?"PASS":"FAIL",name); if(!ok) ++failures; };
 auto reset=[] { fake={}; g_cfg={}; g_time=1; g_peds.clear(); g_falls.clear(); g_bleeders.clear(); };
 const OverkillHandle victim{1,0},attacker{2,0}; const OverkillVec3 at{};
 auto bite=[&](uint32_t flags=0) { return g_gore_table.bite(&victim,&attacker,&at,.05f,flags); };
 reset(); check(bite()==(1ll<<game::LHand) && fake.injured==1 && g_bleeders.size()==1 && g_bleeders[0].survive,
                "API hand loss applies the shared injured survivor policy with flags zero");
 g_time+=.1; bleed_tick();
 check(g_bleeders.size()==1,"an alive API survivor is not discarded for being in the requested dying state");
 g_time+=1.1; bleed_tick(); check(fake.injured>=2,"API aftermath reasserts the injured state after cut processing");
 reset(); bite(); fake.dying=false; const int initial=fake.injured; g_time+=.1; bleed_tick();
 check(fake.dying && fake.injured>initial,"an injury cleared by queued cut processing is restored on the next eligible tick");
 reset(); fake.bone=2; bite(); check(g_bleeders.size()==1 && !g_bleeders[0].survive,"larger API limb losses use SurviveLimb");
 g_time+=16; bleed_tick(); check(fake.health==0,"non-surviving API limb losses finish their configured bleed-out");
 reset(); g_cfg.survive_small=0; bite(); check(!g_bleeders[0].survive,"zero hand-foot survival selects bleed-out");
 reset(); g_cfg.survive_large=100; fake.bone=2; bite(); check(g_bleeders[0].survive,"100 percent larger-limb survival selects living injured state");
 reset(); bite(); fake.bone=2; bite();
 check(g_bleeders.size()==1 && !g_bleeders[0].survive,"a fatal larger-limb loss overrides a previous surviving hand loss");
 reset(); g_cfg.dying=false; bite(); check(fake.ragdolls==1 && fake.injured==0,"injured-state setting off keeps the existing limp aftermath");
 reset(); g_cfg.fatal_cuts=false; bite(); check(g_bleeders.empty() && fake.injured==0,"disabled fatal aftermath retains the existing no-health-change policy");
 reset(); fake.bone=3; bite(OVERKILL_BITE_KILL); check(g_falls.back().kill,"explicit torso kill preserves delayed fatal processing");
 reset(); fake.result=0; check(bite()==0 && g_bleeders.empty(),"a rejected gore request creates no aftermath");
 reset(); fake.protected_ped=true; check(bite()==0 && fake.submits==0,"protected characters remain refused by the API");
 reset(); bite(); const int count=fake.injured; check(bite()==0 && fake.injured==count,"repeat contact with an already removed piece does not reroll survival");
 reset(); for(int i=0;i<32;++i) { Bleeder b{}; b.ped={uint64_t(i+10)}; b.survive=false; g_bleeders.push_back(b); }
 bite(); check(fake.injured==1,"a full bleed tracker still applies the initial survivor injured state");
 reset(); bite(); fake.health=0; g_time+=.1; bleed_tick(); check(g_bleeders.empty() && fake.health==0,"an actual death ends survivor tracking without resurrection");
 reset(); fake.bone=1; bite(); fake.bone=4; bite(); g_time+=.1; aftermath_tick();
 check(fake.health==0,"a survivor already down in the dying state still dies when the head comes off");
#ifndef OLD_CODE
 reset(); bite(); fake.health=70; wounded({1,0},70); bleed_tick(); check(fake.health==70,"a hit on a survivor is not healed away");
 fake.health=30; wounded({1,0},30); bleed_tick(); check(fake.health==30,"further hits on a survivor add up");
 fake.health=10; bleed_tick(); check(fake.health==30,"the game's own injured drain still does not kill a survivor");
#endif
 // nobody bleeding gets back up
 { auto tick=[&](double sec) { for(double e=g_time+sec;g_time<e;) { g_time+=.05; bleed_tick(); } };
 reset(); start_bleeding({1,0},"lost a leg"); tick(3); check(!fake.ragdolls,"someone down and crawling is left to it");
 fake.up=true; tick(.3); check(fake.ragdolls==1 && !fake.up,"getting up, they go down again at once"); tick(2); check(fake.ragdolls==1,"once"); fake.up=true; tick(.6); check(fake.ragdolls==2,"every time"); tick(13); check(fake.health==0,"and bleed out");
 reset(); start_bleeding({1,0},"lost a hand",true); fake.up=true; tick(1); check(fake.ragdolls==1,"those who live on stay down as well");
 reset(); start_bleeding({1,0},"lost a leg"); fake.up=fake.limp=true; tick(1); check(!fake.ragdolls,"not while already limp"); fake.limp=false; fake.car=true; tick(1); check(!fake.ragdolls,"nor in a car");
 reset(); g_cfg.survive_large=100; queue_aftermath({1,0},1ull<<11,false,true); check(g_bleeders.size()==1 && !g_bleeders[0].survive,"a whole leg is always fatal");
 reset(); g_cfg.survive_large=100; queue_aftermath({1,0},1ull<<10,false,true); check(g_bleeders[0].survive,"a lower leg goes by the setting"); }
 { // your own bleed-out time
 auto lasts=[&](uint64_t who) { reset(); g_cfg.bleed_seconds=20; g_cfg.your_bleed=who==98 ? 0.f : 5.f; const uint64_t ped=who==98 ? 99 : who; start_bleeding({ped,0},"lost a leg"); const double from=g_time; while(!g_bleeders.empty() && g_time-from<60) { g_time+=.05; bleed_tick(); } return g_time-from; };
 const double you=lasts(99),them=lasts(1),unset=lasts(98);
 check(you>4.9 && you<5.2,"you bleed out in the time set for you"); check(them>19.9 && them<20.2,"everyone else in theirs"); check(unset>19.9 && unset<20.2,"and so do you when yours is not set"); }
 // you: limp and screaming for as long as you bleed, nothing played on you and never turned
 auto pass=[&](double sec) { for(double e=g_time+sec;g_time<e;) { g_time+=.05; bleed_tick(); } };
 reset(); start_bleeding({99,0},"lost a foot"); pass(.1); check(fake.ragdolls==1,"you fall limp at once"); fake.limp=true;
 pass(4); check(fake.ragdolls>=2 && fake.ragdolls<=3,"asked for again well before the limp fall runs out");
 pass(7); check(fake.screams>=2 && fake.screams<=4 && fake.full>=2 && fake.screamer==99 && fake.cries.substr(0,2)=="FF" && fake.fire_on,"screaming every few seconds, as the character you play");
 { const int cries0=fake.screams; pass(5); const int cries=fake.screams; pass(5); check(cries>=cries0 && fake.health==0 && fake.screams==cries && fake.hushed==1 && !fake.fire_on,"you bleed out, and it stops with you"); }
 reset(); g_cfg.bleed_seconds=600; fake.heading=77; start_bleeding({99,0},"lost a leg"); { bool stood=false; for(int i=0;i<200;++i) { fake.limp=i%7!=0; if(!fake.limp) fake.up=true; pass(.6); stood|=fake.up; } check(!stood,"whenever the fall ends you go down again"); }
 check(!fake.started && !fake.turns && fake.heading==77,"and nothing is played on you or turns you");
 reset(); g_cfg.bleed_seconds=600; start_bleeding({99,0},"lost a foot"); for(int i=0;i<30;++i) { pass(9); start_bleeding({99,0},"lost a hand"); }
 check(fake.screams>=20 && fake.fire==fake.screams && fake.closest>10.118 && !fake.over,"no scream starts before the longest one has ended, not even when you lose another limb");
 auto lose=[&](uint64_t limbs) { queue_aftermath({99,0},limbs,false,true,true); };
 auto share=[&](uint64_t limbs) { reset(); g_cfg.bleed_seconds=600; lose(limbs); pass(200); return fake.over ? -1.f : float(fake.full)/fake.screams; };
 const float hand=share(1ull<<game::RHand),shin=share(1ull<<game::LCalf),arm=share(1ull<<game::LUpperArm);
 auto order=[&](uint64_t limbs,bool lucia) { reset(); fake.lucia=lucia; g_cfg.bleed_seconds=600; lose(limbs); pass(120); return fake.over ? "over" : fake.cries.substr(0,6); };
 for(bool lucia : {false,true}) {
  check(order(1ull<<game::RHand,lucia)=="FSyFSy" && order(1ull<<game::LCalf,lucia)=="FSFSFS" && order(1ull<<game::LUpperArm,lucia)=="FFSFFS","the worse the loss the more of the worst screams, mixed, none over another");
  check(order((1ull<<game::LUpperArm)|(1ull<<game::RHand),lucia)=="FFFFFF","an arm and a hand: nothing but the worst");
 }
 reset(); fake.fire_ok=false; g_cfg.bleed_seconds=600; lose(1ull<<game::LHand); pass(60); check(!fake.fire && fake.cries.substr(0,6)=="SSySSy" && !fake.over,"where the fire screams cannot be had: the plain ones");
 reset(); g_cfg.bleed_seconds=600; lose(1ull<<game::LHand); pass(12); lose(1ull<<game::LFoot); lose(1ull<<game::RFoot); lose(1ull<<game::RHand); pass(60); check(fake.cries.substr(0,6)=="FSFFFF" && !fake.over,"both hands and feet: the worst screams from then on, after the one before has ended");
 reset(); lose(1ull<<game::LFoot); pass(.1); check(fake.screams==1 && fake.full==1,"the first cry is a full scream, whatever you lost");
 { auto count=[&](bool lucia) { reset(); fake.lucia=lucia; g_cfg.bleed_seconds=600; lose(1ull<<game::LFoot); pass(100); return fake.over ? -1 : fake.screams; }; const int jason=count(false),her=count(true); check(jason>12 && her>jason*5/4,"Lucia's clips are shorter: she screams more often, still never over herself"); }
 check(share((1ull<<game::LHand)|(1ull<<game::LForearm))==shin,"a forearm with its hand counts as one loss");
 reset(); g_cfg.bleed_seconds=600; for(int l : {game::LHand,game::RHand,game::LFoot}) { lose(1ull<<l); pass(.4); } fake.full=fake.screams=0; pass(100);
 check(fake.full==fake.screams && fake.screams>10 && !fake.over,"three small losses add up to the worst, without cutting a cry off");
 // your head: dead at once, always
 auto beheaded=[&](double sec) { for(double e=g_time+sec;g_time<e;) { g_time+=.02; aftermath_tick(); bleed_tick(); } };
 reset(); lose(1); beheaded(.1); check(fake.health==0 && !fake.screams && g_bleeders.empty() && fake.hushed==1,"your head comes off: dead within a tenth of a second, without a sound");
 reset(); lose((1ull<<game::LHand)|1); beheaded(.1); check(fake.health==0 && !fake.screams && g_bleeders.empty(),"the same when a hand goes with it");
 reset(); g_cfg.fatal_cuts=false; lose(1); beheaded(.1); check(fake.health==0,"with FatalCuts off as well");
 reset(); queue_aftermath({99,0},1,false,false,true); beheaded(.1); check(fake.health==0,"and when you already counted as down");
 reset(); lose(1ull<<game::LHand); pass(1); { const int cries=fake.screams; lose(1); beheaded(.1); check(fake.health==0 && fake.screams==cries && fake.hushed==1,"while bleeding out: dead, and no more cries"); }
 reset(); fake.deaf=5; lose(1); beheaded(.3); check(fake.health==0,"asked again if the game ignores it");
 fake.health=100; beheaded(1); check(fake.health==100,"but never again once you are back on your feet");
 reset(); g_cfg.fatal_cuts=false; queue_aftermath({5,0},1,false,true); beheaded(.2); check(fake.health==100 && !fake.hushed,"everyone else still goes by FatalCuts");
 reset(); fake.water=true; start_bleeding({99,0},"lost a hand"); pass(5); check(fake.ragdolls>=2,"in water you are limp as well");
 reset(); fake.car=true; start_bleeding({99,0},"lost a hand"); pass(5); check(!fake.started && !fake.ragdolls && fake.screams>0,"in a car you only scream");
 reset(); g_cfg.dying=false; start_bleeding({99,0},"lost a foot"); pass(5); check(!fake.started && fake.ragdolls>=2 && fake.screams>0,"writhing switched off: limp");
 reset(); start_bleeding({5,0},"lost a foot"); for(int i=0;i<50;++i) { g_time+=.1; bleed_tick(); } check(fake.ragdolls==0 && !fake.started && fake.screams>0 && fake.screamer==5 && !fake.over,"everyone else crawls as before, and screams in their own voice, never over themselves");
 reset(); g_cfg.bleed_seconds=600; start_bleeding({5,0},"lost a hand",true); pass(19); { const int cries=fake.screams; pass(30); check(cries>2 && fake.screams<=cries+1,"someone who lives on goes quiet after a while"); }
 reset(); start_bleeding({5,0},"lost a hand"); pass(1); { const int cries=fake.screams; queue_aftermath({5,0},1,false,true); beheaded(.2); check(fake.health==0 && fake.screams==cries && fake.hushed==1,"and nobody screams without a head"); }
 check(g_gore_table.version>=2,"callers can detect the repaired default aftermath contract");
 return failures?1:0;
}
