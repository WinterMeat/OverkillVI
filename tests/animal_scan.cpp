// Replay successive animal damage events through the actual scan, with a fake native boundary.
#include "include/vise_natives.hpp"
#include "impact_rules.hpp"
#include "cut_push.hpp"
#include "mortal_hits.hpp"
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <optional>
#include <string>
#include <tuple>
#include <type_traits>
#include <unordered_map>
#include <vector>
namespace vise {
struct NativeHandle { uint64_t lo=0,hi=0; bool valid() const { return lo || hi; } };
struct Vec3 { float x=0,y=0,z=0; };
namespace game {
inline uint64_t fake_player=99,fake_partner=98;
struct Player { template<class T> static Player local(T&) { return {}; } NativeHandle ped_handle() { return {fake_player}; } };
struct Protagonist { template<class T> Protagonist(T&) {} NativeHandle get_partner_ped() { return {fake_partner}; } };
struct Weapon { template<class T> Weapon(T&) {} std::optional<uint32_t> current_weapon(NativeHandle); };
enum class ExplosionTag { DontCare };
struct Fire { template<class T> Fire(T&) {} bool is_explosion_in_sphere(ExplosionTag,vise::Vec3,float); };
}
}
namespace overkill {
constexpr int VISE_LOG_INFO=0,VISE_LOG_WARN=1;
template<class... A> void logf(int,const char*,A...) {}
struct Config { bool enabled=true,log=false,fatal_cuts=false,dying=false; float explosion_radius=8,burst_radius=3; } g_cfg;
double g_time=10;
struct Rng { float next() { return .5f; } } g_rng;
struct Fake {
 int health=100,limb=11,bled=0,killed=0; bool seated=false;
 float jaws=11,sway=0; bool follows=true; int free_leg=0; // 1 left, 2 right: hangs loose while the rest is shaken
 uint32_t weapon=0; bool blast=false; int kills=0,wounds=0; bool yours=false;
 bool damaged=false,animal=true,protected_ped=false,big=true,animal_dead=false,grappled=false,grappling=false,acting=false,down=false,fighting=false; int dropped=0,cleared=0;
 vise::NativeHandle damager{};
 std::vector<uint64_t> cuts; cut_push::Push push{};
 vise::Vec3 centre{},from{},moving{},before{}; bool placed=false,stood=false,by_car=false,driving=false; // where the blast, the attacker is
} fake;
}
std::optional<uint32_t> vise::game::Weapon::current_weapon(NativeHandle) { if(overkill::fake.weapon) return overkill::fake.weapon; return {}; }
bool vise::game::Fire::is_explosion_in_sphere(ExplosionTag,vise::Vec3 p,float r) { using overkill::fake; const auto c=fake.centre; const float x=p.x-c.x,y=p.y-c.y,z=p.z-c.z; return fake.blast && (!fake.placed || x*x+y*y+z*z<=r*r); }
namespace overkill {
struct Invoker {
 template<class T,class... A> T call(uint64_t hash,A... a) {
  using namespace vise::natives;
  uint64_t entity=0;
  if constexpr(sizeof...(A)>0) {
   auto args=std::tuple<A...>(a...);
   if constexpr(std::is_same_v<std::tuple_element_t<0,decltype(args)>,vise::NativeHandle>) entity=std::get<0>(args).lo;
  }
  if constexpr(std::is_same_v<T,bool>) {
   if(hash==PED::IS_PED_IN_ANY_VEHICLE) return entity==2 && fake.driving;
   if(hash==PED::IS_PED_HUMAN) return entity==1 || !fake.animal;
   if(hash==PED::GET_PED_IS_BEING_GRAPPLED) return fake.grappled;
   if(hash==PED::IS_PED_IN_COMBAT) return fake.fighting;
   if(hash==PED::GET_PED_IS_GRAPPLING) return fake.grappling;
   if(hash==PED::IS_PED_PERFORMING_MELEE_ACTION) return fake.acting;
   if(hash==ENTITY::DOES_ENTITY_EXIST || hash==ENTITY::IS_ENTITY_A_PED) return true;
   if(hash==ENTITY::HAS_ENTITY_BEEN_DAMAGED_BY_ANY_PED) return fake.damaged && !fake.by_car;
   if(hash==ENTITY::HAS_ENTITY_BEEN_DAMAGED_BY_ANY_VEHICLE) return fake.damaged && fake.by_car;
   return false;
  } else if constexpr(std::is_same_v<T,vise::NativeHandle>) { if(hash==PED::_GET_PED_GRAPPLER) return {1}; return fake.damager; }
  else if constexpr(std::is_same_v<T,vise::Vec3>) { if(hash==ENTITY::GET_ENTITY_VELOCITY) return fake.moving; if(entity==2 && fake.stood) return fake.from; return {entity==2 ? fake.jaws-(fake.big?1.5f:.4f) : float(entity),fake.sway,1}; }
  else if constexpr(std::is_same_v<T,int32_t>) return entity==2 && fake.animal_dead ? 0 : hash==ENTITY::GET_ENTITY_MAX_HEALTH || entity==2 ? 100 : fake.health;
  else return T{};
 }
 template<class... A> void invoke_void(uint64_t hash,A...) {
  if(hash==vise::natives::PED::_REMOVE_TARGET) ++fake.dropped;
  if(hash==vise::natives::TASK::CLEAR_PED_TASKS) ++fake.cleared;
  if(hash==vise::natives::ENTITY::CLEAR_ENTITY_LAST_DAMAGE_ENTITY) { fake.damaged=false; fake.damager={}; }
 }
} g_inv;
namespace game {
constexpr uint32_t invalid_ped=0x1ffff;
enum { Head=0,LHand=3,LForearm=4,LUpperArm=5,RHand=6,RForearm=7,RUpperArm=8,LFoot=9,LCalf=10,LThigh=11,RFoot=12,RCalf=13,RThigh=14 };
constexpr uint64_t burst_mask=(1ull<<Head)|(1ull<<LUpperArm)|(1ull<<RUpperArm)|(1ull<<LThigh)|(1ull<<RThigh);
struct Pool { uintptr_t storage=4096; uint32_t stride=1,capacity=1; };
bool read_pool(Pool&) { return true; }
bool pool_id(Pool&,uint32_t,uint32_t& id) { id=1; return true; }
bool to_handle(void*,vise::NativeHandle& h) { h={1}; return true; }
int submit(uint32_t,uint32_t,uint64_t mask,const cut_push::Push& p) { fake.push=p; fake.cuts.push_back(mask); return 1; }
}
constexpr int kTuneParts=8;
enum { TpHead,TpHand,TpForearm,TpUpperArm,TpFoot,TpCalf,TpThigh,TpTorso };
#include "animal_types_under_test.hpp"
constexpr float kNever=1000;
struct Tune { bool cut=true; float need[kTuneParts]{.1f,.1f,.1f,.1f,.1f,.1f,.1f,.4f}; float chance=1; float strength(float) const { return 1; } } tuning;
const Tune& effective(int,int) { return tuning; }
const Tune& effective_on(bool,int,int) { return tuning; }
struct Throw { float speed,lift; }; int fell_type=-1; Throw cause_throw(int type,int) { fell_type=type; return {type==TExplosion ? 9.f : 4.f,.15f}; }
struct WeaponInfo { const char* name="test"; } kWeapons[1];
int weapon_type(uint32_t h) { return h==88 ? TSniper : TOther; }
int weapon_index(uint32_t) { return -1; }
float game_damage=0; float game_hit(uint32_t) { return game_damage; }

int part_kind(int limb) {
 switch(limb) { case 0:return TpHead; case 3:case 6:return TpHand; case 4:case 7:return TpForearm;
 case 5:case 8:return TpUpperArm; case 9:case 12:return TpFoot; case 10:case 13:return TpCalf; case 11:case 14:return TpThigh; default:return TpTorso; }
}
struct BonePart { uint32_t bone; int limb; const char* name; };
uint32_t joaat32(const char* n) { // the animal's head, and the lower half of a limb
 const std::string s=n; return s=="SKEL_L_Forearm"?5:s=="SKEL_R_Forearm"?8:s=="SKEL_L_Calf"?11:s=="SKEL_R_Calf"?14:100;
}
constexpr uint32_t kNearest[]={1,4,5,6,7,8,9,10,11,12,13,14,15,50};
const BonePart* part_of(uint32_t bone) {
 static BonePart parts[16]; if(bone==50) { static BonePart torso{50,-1,"pelvis"}; return &torso; }
 parts[bone]={bone,int(bone)-1,"test limb"}; return &parts[bone];
}
// Limb n sits at x=n; the animal's jaws are wherever the test puts them.
bool bone_position(const vise::NativeHandle& ped,uint32_t bone,vise::Vec3& at) {
 const int limb=int(bone)-1; const bool loose=(fake.free_leg==1 && limb>=9 && limb<=11) || (fake.free_leg==2 && limb>=12 && limb<=14);
 at={ped.lo==2 ? fake.jaws : float(bone)-1,ped.lo==2 || (fake.follows && !loose) ? fake.sway : 0,1}; return true;
}
const BonePart* hit_part(vise::NativeHandle,uint32_t& bone) {
 static BonePart hits[16]; bone=uint32_t(fake.limb+1); BonePart& part=hits[bone]; part={bone,fake.limb,"test part"}; return &part;
}
bool spared(vise::NativeHandle,vise::NativeHandle={},vise::NativeHandle={},bool=true,const char* =nullptr) { return fake.protected_ped; }
// mission characters (overkill_core.hpp): nobody here is a script's
bool g_spared_by_mission=false;
void owned_tick() {}
void owned_forget(const vise::NativeHandle&) {}
void owned_watch(const vise::NativeHandle&,const vise::NativeHandle&) {}
bool drop_kept_records(bool& kept,const vise::NativeHandle&,const vise::NativeHandle&) { kept=false; return false; }
bool is_mission_character(const vise::NativeHandle&,const vise::NativeHandle&,bool=true) { return false; }
void log_owned(const char*,const vise::NativeHandle&,bool,int32_t=-1,int32_t=-1) {}
template<class R> int32_t follow_max_health(int32_t m,int32_t,int32_t now,R) { return m>0?m:(std::max)(now,int32_t(1)); }
bool is_bleeding(vise::NativeHandle) { return fake.down; }
void wounded(vise::NativeHandle,int) { ++fake.wounds; }
void start_bleeding(vise::NativeHandle,const char*) { ++fake.bled; }
void queue_aftermath(vise::NativeHandle,uint64_t,bool,bool) {}
void kill_now(vise::NativeHandle) { ++fake.killed; }
uint32_t GetTickCount() { return uint32_t(g_time*1000); }
namespace slowmo { void on_kill(vise::NativeHandle,vise::NativeHandle,bool,bool,bool yours=false) { ++fake.kills; fake.yours=yours; } }
namespace vehicle_impacts {
enum class Event { None,Occupant,World,VehicleStrike };
bool seated(vise::NativeHandle) { return fake.seated; }
Event event_for(uint32_t) { return Event::None; }
bool vehicle_bone(uint32_t) { return false; }
void consume(uint32_t) {} vise::Vec3 motion_before(uint32_t) { return fake.before; }
}
namespace player_gore { enum Mode { Off,OnDeath,LikeNpcs }; int now=0,hurts=0; bool busy=false,was_you=false; int mode() { return now; } bool working() { return busy; } bool spare(vise::NativeHandle) { return false; }
 void hurt(vise::NativeHandle) { ++hurts; }
 int submit(vise::NativeHandle,bool you,uint32_t,uint32_t,uint64_t limbs,const cut_push::Push& p,bool) { was_you=you; fake.push=p; fake.cuts.push_back(limbs); return 1; } }
#include "animal_scan_under_test.hpp"
}
int main()
{
 using namespace overkill;
 int failures=0;
 auto check=[&](bool ok,const char* text) { std::printf("%s: %s\n",ok?"PASS":"FAIL",text); if(!ok) ++failures; };
 auto reset=[] { fake={}; g_peds.clear(); g_share.clear(); g_time=10; g_settle_until=0; tuning={}; scan(); g_time=14; scan(); };
 auto bite=[](int health,int limb) { g_time+=1; fake.health=health; fake.limb=limb; fake.damaged=true; fake.damager={2}; scan(); };
 // the animal's jaws open and move off
 auto let_go=[] { const float at=fake.jaws; fake.jaws=100; for(int i=0;i<10;++i) { g_time+=.06; grip_tick(); } fake.jaws=at; };
 auto attack=[&](int health,int limb) { bite(health,limb); let_go(); };
 auto maul=[&](int health,int limb,float jaws) { fake.jaws=jaws; attack(health,limb); };
 reset(); attack(0,game::LThigh);
 check(fake.cuts.size()==1,"a lethal first animal attack can remove a leg");
 g_time+=.6; scan(); attack(0,game::RThigh);
 check(fake.cuts.size()==2 && fake.cuts.back()==(1ull<<game::RThigh),"a fresh animal hit on another limb after death can cut again");
 const auto count=fake.cuts.size(); g_time+=1; scan();
 check(fake.cuts.size()==count,"a corpse is not cut again without a new damage event");
 fake.animal=false; attack(0,game::LThigh);
 check(fake.cuts.size()==count,"the same already removed part cannot be cut twice");
 reset(); maul(20,-1,10.2f);
 check(fake.cuts.size()==1 && fake.cuts.back()==(1ull<<game::LCalf),"a death roll on the torso takes the limb nearest the jaws");
 reset(); maul(0,-1,14);
 check(fake.cuts.size()==1 && fake.cuts.back()==(1ull<<game::RThigh),"a lethal death roll on the torso takes a limb too");
 g_time+=.6; scan(); g_time+=1; maul(0,-1,14);
 check(fake.cuts.size()==2 && fake.cuts.back()==(1ull<<game::LThigh),"the next body bite skips the lost leg and its lower parts");
 reset(); maul(80,game::LFoot,9); attack(10,-1); const auto alive=fake.cuts.size();
 fake.animal=false; attack(0,-1); g_time+=.6; scan(); fake.animal=true; g_time+=1; maul(0,-1,14);
 check(fake.cuts.size()==alive+1,"bites on the body count as hard as the hardest one it took alive");
 reset(); g_cfg.fatal_cuts=g_cfg.dying=true; maul(20,-1,9); g_cfg.fatal_cuts=g_cfg.dying=false;
 check(fake.cuts.size()==1 && fake.bled==1,"a heavy body bite still leaves the victim dying");
 reset(); maul(70,-1,11);
 check(fake.cuts.empty(),"a body bite under the torso threshold takes nothing");
 reset(); maul(20,-1,0);
 check(fake.cuts.size()==1 && fake.cuts.back()==(1ull<<game::LHand),"a body bite never takes the head");
 reset(); maul(80,game::LThigh,11); g_time+=1; maul(60,game::LThigh,11);
 check(fake.cuts.size()==2 && fake.cuts.back()!=fake.cuts.front(),"a later bite reported on the lost leg takes another limb");
 g_time-=1.2; maul(40,game::LThigh,11);
 check(fake.cuts.size()==2,"a mauling does not strip limbs without a gap");
 // a shake: the jaws swing 0.4 m side to side for a while, then stop
 auto shake=[&](float jaws,int turns) { fake.jaws=jaws; for(int i=0;i<4;++i) { g_time+=.06; grip_tick(); }
  for(int i=0;i<turns*3;++i) { fake.sway+=(i/3)%2 ? -.12f : .12f; g_time+=.06; grip_tick(); } };
 auto rest=[&] { let_go(); scan(); };
 auto hold=[&](double s) { for(double e=g_time+s;g_time<e;) { g_time+=.06; scan(); grip_tick(); } };
 // the user's report: a grab takes the leg when it ends, not when the teeth go in, and one grab takes one part
 reset(); fake.jaws=11; bite(40,game::LThigh); check(fake.cuts.empty(),"the bite that starts a grab takes nothing yet");
 shake(11,8); bite(30,game::RThigh); shake(11,8); check(fake.cuts.empty(),"nothing comes off while the grab goes on");
 let_go(); check(fake.cuts.size()==1 && fake.cuts.back()==(1ull<<game::LThigh),"the bitten leg comes off when the animal lets go");
 g_time+=2; bite(20,game::RThigh); let_go(); check(fake.cuts.size()==2 && fake.cuts.back()==(1ull<<game::RThigh),"the next grab takes the other leg");
 reset(); fake.jaws=11; bite(40,game::LThigh); hold(.2); check(fake.cuts.empty(),"a still hold is not over at once");
 hold(.6); check(fake.cuts.size()==1,"a heavy bite outside a grab takes the limb within a second");
 reset(); fake.jaws=11; bite(40,game::LThigh); hold(.3); fake.animal_dead=true; let_go();
 check(fake.cuts.empty(),"an animal killed before it lets go takes nothing");
 reset(); tuning.need[TpThigh]=.45f; fake.jaws=11; bite(90,game::LThigh); fake.grappled=true; hold(5);
 check(fake.cuts.empty(),"nothing comes off during the game's own grapple");
 fake.grappled=false; hold(.5); check(fake.cuts.size()==1 && fake.cuts.back()==(1ull<<game::LThigh),"a finished grapple by a big animal takes the leg it had");
 // the user's third log: the game says left calf, the jaws have the right leg; and a panther holding the head
 auto grab=[&](float jaws,int turns) { fake.grappled=true; fake.jaws=jaws; for(int i=0;i<4;++i) { g_time+=.06; scan(); grip_tick(); }
  for(int i=0;i<turns*3;++i) { fake.sway+=(i/3)%2 ? -.12f : .12f; g_time+=.06; scan(); grip_tick(); } fake.grappled=false; };
 reset(); fake.free_leg=1; fake.jaws=11.1f; bite(63,game::LCalf); grab(11.1f,10); check(fake.cuts.empty(),"nothing comes off during the grab");
 let_go(); check(fake.cuts.size()==1 && fake.cuts.back()==(1ull<<game::RCalf),"the leg in the jaws comes off, not the one the game says was bitten");
 bite(20,-1); let_go(); check(fake.cuts.size()==1,"a body bite right after the grab does not take a second limb");
 reset(); fake.free_leg=2; fake.jaws=11.9f; bite(63,game::RCalf); grab(11.9f,10); let_go();
 check(fake.cuts.size()==1 && fake.cuts.back()==(1ull<<game::LCalf),"the same the other way round");
 reset(); tuning.need[TpThigh]=.45f; fake.free_leg=1; fake.jaws=11.1f; bite(65,game::LThigh); grab(11.1f,10); let_go();
 check(fake.cuts.size()==1 && fake.cuts.back()==(1ull<<game::RThigh),"a thigh bite takes the whole leg, on the held side");
 reset(); fake.jaws=0; bite(34,-1); grab(0,10); let_go();
 check(fake.cuts.empty(),"a big animal that held them by the head leaves it on, and takes nothing else for it");
 reset(); tuning.need[TpHead]=.1f; attack(20,game::Head); attack(0,game::Head); check(fake.cuts.empty(),"nor does a heavy or a killing bite to the head");
 reset(); fake.jaws=0; bite(20,game::Head); fake.grappled=true; hold(3); fake.grappled=false; let_go(); check(fake.cuts.empty(),"nor a bite to the head and a grab after it");
 // the user's fourth log: the second grab, by the head, on someone already down
 reset(); fake.jaws=0; bite(90,-1); fake.grappling=true; hold(4); check(fake.cuts.empty(),"nothing comes off while only the animal's side says it holds them");
 fake.grappling=false; let_go(); check(fake.cuts.empty(),"and not the head afterwards");
 reset(); fake.jaws=13; bite(90,-1); fake.grappling=true; hold(4); check(fake.cuts.empty(),"the same by the leg"); fake.grappling=false; let_go(); check(fake.cuts.size()==1 && limb_gone(fake.cuts.back(),game::RFoot),"a grab only the animal's side reports takes the leg it had");
 auto drag=[&](float jaws,double s,double speed) { fake.jaws=jaws; for(int i=0;i<4;++i) { g_time+=.06; grip_tick(); }
  for(double e=g_time+s;g_time<e;) { fake.sway+=float(speed*.06); g_time+=.06; grip_tick(); } };
 reset(); fake.jaws=0; bite(90,-1); fake.acting=true; drag(0,.6,1.5); hold(1.5); check(fake.cuts.empty(),"an attack move with a pause in it is not over yet");
 fake.acting=false; let_go(); check(fake.cuts.empty(),"dragged by the head they keep it");
 reset(); fake.jaws=13; bite(90,-1); fake.acting=true; drag(13,.6,1.5); hold(1.5); fake.acting=false; let_go(); check(fake.cuts.size()==1 && limb_gone(fake.cuts.back(),game::RFoot),"a long hold that dragged them by the leg takes it, with no grapple at all");
 reset(); fake.jaws=0; bite(90,-1); fake.acting=true; drag(0,.3,1.5); fake.acting=false; let_go();
 check(fake.cuts.empty(),"a quick basic bite at the head takes nothing");
 // the user's second log: bitten in the thigh, held near the foot; then a heavy body bite right after
 reset(); tuning.need[TpThigh]=.45f; fake.jaws=9; bite(65,game::LThigh); fake.grappled=true; hold(5); fake.grappled=false; hold(.5);
 check(fake.cuts.size()==1 && fake.cuts.back()==(1ull<<game::LThigh),"a grab takes the bitten leg, not the foot nearest the jaws");
 fake.jaws=14; g_time+=1; bite(5,-1); let_go(); check(fake.cuts.size()==2 && fake.cuts.back()==(1ull<<game::RThigh),"a heavy body bite soon after the grab takes a limb too");
 reset(); tuning.need[TpThigh]=.45f; fake.jaws=9; bite(90,-1); fake.grappled=true; hold(5); fake.grappled=false; hold(.5);
 check(fake.cuts.size()==1 && fake.cuts.back()==(1ull<<game::LCalf),"a big animal holding a foot takes the lower leg");
 reset(); tuning.need[TpThigh]=.45f; fake.jaws=11; bite(90,game::LThigh); hold(1); fake.grappled=true; hold(3); fake.grappled=false; hold(.5);
 check(fake.cuts.size()==1 && fake.cuts.back()==(1ull<<game::LThigh),"a grab that starts a moment after the bite still takes the bitten leg");
 reset(); tuning.need[TpThigh]=.45f; fake.big=false; fake.jaws=11; bite(90,game::LThigh); shake(11,6); rest();
 check(fake.cuts.size()==1 && fake.cuts.back()==(1ull<<game::LCalf),"a small animal takes a calf, not the whole leg");
 reset(); tuning.need[TpThigh]=.45f; fake.big=false; fake.jaws=0; bite(90,game::LThigh); shake(0,6); rest();
 check(fake.cuts.empty(),"a small animal never takes the head");
 reset(); tuning.cut=false; fake.jaws=11; bite(40,game::LThigh); shake(11,6); rest();
 check(fake.cuts.empty(),"with animal dismemberment off a whole grab takes nothing");
 reset(); maul(80,game::LThigh,11); g_time+=2; { const auto n=fake.cuts.size(); shake(13,6);
 check(fake.cuts.size()==n,"nothing comes off in the middle of a shake");
 rest(); check(fake.cuts.size()==n+1 && limb_gone(fake.cuts.back(),game::RFoot),"a finished shake takes the leg it had without any damage event");
 rest(); check(fake.cuts.size()==n+1,"one shake takes one part"); }
 reset(); maul(0,game::LThigh,11); g_time+=2; scan(); shake(0,6); rest();
 check(fake.cuts.size()==1,"shaking a body by the head leaves the head on");
 reset(); maul(80,game::LThigh,11); g_time+=2; shake(0,1); rest();
 check(fake.cuts.size()==1,"a single tug is not a shake");
 reset(); maul(80,game::LThigh,11); g_time+=2; fake.follows=false; shake(0,10); rest();
 check(fake.cuts.size()==1,"an animal shaking its head near someone takes nothing");
 reset(); fake.jaws=0; shake(0,6); rest();
 check(fake.cuts.empty(),"an animal that never bit them takes nothing");
 reset(); maul(80,game::LThigh,11); fake.protected_ped=true; g_time+=2; shake(0,6); rest();
 check(fake.cuts.size()==1,"a protected character keeps their head");
 reset(); tuning.cut=false; maul(20,-1,11);
 check(fake.cuts.empty(),"animal cutting switched off stays off");
 reset(); fake.animal=false; maul(20,-1,11);
 check(fake.cuts.empty(),"a person's heavy body hit takes no limb");
 reset(); attack(80,game::LThigh); attack(60,game::RThigh);
 check(fake.cuts.size()==2,"separate damaging bites on a living victim can cut different limbs");
 reset(); fake.protected_ped=true; attack(0,game::LThigh);
 check(fake.cuts.empty(),"animal damage does not bypass character protection");
 reset(); fake.animal=false; fake.weapon=77; attack(30,-1); attack(0,-1);
 check(g_share[77]>.69f,"finishing someone off does not teach that the weapon is weak");
 reset(); fake.animal=false; fake.blast=true; attack(50,-1); fake.blast=false; g_time+=.1; fake.health=0; scan();
 check(fake.cuts.size()==1 && fake.kills==1,"someone blown apart a tick before dying still counts as a kill");
 reset(); fake.animal=false; attack(40,game::Head); fake.damager={99}; reset(); fake.animal=false;
 g_time+=1; fake.health=40; fake.limb=game::Head; fake.damaged=true; fake.damager={99}; scan(); g_time+=.1; fake.health=0; scan();
 check(fake.kills==1 && fake.yours,"a head you shot off is your kill when they die a tick later");
 // dismemberment off: the kill cam and the rest go on, and nothing comes off
 g_cfg.enabled=false; reset(); fake.animal=false; g_time+=1; fake.health=40; fake.limb=game::Head; fake.damaged=true; fake.damager={99}; scan(); g_time+=.1; fake.health=0; scan();
 check(fake.cuts.empty() && fake.kills==1 && fake.yours,"dismemberment off: your kill still counts for the kill cam, and the head stays on");
 reset(); fake.animal=false; fake.blast=true; attack(50,-1); fake.blast=false; check(fake.cuts.empty(),"nor does an explosion take anything");
 reset(); maul(20,-1,11); check(fake.cuts.empty(),"nor does an animal"); g_cfg.enabled=true;
 reset(); fake.animal=false; attack(40,game::Head); g_time+=.1; fake.health=0; scan();
 check(fake.kills==1 && !fake.yours,"someone else's shot is not credited to you");
 for(int left : {20,2}) { reset(); tuning.need[TpHead]=.5f; fake.animal=false; fake.weapon=88; attack(left,-1); fake.wounds=0; attack(0,game::Head);
  check(fake.cuts.size()==1 && fake.cuts.back()==1,left==20?"a killing headshot takes the head however little health was left":"even with next to no health left"); }
 reset(); tuning.need[TpHead]=.5f; fake.animal=false; attack(20,-1); attack(0,game::Head);
 check(fake.cuts.empty(),"a killing punch on someone nearly dead does not take the head");
 reset(); fake.animal=false; fake.weapon=88; attack(20,-1); g_time+=1; fake.health=0; scan();
 check(fake.cuts.empty(),"bleeding to death takes nothing off");
 reset(); fake.animal=false; attack(80,-1); check(fake.wounds==1,"a hit on the living is passed on to the survivor upkeep");
 // one long grapple that goes from the leg to the head (the user's fifth log)
 reset(); fake.grappled=true; fake.jaws=float(game::LCalf); bite(57,game::LCalf);
 auto swing=[&](float jaws,double s) { fake.jaws=jaws; for(double e=g_time+s;g_time<e;) { fake.sway+=.09f; g_time+=.06; grip_tick(); } };
 swing(float(game::LCalf),2); check(fake.cuts.empty(),"the leg stays on while the jaws have it");
 swing(0,1.5); check(fake.cuts.size()==1 && fake.cuts.back()==(1ull<<game::LCalf),"it comes off once they have really moved on to the head");
 swing(0,2); fake.grappled=false; let_go(); check(fake.cuts.size()==1,"and the head stays on when that grab ends");
 // the user's sixth log: the bite was too light to earn the leg, but the jaws had it for six seconds before the head
 reset(); tuning.need[TpCalf]=.9f; fake.grappled=true; fake.jaws=float(game::RCalf); bite(84,game::RCalf); fake.damaged=false;
 swing(float(game::RCalf),5); check(fake.cuts.empty(),"a light bite: the leg is still on while the jaws have it");
 swing(0,1.5); check(fake.cuts.size()==1 && fake.cuts.back()==(1ull<<game::RCalf),"but a leg held that long comes off once they are on the head");
 swing(0,3); fake.grappled=false; let_go(); check(fake.cuts.size()==1,"and nothing more when that grab ends");
 reset(); tuning.need[TpCalf]=.9f; fake.grappled=true; fake.jaws=float(game::RCalf); bite(84,game::RCalf); fake.damaged=false;
 swing(float(game::RCalf),.5); swing(0,4); fake.grappled=false; let_go(); check(fake.cuts.empty(),"a leg the jaws only brushed stays on, and so does the head");
 // you and your companion
 auto lead=[&](int mode,bool you) { vise::game::fake_player=99; vise::game::fake_partner=98; reset(); fake.animal=false; fake.weapon=88; (you?vise::game::fake_player:vise::game::fake_partner)=1;
  player_gore::now=mode; player_gore::hurts=0; player_gore::busy=false; fake.protected_ped=true; g_time+=.1; scan(); };
 auto shot=[&](int health,int limb) { for(int i=0;i<10;++i) { g_time+=.1; scan(); } fake.health=health; fake.limb=limb; fake.damaged=true; fake.damager={2}; scan(); };
 lead(0,true); shot(40,game::LHand); shot(0,game::LHand); check(fake.cuts.empty(),"player gore off: you are never cut");
 lead(0,false); shot(0,game::LHand); check(fake.cuts.empty(),"nor is your companion");
 lead(1,true); shot(40,game::LHand); check(fake.cuts.empty() && player_gore::hurts==1,"on death: a wound only gets the copy ready");
 shot(0,game::LHand); check(fake.cuts.size()==1 && fake.cuts.back()==(1ull<<game::LHand) && player_gore::was_you,"the killing blow takes what it hit");
 lead(1,true); tuning.need[TpHead]=.9f; shot(20,-1); shot(0,game::Head); check(fake.cuts.size()==1 && fake.cuts.back()==1,"in full, however little health was left");
 lead(1,true); shot(96,game::LHand); shot(90,-1); check(player_gore::hurts==0,"a tap or a scratch makes no copy"); shot(60,-1); check(player_gore::hurts==1,"a real wound does");
 lead(1,true); shot(80,-1); shot(60,-1); check(player_gore::hurts==0,"nor do a few small ones"); shot(49,-1); check(player_gore::hurts==1,"until half your health is gone");
 lead(1,true); shot(1,game::Head); check(fake.cuts.size()==1,"a beaten protagonist held at one health counts as killed");
 lead(2,true); shot(60,game::LHand); check(fake.cuts.size()==1 && fake.cuts.back()==(1ull<<game::LHand),"like NPCs: a wound that would take their hand takes yours");
 lead(2,true); tuning.need[TpHand]=.5f; shot(80,game::LHand); check(fake.cuts.empty(),"and one that would not, does not");
 // the user's death by the police: 11, 9 and 2 of 170 from a gun that takes 22 of 150 from anyone else
 lead(2,true); game_damage=.15f; tuning.need[TpHead]=.45f; tuning.need[TpHand]=.12f; tuning.need[TpTorso]=.4f; tuning.need[TpCalf]=.2f;
 shot(94,-1); shot(88,game::LCalf); check(fake.cuts.empty(),"weak police bullets on the body and calf take nothing, as on anyone"); shot(85,game::LHand); check(fake.cuts.size()==1 && fake.cuts.back()==(1ull<<game::LHand),"but one on the hand counts as it would on them, and takes it");
 lead(2,true); shot(94,-1); shot(1,-1); check(fake.cuts.empty(),"killed by a shot in the body: nothing comes off");
 lead(2,true); tuning.need[TpHead]=.45f; for(int hp=95;hp>4;hp-=6) shot(hp,-1); check(fake.cuts.empty(),"worn down by weak shots in the body: whole"); shot(1,game::Head); check(fake.cuts.size()==1 && fake.cuts.back()==1,"killed by a shot in the neck: the head goes, however little health was left");
 lead(2,true); tuning.cut=false; shot(1,game::Head); check(fake.cuts.empty(),"not with a weapon that is set to cut nothing"); tuning.cut=true;
 game_damage=0;
 lead(2,true); fell_type=-1; shot(50,game::LHand); check(fell_type>=0 && fell_type!=TAnimal,"what did the damage decides whether the limb falls or flies");
 // which way it goes: limb n is at x=n, y=0, z=1
 auto thrown=[&](vise::Vec3 from,int health) { lead(0,false); player_gore::now=0; vise::game::fake_partner=98; vise::game::fake_player=99; reset(); fake.animal=false; fake.weapon=88; fake.stood=true; fake.from=from; shot(health,game::LHand); return fake.push.v; };
 { const auto l=thrown({-20,0,1},50), r=thrown({30,0,1},50), s=thrown({3,-20,1},50);
 check(fake.cuts.size()==1 && l.x>1 && r.x<-1 && s.y>1 && std::fabs(s.x)<.1f,"a shot sends the hand away from the shooter, whichever side they stand");
 const auto hard=thrown({-20,0,1},10); check(hard.x>l.x,"a harder hit sends it further");
 const auto above=thrown({3,0,30},50); check(std::fabs(above.x)<.1f && above.z>0 && above.z<1.5f,"from straight above it just drops"); }
 { reset(); fake.animal=false; fake.weapon=0; fake.blast=fake.placed=true; fake.centre={7.9f,0,0}; tuning.need[TpTorso]=2; shot(50,game::LHand);
 check(fake.cuts.size()==1 && fake.push.v.x<-1 && fake.push.v.z>1,"a blast sends it away from where it went off, and up");
 reset(); fake.animal=false; fake.blast=fake.placed=true; fake.centre={0,0,0}; tuning.need[TpTorso]=2; shot(50,game::LHand); check(fake.push.v.x>1,"on the other side of it, the other way"); }
 // the user's grenades: always reported on the chest, so nothing came off, or everything within 3 m
 { const float r=g_cfg.explosion_radius; g_cfg.explosion_radius=20;
 auto grenade=[&](int health,float x) { fake.animal=false; fake.blast=fake.placed=true; fake.centre={x,0,1}; shot(health,-1); };
 auto bit=[](int l) { return 1ull<<l; };
 reset(); grenade(72,10); check(fake.cuts.size()==1 && fake.cuts[0]==bit(game::LFoot),"a light blast takes the hand or foot nearest to it");
 reset(); grenade(48,10); check(fake.cuts.size()==1 && (fake.cuts[0]==(bit(game::LCalf)|bit(game::RCalf)) || fake.cuts[0]==(bit(game::LCalf)|bit(game::RForearm))),"a heavier one takes two limbs, up to the elbow or knee");
 reset(); grenade(29,10); { int n=0; for(uint64_t m=fake.cuts.empty()?0:fake.cuts[0];m;m&=m-1) ++n; check(n==3 && (fake.cuts[0]&bit(game::LThigh)) && !(fake.cuts[0]&1),"a very heavy one three, the nearest whole, never the head"); }
 reset(); grenade(56,2); check(fake.cuts.size()==1 && fake.cuts[0]!=game::burst_mask,"right beside it, but not heavy: not the whole body");
 reset(); grenade(10,2); check(fake.cuts.size()==1 && fake.cuts[0]==game::burst_mask,"right beside it and heavy: the whole body");
 reset(); grenade(72,10); g_time-=.8; grenade(44,10); check(fake.cuts.size()==1,"one explosion hurting twice takes limbs once");
 g_time+=1; grenade(16,10); check(fake.cuts.size()==2 && !(fake.cuts[1]&fake.cuts[0]),"the next one takes others");
 reset(); grenade(94,10); check(fake.cuts.empty(),"below the setting nothing comes off");
 reset(); tuning.cut=false; grenade(29,10); check(fake.cuts.empty(),"nor when it is not allowed to dismember");
 reset(); g_cfg.fatal_cuts=g_cfg.dying=true; grenade(48,10); g_cfg.fatal_cuts=g_cfg.dying=false; check(fake.cuts.size()==1 && fake.bled==1,"a blast that is heavy on the body still leaves them dying");
 g_cfg.explosion_radius=r; }
 { reset(); fake.animal=false; fake.weapon=0; fake.by_car=true; fake.moving={0,20,0}; shot(50,game::LHand); const auto fast=fake.push.v; check(fake.cuts.size()==1 && fast.y>3 && std::fabs(fast.x)<.1f,"a car takes it along the way it was driving");
 reset(); fake.animal=false; fake.weapon=0; fake.by_car=true; fake.moving={0,8,0}; shot(50,game::LHand); check(fake.push.v.y>1 && fake.push.v.y<fast.y,"a slower one less far"); }
 { // a car on the body: limb n sits at x=n, the body at x=1
 auto car=[&](float vx,int health) { fake.animal=false; fake.weapon=0; fake.by_car=true; fake.moving={vx,0,0}; shot(health,-1); };
 reset(); g_cfg.fatal_cuts=g_cfg.dying=true; car(-15,33); check(fake.cuts.size()==1 && fake.bled==1 && fake.push.v.x<-3,"a hard car hit on the body takes one limb, thrown along, and leaves them badly hurt");
 g_time+=.3; fake.health=5; fake.damaged=true; fake.damager={2}; scan(); check(fake.cuts.size()==1 && !fake.damaged,"the same strike takes no second"); reset(); car(-15,60); g_time+=.5; car(-15,20); check(fake.cuts.size()==2 && fake.cuts[0]!=fake.cuts[1],"a later one takes another"); reset(); car(-15,95); check(fake.cuts.empty(),"a bump takes nothing");
 reset(); for(float& n : tuning.need) n=.7f; car(-15,33); check(fake.cuts.empty(),"nor does a hit below the limb settings");
 reset(); tuning.chance=.2f; car(-15,33); check(fake.cuts.empty() && fake.bled==1,"nor against the sever chance: badly hurt only");
 reset(); tuning.cut=false; car(-15,33); check(fake.cuts.empty(),"nor with cutting off for cars");
 reset(); fake.seated=true; car(-15,33); check(fake.cuts.empty() || fell_type!=TVehicle,"someone inside a car is not struck by it");
 reset(); fake.animal=false; fake.weapon=0; fake.driving=true; fake.moving={-15,0,0}; shot(33,-1); check(fake.cuts.size()==1 && fell_type==TVehicle,"a strike the game credits to the driver counts as the car's");
 reset(); fake.animal=false; fake.weapon=0; fake.moving={-15,0,0}; shot(33,-1); check(fake.cuts.empty(),"a punch does not");
 reset(); fake.animal=false; fake.weapon=88; fake.driving=true; shot(33,-1); check(fake.cuts.empty(),"nor a shot from a car");
 { Tune open; reset(); const BonePart* a=struck_part({1},{9,0,1},{2},0,.9f,open); fake.moving={-9,0,0}; const BonePart* b=struck_part({1},{9,0,1},{2},0,.9f,open); fake.moving={9,0,0}; const BonePart* c=struck_part({1},{9,0,1},{2},0,.9f,open);
  check(a && b && c && b->limb==10 && c->limb==8,"from the side the car came from"); }
 g_cfg.fatal_cuts=g_cfg.dying=false; }
 { reset(); attack(50,game::LThigh); check(fake.cuts.size()==1 && cut_push::length(fake.push.v)<3.5f,"what an animal pulls off goes with it, not across the street"); }
 // the sever chance (the fake dice always say .5)
 auto anyone=[&] { player_gore::now=0; vise::game::fake_player=99; vise::game::fake_partner=98; reset(); fake.animal=false; fake.weapon=88; };
 anyone(); tuning.chance=.4f; shot(50,game::LHand); check(fake.cuts.empty(),"a heavy enough hit can leave the hand on, by the sever chance"); tuning.chance=.6f; shot(20,game::LHand); check(fake.cuts.size()==1,"and the next one has its own chance to take it");
 anyone(); tuning.chance=0; shot(50,game::LHand); shot(1,game::Head); check(fake.cuts.empty(),"at 0% nothing comes off");
 anyone(); tuning.chance=1; tuning.need[TpHand]=.6f; shot(50,game::LHand); check(fake.cuts.empty(),"at 100% the threshold still has to be reached");
 lead(2,true); tuning.chance=.4f; shot(50,game::LHand); check(fake.cuts.empty(),"the same chance holds for you");
 lead(2,true); fake.bled=0; g_cfg.fatal_cuts=g_cfg.dying=true; shot(40,-1); check(!fake.bled && fake.cuts.empty(),"a body shot alone does not put you down for good"); g_cfg.fatal_cuts=g_cfg.dying=false;
 lead(2,false); shot(60,game::LHand); check(fake.cuts.size()==1 && !player_gore::was_you,"your companion follows the same setting");
 lead(1,false); shot(60,game::LHand); check(fake.cuts.empty(),"also on death only"); shot(0,game::LHand); check(fake.cuts.size()==1,"with their killing blow");
 lead(0,true); fake.health=30; g_time+=5; scan(); player_gore::now=2; g_time+=.1; scan(); g_time+=.1; scan(); check(fake.cuts.empty(),"switching it on does not count old wounds");
 lead(2,true); player_gore::busy=true; shot(10,game::LHand); check(fake.cuts.empty(),"nothing is cut while bodies are changed");
 player_gore::now=0; player_gore::busy=false; vise::game::fake_player=99; vise::game::fake_partner=98;
 // a hit that would have killed, held back by the hook: `left` is what they had before it, as the game would weigh it
 { g_cfg.fatal_cuts=true;
 auto mortal_shot=[&](int limb,bool vital=false) { g_time+=1; scan(); const float left=float(fake.health); g_time+=.1;
  const float counts=mortal::weigh(mortal::slots[0],GetTickCount(),vital,left,200,1,2); fake.health=int(left-counts<0?0:left-counts); fake.limb=limb; fake.damaged=true; fake.damager={2}; scan(); };
 g_load_until=0;
 auto someone=[&] { player_gore::now=0; vise::game::fake_player=99; vise::game::fake_partner=98; mortal::forget(0); reset(); fake.animal=false; fake.weapon=88; };
 someone(); mortal_shot(game::LThigh); check(fake.health==40 && fake.bled==1 && fake.cuts.size()==1 && fake.cuts[0]==(1ull<<game::LThigh),"a killing shot takes the leg and leaves them alive to bleed out");
 g_time+=.5; mortal_shot(game::RThigh); check(fake.health>0 && fake.cuts.size()==2,"more shots in the next seconds take more, but do not end it");
 g_time+=5; fake.down=true; mortal_shot(-1); check(fake.health==0,"after that the next one does");
 someone(); fake.health=30; g_time+=1; scan(); tuning.need[TpThigh]=.9f; game_damage=1; mortal_shot(game::LThigh); check(fake.cuts.size()==1 && fake.health>0,"with little health left it still counts as the whole hit"); game_damage=0;
 someone(); tuning.need[TpTorso]=2; mortal_shot(-1); check(fake.health>0 && fake.bled==1 && fake.cuts.empty(),"in the belly: nothing comes off, they bleed out all the same");
 someone(); mortal_shot(-1,true); check(fake.health==0 && !fake.bled,"in the heart: dead at once");
 someone(); mortal_shot(game::Head); check(fake.killed==1,"in the face, known as the head only afterwards: dead a moment later");
 someone(); fake.seated=true; g_time+=1; mortal_shot(game::LHand); check(fake.health==0,"in a car: dies as before");
 someone(); fake.protected_ped=true; g_time+=1; mortal_shot(game::LHand); check(fake.health==0 && !fake.bled,"story characters are the game's");
 g_cfg.fatal_cuts=false; someone(); g_time+=1; mortal_shot(game::LHand); check(fake.health==0,"with FatalCuts off the game decides"); g_cfg.fatal_cuts=true;
 mortal::forget(0); lead(2,true); mortal_shot(game::LThigh); check(fake.health>0 && fake.bled>=1 && player_gore::was_you,"the same goes for you, tuned like everyone else");
 mortal::forget(0); lead(1,true); g_time+=1; mortal_shot(game::LThigh); check(fake.health==0,"but not when your gore is only for your death");
 player_gore::now=0; vise::game::fake_player=99; vise::game::fake_partner=98; g_cfg.fatal_cuts=false; mortal::forget(0); }
 // animals and someone down after losing a limb
 auto croc=[&](bool cut,bool down) { reset(); g_peds.resize(2); g_peds[1].id=2; g_peds[1].self={2}; g_peds[1].skip=g_peds[1].animal=true;
  g_peds[0].cut=cut?1ull<<game::LCalf:0; fake.down=down; fake.fighting=true; };
 croc(true,true); leave_downed_tick(); check(fake.dropped==1 && fake.cleared==1,"an animal drops its attack on someone down without a limb");
 for(int i=0;i<10;++i) { g_time+=.06; leave_downed_tick(); } check(fake.dropped==3 && fake.cleared==1,"and is kept off them without being stopped all the time");
 g_time+=1; fake.fighting=false; fake.cleared=0; leave_downed_tick(); check(fake.cleared==0,"an animal busy with something else is not disturbed");
 croc(false,true); leave_downed_tick(); check(!fake.dropped && !fake.cleared,"someone down with every limb on is still fair game");
 croc(true,false); leave_downed_tick(); check(!fake.dropped && !fake.cleared,"so is someone who is not down");
 croc(true,true); g_peds[1].animal=false; leave_downed_tick(); check(!fake.dropped && !fake.cleared,"people are not called off");
 croc(true,true); fake.health=0; leave_downed_tick(); check(!fake.dropped && !fake.cleared,"a dead body is left as it was");
 croc(true,true); fake.grappled=true; leave_downed_tick(); check(!fake.dropped && !fake.cleared,"a grab in progress is not broken off");
 fake.grappled=false; g_peds[0].grip.by={2}; g_peds[0].grip.owed=part_of(11); g_time+=1; leave_downed_tick(); check(!fake.cleared,"nor a bite that still owes a limb");
 g_peds[0].grip.owed=nullptr; g_time+=1; leave_downed_tick(); check(fake.cleared==1,"it is called off once it has let go");
 return failures?1:0;
}
