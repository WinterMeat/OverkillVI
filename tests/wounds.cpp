// Runs the real wound code against a fake ped.
#include "include/vise_natives.hpp"
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <type_traits>
#include <vector>
namespace vise {
struct NativeHandle { uint64_t lo=0,hi=0; bool valid() const { return lo||hi; } };
struct Vec3 { float x=0,y=0,z=0; };
namespace game {
constexpr uint32_t joaat32(const char* s) { uint32_t h=0; for(;*s;++s){ h+=uint32_t(*s>='A'&&*s<='Z'?*s+32:*s); h+=h<<10; h^=h>>6; } h+=h<<3; h^=h>>11; return h+(h<<15); }
struct Player { template<class T> static Player local(T&) { return {}; } NativeHandle ped_handle() { return {99}; } };
struct Protagonist { template<class T> Protagonist(T&) {} NativeHandle get_partner_ped() { return {98}; } };
enum class ExplosionTag { DontCare };
struct Fire { template<class T> Fire(T&) {} bool is_explosion_in_sphere(ExplosionTag,Vec3,float); };
}
}
namespace overkill {
constexpr int VISE_LOG_INFO=0;
template<class... A> void logf(int,const char*,A...) {}
struct { bool enabled=true,log=false,wounds=true; int player_gore=0; float explosion_radius=8; } g_cfg;
double g_time=100;
struct { float v=.1f; float next() { return v; } } g_rng;
struct Fake { std::vector<uint32_t> off; uint64_t thing=0; uint32_t linked=0,scene=0; bool swims=false,wades=false; float deep=0,wet=0,dirt=0,rain=0; int health=100,most=100; bool bloody=false; bool human=true,ped=false,car=false,object=false,blast=false,loading=false,story=false; uint64_t who=5; uint32_t id=1; int part=-1; int cleared=0,cleaned=0; std::vector<uint32_t> packs; float delay=-1,strength=-1; } fake;
struct Invoker {
 template<class T,class... A> T call(uint64_t n,A...) {
  using namespace vise::natives;
  if constexpr(std::is_same_v<T,bool>) return n==PED::IS_PED_HUMAN?fake.human:n==ENTITY::HAS_ENTITY_BEEN_DAMAGED_BY_ANY_PED?fake.ped:n==ENTITY::HAS_ENTITY_BEEN_DAMAGED_BY_ANY_VEHICLE?fake.car:
      n==ENTITY::HAS_ENTITY_BEEN_DAMAGED_BY_ANY_OBJECT?fake.object:n==DLC::GET_IS_LOADING_SCREEN_ACTIVE?fake.loading:n==PED::_IS_BLOODY?fake.bloody:n==PED::IS_PED_SWIMMING?fake.swims:n==PED::IS_PED_USING_ANY_SCENARIO?fake.scene!=0:n==ENTITY::IS_ENTITY_IN_WATER?fake.wades:false;
  else if constexpr(std::is_same_v<T,uint32_t>) return n==ENTITY::_GET_LINKED_INTERACTION_HASH_OF_ENTITY?fake.linked:n==TASK::_GET_SCENARIO_TYPE_OF_POINT_PED_IS_USING?fake.scene:7u;
  else if constexpr(std::is_same_v<T,vise::NativeHandle>) return n==PED::_GET_ENTITY_PED_IS_INTERACTING_WITH?vise::NativeHandle{fake.thing}:vise::NativeHandle{};
  else if constexpr(std::is_same_v<T,int32_t>) return n==ENTITY::GET_ENTITY_MAX_HEALTH?fake.most:fake.health;
  else if constexpr(std::is_same_v<T,float>) return n==ENTITY::GET_ENTITY_SUBMERGED_LEVEL?fake.deep:n==PED::_GET_PED_WETNESS_AMOUNT?fake.wet:n==PED::_GET_PED_DIRT_LEVEL?fake.dirt:n==MISC::GET_RAIN_LEVEL?fake.rain:0.f;
  else return T{};
 }
 template<class... A> void invoke_void(uint64_t n,A... a) {
  if(n==vise::natives::ENTITY::CLEAR_ENTITY_LAST_DAMAGE_ENTITY) { ++fake.cleared; fake.ped=fake.car=fake.object=false; }
  if(n==vise::natives::PED::CLEAR_PED_BLOOD_DAMAGE) { ++fake.cleaned; fake.bloody=false; }
  if constexpr(sizeof...(A)==3) if(n==vise::natives::PED::CLEAR_PED_DAMAGE_DECAL_BY_ZONE) [&](auto,auto zone,auto mark) { if(int(zone)==17) fake.off.push_back(uint32_t(mark)); }(a...);
  if constexpr(sizeof...(A)==4) if(n==vise::natives::PED::APPLY_PED_DAMAGE_PACK) pack(a...);
 }
 void pack(vise::NativeHandle,uint32_t p,float d,float s) { fake.packs.push_back(p); fake.delay=d; fake.strength=s; }
} g_inv;
namespace game {
using vise::game::joaat32;
enum { Torso=-1,Head=0,LHand=3,LForearm=4,LUpperArm=5,RHand=6,RForearm=7,RUpperArm=8,LFoot=9,LCalf=10,LThigh=11,RFoot=12,RCalf=13,RThigh=14 };
struct Pool { uintptr_t storage=4096; uint32_t stride=1,capacity=1; };
bool read_pool(Pool&) { return true; }
bool pool_id(const Pool&,uint32_t,uint32_t& id) { id=fake.id; return true; }
bool to_handle(void*,vise::NativeHandle& h) { h={fake.who}; return true; }
}
using vise::game::joaat32;
#include "wound_parts_under_test.hpp"
#include "limb_group_under_test.hpp"
const BonePart* hit_part(const vise::NativeHandle&,uint32_t&) { return fake.part<0?nullptr:&kBones[fake.part]; }
bool spared(const vise::NativeHandle&,vise::NativeHandle,vise::NativeHandle,bool=true,const char* =nullptr) { return fake.story; }
namespace player_gore { enum { Off,OnDeath,LikeNpcs }; int mode() { return g_cfg.enabled?g_cfg.player_gore:Off; } bool swapping=false; bool working() { return swapping; } bool spare(const vise::NativeHandle& h) { return h.lo==77; } }
namespace vehicle_impacts { enum class Event { None,Occupant,VehicleStrike,World }; Event now=Event::None; bool bone=false; Event event_for(uint32_t) { return now; } bool vehicle_bone(uint32_t) { return bone; } }
#include "wounds.hpp"
}
bool vise::game::Fire::is_explosion_in_sphere(ExplosionTag,Vec3,float) { return overkill::fake.blast; }
using namespace overkill;
int failures=0;
void check(bool ok,const char* what) { std::printf("%s: %s\n",ok?"PASS":"FAIL",what); failures+=!ok; }
void fresh() { fake=Fake{}; g_cfg.enabled=true; g_cfg.wounds=true; g_cfg.player_gore=0; g_rng.v=.1f; player_gore::swapping=false; vehicle_impacts::now=vehicle_impacts::Event::None; vehicle_impacts::bone=false; wounds::clear(); wounds::hold_until=0; g_time+=100; wounds::tick(); g_time+=5; }
void part(const char* name) { fake.part=-1; for(int i=0;i<int(std::size(kBones));++i) if(kBones[i].bone==joaat32(name)) fake.part=i; }
size_t hit(int much=10) { fake.packs.clear(); fake.health-=much; wounds::tick(); return fake.packs.size(); }
int main()
{
    const struct { const char* bone; uint32_t pack; } rows[]={{"SKEL_Head",0xCE0CA3B7},{"SKEL_Neck_1",0xCE0CA3B7},{"SKEL_L_Hand",0xB07D2348},{"SKEL_L_UpperArm",0xB07D2348},
        {"SKEL_R_Hand",0xCF08606E},{"SKEL_R_Forearm",0xCF08606E},{"SKEL_L_Foot",0x670BF1B6},{"SKEL_L_Thigh",0x670BF1B6},{"SKEL_R_Foot",0xF54F8E33},{"SKEL_R_Calf",0xF54F8E33},{"SKEL_Spine3",0xDF2265B3}};
    for(const auto& r:rows) { fresh(); part(r.bone); fake.ped=true; check(hit()==1 && fake.packs[0]==r.pack,r.bone); }
    check(fake.delay==0.f && fake.strength==1.f,"put on as the game's own hits do it");
    fresh(); part("SKEL_Spine3"); fake.ped=true; g_rng.v=.9f; check(hit()==1 && fake.packs[0]==0xFCAB007B,"a torso hit can be on the right");
    fresh(); fake.blast=true; check(hit()==wounds::kAreas,"an explosion marks all over");
    fresh(); fake.blast=true; g_rng.v=.9f; check(hit()==2,"and always the chest");
    fresh(); part("SKEL_L_Calf"); fake.car=true; check(hit(40)==2 && fake.packs[1]==0x670BF1B6,"a car at speed marks what it hit and one more part");
    fresh(); vehicle_impacts::now=vehicle_impacts::Event::World; part("SKEL_Head"); g_rng.v=.99f; check(hit(20)==1 && fake.packs[0]==0xF54F8E33,"a wall does not reuse an old bullet's bone");
    fresh(); check(hit()==0,"a script's health change or bleeding out leaves none");
    fresh(); fake.ped=true; fake.packs.clear(); wounds::tick(); check(fake.packs.empty(),"no health lost, no wound");
    fresh(); part("SKEL_Head"); fake.ped=true; g_cfg.wounds=false; check(hit()==0,"off means off");
    fresh(); part("SKEL_Head"); fake.ped=true; check(hit()==1 && fake.cleared==0,"leaves the damage record for the scan");
    fresh(); part("SKEL_Head"); fake.ped=true; fake.health=5; check(hit()==1,"the killing hit counts");
    fresh(); part("SKEL_Head"); fake.ped=true; fake.story=true; check(hit()==0,"story characters are left alone");
    for(uint64_t w:{99ull,98ull}) { fresh(); part("SKEL_Head"); fake.ped=true; fake.story=true; fake.who=w; const bool off=hit()==0; g_time+=1; g_cfg.player_gore=2; check(off && hit()==1,"you and your companion follow player gore"); }
    fresh(); part("SKEL_Head"); fake.ped=true; fake.who=99; g_cfg.player_gore=2; g_cfg.enabled=false; check(hit()==1 && fake.cleared==1,"wounds on you work with dismemberment off, and each hit counts once");
    fresh(); part("SKEL_Head"); fake.ped=true; fake.who=99; g_cfg.player_gore=1; { const bool none=hit()==0; g_time+=1; fake.health=5; fake.ped=true; check(none && hit()==1,"on the killing blow: only that one marks you"); }
    fresh(); part("SKEL_Head"); fake.ped=true; hit(); fake.health=0; wounds::tick(); fake.health=100; wounds::tick(); check(fake.cleaned==0,"nobody else is cleaned");
    fresh(); part("SKEL_Head"); fake.ped=true; fake.who=77; g_cfg.player_gore=2; check(hit()==0,"never the hidden copy");
    fresh(); part("SKEL_Head"); fake.loading=true; wounds::tick(); fake.loading=false; fake.ped=true; g_time+=1; check(hit()==0,"loading sets health: not a hit");
    fresh(); fake.human=false; wounds::clear(); wounds::tick(); g_time+=5; fake.ped=true; part("SKEL_Head"); check(hit()==0,"animals have no use for them");
    fresh(); fake.id=2; fake.ped=true; part("SKEL_Head"); wounds::tick(); g_time+=1; check(hit()==0,"someone who just spawned is left alone");
    fresh(); part("SKEL_Head"); fake.ped=true; fake.health=100000; wounds::tick(); check(hit()==1 && hit()==0,"a burst marks one spot once");
    int n=1; for(int i=0;i<9;++i) { g_time+=.5; n+=int(hit()); } check(n==wounds::kMost,"one part is not marked for ever");
    g_time+=wounds::kForget+1; check(hit()==1,"but again after a while");
    // crashes: by how hard
    using vehicle_impacts::Event;
    fresh(); vehicle_impacts::now=Event::Occupant; fake.who=99; g_cfg.player_gore=2; fake.most=200; fake.health=200; wounds::tick(); g_time+=5; check(hit(24)==0,"a bump in the car (24 of 200) leaves nothing on you");
    fresh(); vehicle_impacts::now=Event::Occupant; fake.most=50; check(hit(3)==0,"nor a knock"); g_time+=5; check(hit(5)==0,"nor the next one, later");
    fresh(); vehicle_impacts::now=Event::Occupant; check(hit(20)==1,"a hard one marks one part"); g_time+=.4; g_rng.v=.9f; check(hit(20)==1,"and a second if it goes on"); g_time+=.4; g_rng.v=.5f; check(hit(20)==0,"never more");
    fresh(); vehicle_impacts::now=Event::Occupant; fake.most=1000; check(hit(100)==1,"the crash that kills always does");
    // washing, healing and respawning are the game's own doing
    for(uint64_t who:{99ull,98ull}) { fresh(); part("SKEL_L_Hand"); fake.ped=true; fake.who=who; g_cfg.player_gore=2; const bool on=hit(50)==1; fake.ped=false; auto pass=[&](double s) { for(double e=g_time+s;g_time<e;g_time+=.1) wounds::tick(); };
     pass(5); fake.health+=40; pass(5); fake.swims=true; pass(9); fake.swims=false; fake.dirt=.9f; pass(1); fake.dirt=0; pass(30); fake.health=0; pass(2); fake.health=100; pass(9);
     check(on && fake.off.empty() && !fake.cleaned,"wounds are put on you and never taken off"); }
    return failures?1:0;
}
