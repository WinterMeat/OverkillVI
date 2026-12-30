// Player gore: the copy, the cut, the change of bodies and the companion's replacement, in a small fake world.
#include "include/vise_natives.hpp"
#include "cut_push.hpp"
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <map>
#include <iterator>
#include <optional>
#include <type_traits>
#include <vector>
namespace fakeworld {
struct Body { std::vector<uint64_t> wears{1,2,3}; double lit=0; uint64_t car=0; int seat=0; bool solid=true; float z=0; std::map<uint32_t,int> guns; bool safe=false; double seen=0; int health=150; int base=150; double times=1; int washed=0; unsigned parts=25; bool hidden=false; uint64_t model=1; uint64_t record=0; uint64_t cut=0; };
struct World { double solid_at=0; bool held=false,grabs=false,other_side=false,dog_grabs=false; uint64_t tied=0,drags=0; bool calm=false,limp=false; bool on_car=false,getting_in=false; int base=150; double times=1; std::map<uint64_t,std::vector<uint64_t>> record_wears; std::map<int,std::vector<uint64_t>> colls; std::map<int,double> loading; int next_coll=0; int puts=0; bool loader=true,loads=true; std::map<uint64_t,Body> peds; uint64_t you=1,partner=0,next=10; float speed=0; bool faded=false; bool pops=false,far=false; std::map<uint64_t,bool> told; int given=0; std::map<uint64_t,std::map<uint32_t,int>> owned; bool armed=false,two_hands=false; int fists=0; std::map<uint64_t,bool> no_choice; bool flag=true,lingers=false; int flags=0; bool spawns=true,screen=true,clones=true,refuse=false,vehicle=false,swap=false; bool naked=false; int removed=0,moves=0; double spawn_at=-1; uint64_t partner_set=0; } w;
}
using fakeworld::w;
namespace vise {
struct NativeHandle { uint64_t lo=0,hi=0; bool valid() const { return lo || hi; } };
struct Vec3 { float x=0,y=0,z=0; };
namespace game {
struct Player { template<class T> static Player local(T&) { return {}; } NativeHandle ped_handle() { return {w.you}; } };
struct Protagonist { template<class T> Protagonist(T&) {} NativeHandle get_partner_ped() { return {w.partner}; } bool is_swap_active() { return w.swap; } };
struct Ped { template<class T> Ped(T&,NativeHandle) {} bool delete_ped(NativeHandle& h,bool) { if(w.peds.count(h.lo) && w.peds[h.lo].record) return false; w.peds.erase(h.lo); if(w.partner==h.lo) w.partner=0; ++w.removed; h={}; return true; } };
}
}
namespace overkill {
constexpr uint64_t kFakeItem=0x564953454F434931ull,kFakeLoad=0x564953454F434C31ull;
constexpr int VISE_LOG_INFO=0;
template<class... A> void logf(int,const char*,A...) {}
struct Config { bool enabled=true,log=false; int player_gore=2; } g_cfg;
double g_time=10;
struct WeaponDefFake { uint32_t hash; } constexpr kWeapons[]={{71},{72},{73}};
struct Invoker {
 template<class... A> static uint32_t gun(vise::NativeHandle,A... a) { uint32_t g=0; int n=0; auto f=[&](auto v) { if(n++==0) g=uint32_t(v); }; (f(a),...); return g; }
 template<class A,class B,class... C> static uint32_t gun2(A,B b,C...) { if constexpr(std::is_convertible_v<B,uint32_t>) return uint32_t(b); else return 0; }
 struct Args { std::vector<vise::NativeHandle> h; std::vector<int> n; };
 template<class... A> static Args split(A... a) { Args r; auto f=[&](auto v) { if constexpr(std::is_same_v<decltype(v),vise::NativeHandle>) r.h.push_back(v); else if constexpr(std::is_convertible_v<decltype(v),int>) r.n.push_back(int(v)); }; (f(a),...); return r; }
 // clothes: what someone wears, as the game's outfit collections
 template<class T,class... A> std::optional<T> try_call(uint64_t hash,A... a) {
  const Args g=split(a...);
  if constexpr(std::is_same_v<T,int32_t>) if(hash==vise::natives::MISC::_REQUEST_OUTFIT_COLLECTION) { w.colls[++w.next_coll]; return w.next_coll; }
  if constexpr(std::is_same_v<T,uint64_t>) if(hash==kFakeItem) { if(!w.loader) return std::nullopt; const auto& c=w.colls[g.n[0]]; return size_t(g.n[1])<c.size() ? c[g.n[1]] : 0; }
  if constexpr(std::is_same_v<T,bool>) if(hash==kFakeLoad) { if(!w.loader) return std::nullopt; if(!w.colls.count(g.n[0])) return false; w.loading[g.n[0]]=g_time; return true; }
  return std::nullopt;
 }
 template<class T,class... A> T call(uint64_t hash,A... a) {
  using namespace vise::natives;
  vise::NativeHandle h{};
  auto pick=[&](auto v) { if constexpr(std::is_same_v<decltype(v),vise::NativeHandle>) if(!h.valid()) h=v; }; (pick(a),...);
  auto it=w.peds.find(h.lo); const bool has=it!=w.peds.end();
  uint32_t weapon=0; if constexpr(sizeof...(A)>1) weapon=gun2(a...);
  if constexpr(std::is_same_v<T,bool>) {
   if(hash==MISC::_COPY_PED_OUTFIT_TO_COLLECTION) { if(!has) return false; w.colls[split(a...).n[0]]=it->second.wears; return true; }
   if(hash==MISC::_HAS_OUTFIT_REQUEST_LOADED) { const int c=int(h.lo)-9000; return w.loads && w.loading.count(c) && g_time-w.loading[c]>.1; }
   if(hash==INVENTORY::_APPLY_INVENTORY_ITEM_TO_PED) { if(!has) return false; it->second.wears=w.colls[int(split(a...).h[1].lo)-9000]; ++w.puts; return true; }
   if(hash==WEAPON::HAS_PED_GOT_WEAPON || hash==WEAPON::IS_PED_CARRYING_WEAPON) return has && it->second.guns.count(weapon);
   if(hash==ENTITY::DOES_ENTITY_EXIST) return has || h.lo==500;
   if(hash==ENTITY::IS_ENTITY_ON_SCREEN) return w.screen;
   if(hash==PED::GET_PED_IS_BEING_GRAPPLED) return w.held && h.lo==w.you;
   if(hash==PED::IS_PED_CLIMBING) return !w.calm; // (busy, unless a test is about a quiet moment)
   if(hash==PED::IS_PED_RAGDOLL) return w.limp;
   if(hash==PED::IS_PED_ON_VEHICLE) return w.on_car && h.lo==w.you;
   if(hash==PED::IS_PED_GETTING_INTO_A_VEHICLE) return w.getting_in && h.lo==w.you;
   if(hash==WEAPON::IS_PED_ARMED) return w.armed;
   if(hash==WEAPON::GET_CURRENT_PED_WEAPON) return true;
   if(hash==WEAPON::_IS_WEAPON_TWO_HANDED) return w.two_hands;
   if(hash==PED::IS_PED_IN_ANY_VEHICLE) return w.vehicle || (has && it->second.car);
   if(hash==PED::IS_PED_DEAD_OR_DYING) return has && it->second.health<=0;
   if(hash==PLAYER::_CHANGE_PLAYER_TO_PED) { if(w.refuse) return false; w.you=h.lo; ++w.moves; return true; }
   return false;
  } else if constexpr(std::is_same_v<T,vise::NativeHandle>) {
   if(hash==MISC::_GET_APPEARANCE_OF_OUTFIT_COLLECTION) return {uint64_t(9000+split(a...).n[0])};
   if(hash==PED::GET_VEHICLE_PED_IS_USING) return {has?it->second.car:0};
   if(hash==VEHICLE::GET_PED_IN_VEHICLE_SEAT) { int seat=-9; if constexpr(sizeof...(A)==2) seat=int(gun2(a...)); for(auto& [id,p] : w.peds) if(p.car==h.lo && p.seat==seat) return {id}; return {}; }
   if(hash==PERSCHAR::_GET_PERSCHAR_INDEX_FROM_PED_INDEX) return {has?it->second.record:0};
   if(hash==PERSCHAR::_FORCE_SPAWN_PERSCHAR) {
    for(auto& [id,p] : w.peds) if(p.record==h.lo) return {id};
    if(!w.spawns || (w.far && !w.told[h.lo])) return {};
    if(w.spawn_at<0) { w.spawn_at=g_time+.5; return {}; }
    if(g_time<w.spawn_at) return {};
    w.spawn_at=-1; fakeworld::Body b; b.record=h.lo; b.model=h.lo-100; b.guns=w.owned[h.lo]; if(w.record_wears.count(h.lo)) b.wears=w.record_wears[h.lo]; b.parts=16; b.base=w.base; b.times=w.times; b.health=int(b.base*b.times); w.peds[++w.next]=b; return {w.next};
   }
   return {};
  } else if constexpr(std::is_same_v<T,uint32_t>) { return hash==WEAPON::GET_PED_AMMO_TYPE_FROM_WEAPON ? weapon+100 : hash==WEAPON::_GET_DEFAULT_UNARMED_WEAPON_HASH ? 7u : 0; }
  else if constexpr(std::is_same_v<T,int32_t>) return hash==0x5649534547495631ull || hash==WEAPON::_GIVE_WEAPON_TO_PED_WITH_OPTIONS ? ++w.given :
    hash==WEAPON::GET_PED_AMMO_BY_TYPE ? (has && it->second.guns.count(weapon-100) ? it->second.guns[weapon-100] : 0) : hash==ENTITY::GET_ENTITY_MAX_HEALTH ? (has ? int(it->second.base*it->second.times) : 0) : has ? it->second.health : 0;
  else if constexpr(std::is_same_v<T,uint64_t>) return has ? it->second.model : 0;
  else if constexpr(std::is_same_v<T,float>) return hash==ENTITY::GET_ENTITY_SPEED ? w.speed : 0.f;
  else if constexpr(std::is_same_v<T,vise::Vec3>) return {0,0,has ? it->second.z : 0};
  else return T{};
 }
 void invoke_void(uint64_t hash,int32_t coll) { if(hash==vise::natives::MISC::_RELEASE_OUTFIT_COLLECTION) w.colls.erase(coll); }
 template<class... A> void invoke_void(uint64_t hash,vise::NativeHandle h,A... a) {
  using namespace vise::natives;
  if(hash==PLAYER::_SET_PARTNER_PLAYER_PED) { w.partner_set=w.partner=h.lo; return; }
  if(hash==PERSCHAR::_FLAG_PERSCHAR_FOR_DESPAWN) { ++w.flags; if(w.flag) for(auto i=w.peds.begin();i!=w.peds.end();++i) if(i->second.record==h.lo && i->first!=w.you) { if(w.partner==i->first) w.partner=0; w.peds.erase(i); ++w.removed; break; } return; }
  if(hash==PERSCHAR::_SET_PERSCHAR_POSITION) { w.told[h.lo]=true; return; }
  if(hash==WEAPON::_DISABLE_WEAPON_SELECTION_FOR_PED) { w.no_choice[h.lo]=true; return; }
  if(hash==WEAPON::_ENABLE_WEAPON_SELECTION_FOR_PED) { w.no_choice.erase(h.lo); return; }
  if(hash==WEAPON::SET_CURRENT_PED_WEAPON) { ++w.fists; w.armed=false; return; }
  auto it=w.peds.find(h.lo); if(it==w.peds.end()) return;
  if constexpr(sizeof...(A)>0) { auto on=[](auto v,auto...) { return v; }(a...); if constexpr(std::is_same_v<decltype(on),bool>) if(hash==ENTITY::SET_ENTITY_INVINCIBLE) it->second.safe=on; }
  if(hash==TASK::CLEAR_PED_TASKS_IMMEDIATELY || hash==ENTITY::SET_ENTITY_COORDS_NO_OFFSET) it->second.car=0;
  if constexpr(sizeof...(A)==2) if(hash==PED::SET_PED_INTO_VEHICLE) { [&](auto car,auto seat) { if constexpr(std::is_same_v<decltype(car),vise::NativeHandle>) { for(auto& [id,p] : w.peds) if(p.car==car.lo && p.seat==int(seat)) return; it->second.car=car.lo; it->second.seat=int(seat); } }(a...); return; }
  if constexpr(sizeof...(A)==3) if(hash==ENTITY::SET_ENTITY_COLLISION) { auto on=[](auto v,auto...) { return v; }(a...); if constexpr(std::is_same_v<decltype(on),bool>) it->second.solid=on; }
  if constexpr(sizeof...(A)==3) if(hash==WEAPON::SET_PED_AMMO_BY_TYPE) { [&](auto type,auto n,auto) { if constexpr(std::is_convertible_v<decltype(type),uint32_t> && std::is_convertible_v<decltype(n),int>) it->second.guns[uint32_t(type)-100]=int(n); }(a...); return; }
  // (the user saw a body at alpha 0: only the visibility switch hides one)
  if constexpr(sizeof...(A)>0) { auto on=[](auto v,auto...) { return v; }(a...); if constexpr(std::is_same_v<decltype(on),bool>) if(hash==ENTITY::SET_ENTITY_VISIBLE) it->second.hidden=!on;
   if constexpr(std::is_same_v<decltype(on),vise::Vec3>) if(hash==ENTITY::SET_ENTITY_COORDS_NO_OFFSET) { if(w.drags && h.lo==11) w.peds[w.drags].z+=on.z-it->second.z; it->second.z=on.z; } }
  if constexpr(sizeof...(A)>0) { auto first=[](auto v,auto...) { return v; }(a...); if constexpr(std::is_same_v<decltype(first),int>) { if(hash==ENTITY::SET_ENTITY_HEALTH) it->second.health=first; if(hash==PED::SET_PED_MAX_HEALTH) it->second.base=first; } }
  if(hash==PED::CLEAR_PED_BLOOD_DAMAGE) ++it->second.washed;
 }
} g_inv;
bool bleeding=false; int aftermaths=0; bool last_alive=false,last_you=false;
bool is_bleeding(const vise::NativeHandle&) { return bleeding; }
void queue_aftermath(const vise::NativeHandle&,uint64_t,bool,bool alive,bool you=false) { ++aftermaths; last_alive=alive; last_you=you; }
uint64_t marked=0; void mark_cut(uint32_t,uint64_t limbs) { marked|=limbs; }
float pushed=0;
namespace game { enum { Head=0,LHand=3,LForearm=4,LUpperArm=5,RHand=6,RForearm=7,RUpperArm=8 }; int submit(uint32_t id,uint32_t,uint64_t limbs,const cut_push::Push& p) { pushed=p.v.x; auto it=w.peds.find(id); if(it==w.peds.end()) return 0; it->second.cut|=limbs; it->second.wears.push_back(666); return 1; } }
bool someone_has(const vise::NativeHandle& h) { return (w.other_side && h.lo==w.you) || (w.tied && h.lo==w.tied); } // a hold that shows only on the one who has you
void near_ones(const vise::NativeHandle& who,std::vector<vise::NativeHandle>& out) { for(auto& [id,p] : w.peds) if(id!=who.lo && p.z<50) out.push_back({id}); }
namespace body_double {
enum Status { Idle,Working,Done,Failed };
vise::NativeHandle of{}; double at=0; bool on=false; uint64_t body=0; bool fresh=false;
bool available() { return true; }
bool busy() { return on; }
bool cancel() { const bool was=on && !body; if(was) on=false; return was; }
void start(const vise::NativeHandle& h) { on=true; of=h; at=g_time; body=0; fresh=false; }
template<class F> void each_new(F f) { if(fresh) { fresh=false; f(vise::NativeHandle{body}); } }
Status poll(vise::NativeHandle& made) {
 if(!on) return Idle;
 if(!body && w.clones) { if(w.peds[of.lo].health<=1) { on=false; return Failed; } fakeworld::Body b=w.peds[of.lo]; b.record=0; b.car=0; b.guns.clear(); b.health=130; b.parts=16; b.lit=0; b.seen=0; b.safe=false; w.peds[body=++w.next]=b; fresh=true; if(w.grabs) w.held=true; if(w.dog_grabs) w.other_side=true; }
 if(g_time-at<.3) return Working; on=false; if(!w.clones) return Failed; made={body}; return Done; }
unsigned parts(const vise::NativeHandle& h) { return w.peds.count(h.lo) ? w.peds[h.lo].parts : 0; }
}
#include "look.hpp"
#include "player_gore.hpp"
}
int main()
{
 using namespace overkill;
 int failures=0;
 auto check=[&](bool ok,const char* t) { std::printf("%s: %s\n",ok?"PASS":"FAIL",t); if(!ok) ++failures; };
 auto reset=[] { player_gore::stop(); w={}; for(auto& k : player_gore::g_known) k={}; body_double::on=false; g_cfg={}; g_time+=1000; bleeding=false; marked=0; aftermaths=0;
  fakeworld::Body a; a.record=101; w.peds[1]=a; };
 double black=0,worst=0; int times=0; bool was_black=false; bool popped=false; bool showed_cut=false;
 auto run=[&](double s,bool loading=false) { for(double e=g_time+s;g_time<e;) { g_time+=.05; if(w.pops) for(auto& [id,p] : w.peds) if(id!=w.you) p.hidden=false; player_gore::tick(loading,w.faded);
  // (the game loads clothes only for a body in sight: the user's black screen over and over)
  for(auto& [id,p] : w.peds) if(!p.hidden && !w.naked) { p.lit+=.05; if(p.lit>.3) p.parts=25; }
  if(const bool b=player_gore::cover()>=1; b!=was_black) { was_black=b; times+=b; }
  if(w.pops && !w.peds.empty()) popped=true;
  for(auto& [id,p] : w.peds) if(id!=w.you && id!=w.partner && !p.record && !p.hidden && player_gore::cover()<1) p.seen+=.05;
  for(auto& [id,p] : w.peds) if(!p.record && p.seen>worst) worst=p.seen;
  if(w.lingers && w.peds.count(w.you) && player_gore::working() && !w.peds[w.you].safe && w.you!=1) w.peds[w.you].health=0; // something there that still kills
 if(player_gore::cover()>=1) black+=.05;
  if(!loading && w.peds.count(w.you) && w.peds[w.you].health>1 && !w.peds[w.you].car && g_time<w.solid_at) w.peds[w.you].z-=.2f; // no ground there yet
  if(!loading && w.peds.count(w.you) && w.peds[w.you].health>1 && w.peds[w.you].cut && player_gore::working() && player_gore::cover()<1) showed_cut=true; } };
 auto cut=[&](uint64_t limbs) { return player_gore::submit({w.you},true,uint32_t(w.you),0,limbs,{{5,0,1},{}},false); };
 const uint64_t hand=1ull<<3;

 reset(); player_gore::hurt({1}); run(1);
 check(w.peds.size()==2 && w.peds[11].hidden && !w.peds[11].cut,"the first wound makes one hidden, whole copy");
 check(w.peds[11].z>=100 && w.peds[1].z==0,"high above you, not beside you");
 check(cut(hand)==1 && w.peds[1].cut==hand && !w.peds[11].cut,"the cut lands on your own body, not the copy");
 check(aftermaths==1 && last_alive && last_you && marked==hand,"losing a hand alive is passed on as yours, to go down and bleed out");
 run(5); check(w.you==1 && player_gore::cover()==0,"while you are still down nothing changes and the screen stays clear");
 w.peds[1].health=0; run(6); check(w.you==1,"nor while you are dead");
 w.peds[1].health=150; black=0; run(6);
 check(w.you!=1 && w.you!=11 && w.peds[w.you].record==101 && !w.peds[w.you].cut && !w.peds[w.you].hidden,"after the respawn you end up in a fresh, whole, visible body the game knows as the character");
 check(w.peds.size()==1,"the cut body and the copy are both gone");
 check(w.peds[w.you].z==0,"and you stand where you were");
 check(w.peds[w.you].health==150,"with the health you had");
 check(black>.5 && black<8 && player_gore::cover()==0 && !showed_cut,"the screen is black throughout the change, and clear again after it");

 player_gore::hurt({w.you}); run(1); const uint64_t second=w.you; cut(1); w.peds[w.you].health=0; run(3); w.peds[w.you].health=150; run(6);
 check(w.you!=second && !w.peds[w.you].cut && w.peds[w.you].record==101 && w.peds.size()==1,"it works again on the next death");

 reset(); w.peds[1].model=2; w.peds[1].record=102; player_gore::hurt({1}); run(1); cut(hand); w.peds[1].health=0; run(3); w.peds[1].health=150; run(6);
 check(w.peds[w.you].record==102 && w.peds[w.you].model==2 && w.peds.size()==1,"and for the other character the same way");

 // the user, under the ground after a respawn: it had not loaded yet
 for(double late : {1.,3.,6.}) { reset(); player_gore::hurt({1}); run(1); cut(hand); w.peds[1].health=0; run(3); w.peds[1].health=150; w.solid_at=g_time+late; run(20);
  check(w.peds[w.you].record==101 && w.peds[w.you].z>-1.3f && w.peds[w.you].z<=0 && player_gore::cover()==0,"ground that loads late: you end up on it, not under it"); if(w.peds[w.you].z<=-1.3f) std::printf("  late %.0f: %.1f\n",late,w.peds[w.you].z); }
 reset(); player_gore::hurt({1}); run(1); cut(hand); w.peds[1].health=0; run(3); w.peds[1].health=150; w.solid_at=g_time+60; black=0; run(30); check(black<20 && player_gore::cover()==0,"ground that never loads does not keep the screen black");
 // someone has hold of you: a copy made then could take them along
 reset(); w.held=true; player_gore::hurt({1}); run(3); check(w.peds.size()==1,"no copy is made while someone has hold of you"); w.held=false; run(1.5); check(w.peds.size()==2 && w.peds[11].z>=100,"but as soon as they let go");
 reset(); w.calm=true; w.held=true; run(9); check(w.peds.size()==1,"nor however long they hold you"); w.held=false; run(2); check(w.peds.size()==1,"nor at once when nothing happened"); run(3); check(w.peds.size()==2,"that one comes in the next quiet moment");
 reset(); w.held=true; check(cut(hand)==2,"a limb lost in their hands waits"); run(2); check(!w.peds[1].cut && w.peds.size()==1,"until they let go"); w.held=false; run(1); check(w.peds[1].cut==hand && w.peds.size()==2,"and then comes off");
 reset(); player_gore::hurt({1}); w.held=true; run(2); check(w.peds.size()==1,"grabbed before the game was asked: put off"); w.held=false; run(1.5); check(w.peds.size()==2,"not dropped");
 reset(); w.grabs=true; player_gore::hurt({1}); run(2); check(w.peds.size()==2 && w.peds[11].hidden && w.peds[11].z<100,"grabbed while it is being made: hidden, but not moved"); w.held=false; run(1); check(w.peds[11].z>=100,"until they let go");
 // the user: "I got grabbed by a dog and the dog vanished like the guy who grabbed me"
 reset(); w.other_side=true; player_gore::hurt({1}); run(3); check(w.peds.size()==1,"no copy while a dog has you, though only the dog says so"); w.other_side=false; run(2); check(w.peds.size()==2 && w.peds[11].z>=100,"it comes once the dog lets go");
 reset(); w.other_side=true; player_gore::hurt({1}); run(1); w.other_side=false; run(.2); check(w.peds.size()==1,"not in the very moment it lets go"); run(1.5); check(w.peds.size()==2,"but soon after");
 reset(); w.dog_grabs=true; player_gore::hurt({1}); run(2); check(w.peds.size()==2 && w.peds[11].hidden && w.peds[11].z<100,"a dog that grabs you while it is being made: hidden, not moved"); w.other_side=false; run(1.5); check(w.peds[11].z>=100,"until the dog lets go");
 reset(); player_gore::hurt({1}); w.tied=11; run(3); check(w.peds.size()==2 && w.peds[11].hidden && w.peds[11].z<100,"a copy that came out tied to the dog is not moved either"); w.tied=0; run(1); check(w.peds[11].z>=100,"until it is free");
 reset(); w.other_side=true; check(cut(hand)==2,"a limb the dog takes waits for the copy"); run(2); check(!w.peds[1].cut,"while it has you"); w.other_side=false; run(2); check(w.peds[1].cut==hand,"and comes off after");
 // "is that why cars are vanishing?"
 reset(); w.on_car=true; player_gore::hurt({1}); run(3); check(w.peds.size()==1,"no copy while you stand on a car"); w.on_car=false; run(2); check(w.peds.size()==2 && w.peds[11].z>=100,"it comes once you are off it");
 reset(); w.getting_in=true; player_gore::hurt({1}); run(3); check(w.peds.size()==1,"none while you get into one"); w.getting_in=false; run(2); check(w.peds.size()==2,"but afterwards");
 for(int times : {1,2}) { reset(); w.peds[700]={}; w.peds[700].z=3; w.peds[700].record=900; w.drags=700; player_gore::hurt({1}); run(times*2); check(w.peds[700].z==3 && w.peds[11].hidden && w.peds[11].z<100,"whatever else goes up with the copy is put back where it was, and it is not tried again"); }
 reset(); w.peds[700]={}; w.peds[700].z=3; w.peds[700].record=900; player_gore::hurt({1}); run(3); check(w.peds[700].z==3 && w.peds[11].z>=100,"nothing tied to it: nobody else is touched");
 check(worst<=.051,"no copy is ever in sight for more than the frame it appears in");
 // the user's grenade: killed whole by the first hit
 reset(); run(1); w.peds[1].health=0; check(cut(1)<0 && !w.peds[1].cut,"killed whole with no copy: no gore"); run(3); check(w.peds.size()==1,"and never a copy of the dead");
 // the user: "take a snapshot when theyre healthy every minute or so, and block the new snapshot if theyre currently occupied"
 reset(); w.calm=true; run(2); check(w.peds.size()==1,"a quiet moment has to last a little"); run(3); check(w.peds.size()==2 && w.peds[11].hidden && w.peds[11].z>=100,"healthy and left alone: the copy is there before anything happens");
 player_gore::hurt({1}); run(200); check(w.peds.size()==2 && w.peds.count(11),"the same one stays, hurt or not, minutes later");
 w.peds[1].wears={1,2,4}; run(70); check(w.peds.size()==2 && !w.peds.count(11) && w.peds.rbegin()->second.wears==w.peds[1].wears,"other clothes: a new one within a minute or so, and the old one goes");
 reset(); w.calm=true; run(6); w.peds[1].wears={7}; w.held=true; run(90); check(w.peds.size()==2 && w.peds.count(11),"other clothes while someone has you: the old one is kept"); w.held=false; run(70); check(w.peds.size()==2 && !w.peds.count(11),"and replaced afterwards");
 for(int what=0;what<5;++what) { reset(); w.calm=true; (what==0?w.on_car:what==1?w.getting_in:what==2?w.limp:what==3?w.vehicle:w.other_side)=true; run(20); check(w.peds.size()==1,"none while you are on a car, getting in, falling, driving or held by a dog"); }
 reset(); w.calm=true; for(int i=0;i<12;++i) { w.peds[1].health-=5; run(1); } check(w.peds.size()==1,"none while you keep getting hurt"); run(20); check(w.peds.size()==1,"nor right after, wounded"); run(15); check(w.peds.size()==2,"but if there is none at all, one after half a minute of peace");
 reset(); w.calm=true; run(6); w.peds[1].wears={7}; w.peds[1].health=60; run(120); check(w.peds.count(11)==1,"wounded: the healthy one is not replaced");
 reset(); w.calm=true; run(6); w.held=true; check(cut(hand)==1 && w.peds[1].cut==hand,"with a copy waiting a limb comes off at once, even in someone's hands");
 reset(); w.calm=true; run(6); w.on_car=true; w.peds[1].health=0; check(cut(hand)==1,"and when the hit on a car kills you");
 w.peds[1].health=0; check(cut(127)==1 && w.peds[1].cut==127,"so a grenade that kills at once blows you up at once");
 w.lingers=true; run(3); w.armed=false; w.peds[1].health=150; run(6);
 check(w.you!=1 && w.peds[w.you].record==101 && w.peds[w.you].health==150 && !w.peds[w.you].cut && w.peds.size()==1,"and you come back whole and alive, even where something still kills"); w.lingers=false;
 run(1); check(!w.peds[w.you].safe,"but you can be hurt again afterwards");
 reset(); player_gore::hurt({1}); run(.05); w.peds[1].health=0; check(cut(1)==2,"killed while the copy is being made: the cut waits a moment"); pushed=0; run(1); check(pushed==5,"and the limb still goes the way it was hit, once the copy is there"); check(w.peds[1].cut==1 && !w.peds[11].cut,"then it is made, and the copy is whole");
 reset(); player_gore::hurt({1}); run(1); cut(hand); w.peds[1].health=0; run(3); w.flag=false; w.peds[1].health=150; run(20);
 check(w.you==11 && w.peds[1].hidden && !w.peds[11].safe && player_gore::cover()==0,"if the old body cannot be removed at all you stay in the copy, the old one hidden");
 reset(); w.clones=false; cut(1); run(10); check(!w.peds[1].cut,"no copy, no cut: you are never left torn");

 reset(); player_gore::hurt({1}); run(1); cut(hand); w.peds[1].health=0; run(3); w.spawns=false; w.peds[1].health=150; run(25);
 check(w.you==11 && w.peds.size()==1 && !w.peds[11].cut && !w.peds[11].hidden && player_gore::cover()==0 && w.peds[11].z==0,"if the game makes no fresh body you stay in the whole copy, on the ground");
 reset(); player_gore::hurt({1}); run(1); cut(hand); w.peds[1].health=0; run(3); w.refuse=true; w.peds[1].health=150; black=0; run(20);
 check(w.you==1 && player_gore::cover()==0 && black<3,"if the game refuses the move the screen clears and is not blacked out over and over");
 w.refuse=false; run(20); check(w.you!=1 && !w.peds[w.you].cut && w.peds.size()==1,"and it is tried again later");

 reset(); player_gore::hurt({1}); run(1); check(w.peds.size()==2,"a copy waits"); run(61); check(w.peds.size()==2 && w.you==1,"and keeps waiting"); g_cfg.player_gore=0; run(1); check(w.peds.size()==1,"it goes when gore on you is switched off");
 reset(); g_cfg.player_gore=0; player_gore::hurt({1}); run(1); check(w.peds.size()==1 && cut(1)<0 && !w.peds[1].cut,"switched off: no copies and no cuts");
 reset(); player_gore::hurt({1}); run(1); cut(hand); w.peds[1].health=0; run(3); w.peds[1].health=150; w.peds[1].car=500; w.peds[1].seat=-1; run(8);
 { const auto& p=w.peds[w.you]; check(w.you!=1 && p.record==101 && !p.cut && p.car==500 && p.seat==-1 && p.solid && w.peds.size()==1 && player_gore::cover()==0,"respawned at the wheel of a car: the new body has that seat"); }
 for(int late : {0,1,2}) { reset(); player_gore::hurt({1}); run(1); cut(hand); w.peds[1].health=0; run(3); w.peds[1].health=150; w.faded=late==2; run(late==2 ? 2 : .4);
  { fakeworld::Body d; d.model=2; d.record=102; d.car=500; d.seat=-1; w.peds[80]=d; w.partner=80; } w.peds[1].car=500; w.peds[1].seat=0; w.faded=false; if(late==1) w.spawns=false; run(late==1 ? 25 : 8);
  if(late==1) { check(w.peds[w.you].record==0 && w.peds[w.you].car==500 && w.peds[w.you].solid,"no fresh body: the copy has the seat"); w.speed=9; w.spawns=true; run(3); check(w.peds[w.you].record==0,"not changed while driving"); w.speed=0; run(6); }
  const auto& p=w.peds[w.you]; check(w.you!=1 && p.record==101 && p.car==500 && p.seat==0 && p.solid && !p.cut && w.peds[80].car==500 && w.peds.size()==2 && player_gore::cover()==0,
   late==0 ? "put in the passenger seat a moment after you are up: the same, and the driver stays" : late==1 ? "and once stopped the real body takes it over" : "put there while the game fades: the same"); }
 reset(); player_gore::hurt({1}); run(1); cut(hand); run(1); run(1,true); run(6); check(w.you!=1 && !w.peds[w.you].cut,"loading the game with a limb missing gives you a whole body");

 // weapons, and copies the game shows again
 // (as in the game: weapons belong to the character, a body made for them has them, a copy has none)
 reset(); w.owned[101]={{71,40},{73,3}}; w.peds[1].guns=w.owned[101]; player_gore::hurt({1}); run(1); check(w.peds[11].guns.empty(),"a copy has no weapons of yours"); cut(hand); w.peds[1].health=0; run(3); w.peds[1].health=150; run(12);
 check(w.you!=1 && w.peds[w.you].guns==w.owned[101],"the fresh body has the character's own weapons and ammunition");
 check(w.given==0,"and none is ever handed out");
 // the user's respawn without weapons: the game made no body in time, far from where they died
 reset(); w.far=true; w.owned[101]={{71,40}}; w.peds[1].guns=w.owned[101]; player_gore::hurt({1}); run(1); cut(hand); w.peds[1].health=0; run(3); w.peds[1].health=150; run(8);
 check(w.peds[w.you].record==101 && w.peds[w.you].guns==w.owned[101],"respawning far away: the game is told where you are, and makes the body there");
 reset(); w.spawns=false; w.owned[101]={{71,40}}; w.peds[1].guns=w.owned[101]; player_gore::hurt({1}); run(1); cut(hand); w.peds[1].health=0; run(3); w.peds[1].health=150; run(25);
 check(w.you==11 && player_gore::cover()==0,"if it still does not come you can play on in the copy");
 w.peds[11].health=90; w.peds[11].car=500; w.peds[11].seat=-1; w.speed=9; w.spawns=true; run(3); check(w.you==11,"nothing changes while you drive"); w.peds[11].car=0; w.speed=0; black=0; showed_cut=false; run(5);
 check(w.peds[w.you].record==101 && w.peds[w.you].guns==w.owned[101] && w.peds.size()==1 && w.peds[w.you].health==90 && w.peds[w.you].z==0,"and as soon as it is there you are in it, with your own weapons and the same health");
 check(black>.1 && black<3 && player_gore::cover()==0 && !w.peds[w.you].safe,"behind a short black screen");
 reset(); w.spawns=false; player_gore::hurt({1}); run(1); cut(hand); w.peds[1].health=0; run(3); w.peds[1].health=150; run(25); { fakeworld::Body o; o.record=102; o.model=2; w.peds[70]=o; w.you=70; } w.spawns=true; run(5);
 check(w.you==70 && w.peds.count(70),"it does not pull you out of someone else you switched to");
 reset(); w.spawns=false; w.owned[101]={{71,40}}; w.peds[1].guns=w.owned[101]; player_gore::hurt({1}); run(1); cut(hand); w.peds[1].health=0; run(3); w.peds[1].health=150; run(25);
 check(w.you==11 && w.given==0 && w.owned[101].size()==1,"not even when you have to stay in the copy: what you own is untouched");
 reset(); worst=0; w.pops=true; player_gore::hurt({1}); run(20); check(popped && worst<=.051 && w.peds.size()==2,"a copy the game shows again is hidden at once");
 // the user's eight Lucias: another mod moves you between bodies the game does not know, the real one stays behind
 reset(); player_gore::hurt({1}); run(1); { fakeworld::Body o; w.peds[60]=o; w.you=60; } run(2); check(w.peds.size()==2,"the copy of a body you left is cleared");
 player_gore::hurt({60}); run(1); cut(hand); w.peds[60].health=0; run(3); w.peds[60].health=150; run(8);
 check(w.peds[w.you].record==101 && w.you!=1 && w.peds.size()==1 && !w.peds[w.you].cut,"and one death later there is one of you again, the real one");
 // the user's black screen that came back again and again
 for(int ride : {0,1}) { reset(); w.owned[101]={{71,40}}; player_gore::hurt({1}); run(1); check(w.peds[11].parts==16,"a hidden copy is not dressed yet"); cut(hand); w.peds[1].health=0; run(3); w.peds[1].health=150; if(ride) { w.peds[1].car=500; w.peds[1].seat=-1; } times=0; showed_cut=false; run(60);
  check(times==1 && w.peds[w.you].record==101 && w.peds[w.you].parts==25 && w.peds.size()==1 && !showed_cut,ride ? "in a car: one black screen, and you are in the real, dressed body" : "one black screen, and you are in the real, dressed body"); }
 reset(); w.naked=true; player_gore::hurt({1}); run(1); cut(hand); w.peds[1].health=0; run(3); w.peds[1].health=150; times=0; black=0; run(120);
 check(times==1 && black<20 && w.peds[w.you].record==101 && w.peds.size()==1,"a body that never counts as dressed is taken all the same: still one black screen");
 reset(); w.spawns=false; player_gore::hurt({1}); run(1); cut(hand); w.peds[1].health=0; run(3); w.peds[1].health=150; times=0; run(120); check(times==1 && w.you==11,"no real body at all: one black screen, then you play on");
 // hands: the user could draw another gun with the hand that had just been shot off
 { const uint64_t right=1ull<<6;
  reset(); player_gore::hurt({1}); run(1); w.armed=true; cut(right); run(.2); check(w.no_choice.count(1) && w.fists==1 && !w.armed,"without the right hand no weapon stays out and none can be chosen");
  w.armed=true; run(.3); check(!w.armed,"and one that comes out anyway goes away again");
  w.peds[1].health=0; run(1); check(w.no_choice.empty(),"dead: the block is lifted, the next body must not have it");
  w.peds[1].health=150; run(8); w.armed=true; run(1); check(w.armed && w.no_choice.empty() && w.you!=1,"the fresh body uses weapons as ever");
  reset(); player_gore::hurt({1}); run(1); w.armed=true; cut(hand); run(.5); check(w.armed && w.no_choice.empty(),"without the left hand a pistol stays");
  w.two_hands=true; run(.5); check(!w.armed && w.no_choice.empty(),"what takes both hands does not");
  reset(); player_gore::hurt({1}); run(1); cut(1ull<<12); w.armed=true; run(.5); check(w.armed,"a lost foot takes no weapon");
  reset(); player_gore::hurt({1}); run(1); cut(right); run(.2); player_gore::stop(); check(w.no_choice.empty(),"stopping the plugin lifts the block"); }
 reset(); g_cfg.enabled=false; check(player_gore::mode()==player_gore::Off,"no gore bodies are made with dismemberment off"); player_gore::hurt({1}); run(1); check(w.peds.size()==1,"nor a hidden copy");
 // the companion
 auto with=[&] { reset(); fakeworld::Body b; b.model=2; b.record=102; w.peds[2]=b; w.partner=2; };
 auto hit=[&](uint64_t limbs) { return player_gore::submit({2},false,2,0,limbs,{{5,0,1},{}},false); };
 with(); check(hit(hand)==1 && w.peds[2].cut==hand && w.peds.size()==2 && last_you,"your companion is cut at once, with no copy");
 run(15); check(w.peds.count(2)==1,"and left alone while down and bleeding, or in view");
 w.peds[2].health=0; run(5); w.peds[2].health=100; run(5);
 check(!w.peds.count(2) && w.partner && w.peds[w.partner].record==102 && !w.peds[w.partner].cut && w.partner_set==w.partner && w.peds.size()==2 && w.you==1,"up again after dying, they get a fresh body and are your companion again");
 with(); hit(1); w.peds[2].health=0; run(5); w.screen=false; run(8); check(!w.peds.count(2) && w.peds.size()==2,"dead and out of sight for a while: the same");
 with(); hit(hand); run(1); run(1,true); run(5); check(!w.peds.count(2) && w.peds.size()==2 && !w.peds[w.partner].cut,"after a load they are back whole");
 with(); hit(hand); w.peds.erase(2); w.partner=0; run(5); fakeworld::Body n; n.record=102; n.model=2; w.peds[50]=n; w.partner=50; run(5);
 check(w.peds.count(50)==1 && w.removed==0,"a companion the game has already replaced is left alone");
 with(); hit(hand); w.partner=1; w.you=2; w.peds[2].health=0; run(3); w.peds[2].health=150; run(12);
 check(w.peds[w.you].record==102 && !w.peds[w.you].cut && w.peds.count(1)==1 && w.peds.size()==2,"playing as the cut companion: a copy is made just for the move");
 with(); w.peds[2].record=0; check(hit(1)<0 && !w.peds[2].cut,"someone the game has no record of is left whole");
 // the user's tattoos: worn, but not in the game's own record of the character
 { using Pieces=std::vector<uint64_t>; const Pieces mine{1,2,3,77,78};
  auto die=[&](double after=8) { player_gore::hurt({w.you}); run(1); cut(hand); w.peds[w.you].health=0; run(3); w.peds[w.you].health=150; run(after); };
  auto sorted=[](Pieces p) { std::sort(p.begin(),p.end()); return p; };
  auto tattooed=[&] { reset(); w.record_wears[101]={1,2,3}; w.record_wears[102]={4,5}; w.peds[1].wears=mine; };
  tattooed(); times=0; showed_cut=false; die(); check(w.peds[w.you].record==101 && w.peds[w.you].wears==mine && w.puts==1,"the fresh body gets your tattoos, and nothing of the gore");
  check(times==1 && !showed_cut && w.peds.size()==1 && player_gore::cover()==0,"behind the one black screen");
  die(); check(w.peds[w.you].wears==mine && w.puts==2 && w.colls.size()==1,"the next respawn too, and no outfit is left lying about");
  w.peds[w.you].wears={8,9}; die(); check(w.peds[w.you].wears==Pieces({8,9}),"changed clothes since: those");
  tattooed(); w.record_wears[101]=mine; die(); check(w.puts==0 && w.peds[w.you].wears==mine,"a fresh body that has everything already is left as it is");
  tattooed(); w.loader=false; die(); check(w.peds[w.you].record==101 && w.puts==0 && player_gore::cover()==0,"no way to load a look: the fresh body as the game made it");
  tattooed(); w.loads=false; times=0; black=0; die(25); check(w.peds[w.you].record==101 && times==1 && black<20 && player_gore::cover()==0,"a look that never loads does not keep the screen black");
  tattooed(); w.spawns=false; die(25); check(w.you==11 && sorted(w.peds[w.you].wears)==mine,"staying in the copy you have them too");
  w.spawns=true; run(12); check(w.peds[w.you].record==101 && w.peds[w.you].wears==mine,"and in the real body that comes late");
  tattooed(); w.peds[1].car=500; w.peds[1].seat=-1; player_gore::hurt({1}); w.peds[1].car=0; player_gore::hurt({1}); run(1); cut(hand); w.peds[1].health=0; run(3); w.peds[1].health=150; w.peds[1].car=500; run(9);
  check(w.peds[w.you].wears==mine && w.peds[w.you].car==500,"in a car as well");
  tattooed(); player_gore::hurt({1}); run(1); cut(hand); run(1); for(auto& [n,c] : w.colls) c={6,6,6}; run(1,true); run(8); check(w.peds[w.you].record==101 && w.peds[w.you].wears==Pieces({1,2,3}),"after a load an outfit that is no longer yours is not used");
  tattooed(); player_gore::hurt({1}); run(1); cut(hand); run(1); run(1,true); run(8); check(w.peds[w.you].wears==mine,"one that still is, is");
  with(); w.record_wears[102]={4,5}; w.peds[2].wears={4,5,55}; hit(hand); w.peds[2].health=0; run(5); w.peds[2].health=100; run(8); check(w.peds[w.partner].record==102 && w.peds[w.partner].wears==Pieces({4,5,55}),"your companion keeps theirs");
  player_gore::stop(); check(w.colls.empty(),"stopping the plugin lets the noted outfits go"); }
 { // the maximum the game multiplies: half for one of the two
  auto half=[&](int health) { reset(); w.base=100; w.times=.5; auto& me=w.peds[1]; me.base=100; me.times=.5; me.health=50; for(int i=0;i<3;++i) { player_gore::hurt({w.you}); run(1); cut(hand); w.peds[w.you].health=0; run(3); w.peds[w.you].health=health; run(8); } };
  half(50); check(w.peds[w.you].record==101 && w.peds[w.you].base*w.peds[w.you].times==50 && w.peds[w.you].health==50,"three respawns in a row leave your maximum health as it was"); check(!w.peds[w.you].washed,"cleaning is left to the game");
  half(20); check(w.peds[w.you].health==20,"hurt, you stay as hurt as you were"); w.base=150; w.times=1; }
 return failures?1:0;
}
