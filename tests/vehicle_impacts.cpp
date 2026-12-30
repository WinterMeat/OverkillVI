// Replay crashes through the real script adapter; only the native boundary is fake.
#include "impact_rules.hpp"
#include "include/vise_natives.hpp"
#include <cstdint>
#include <cstdio>
#include <vector>
#include <tuple>
#include <type_traits>
#include <cmath>
namespace vise {
struct NativeHandle { uint64_t lo=0, hi=0; bool valid() const { return lo || hi; } };
struct Vec3 { float x=0,y=0,z=0; };
namespace game {
struct Player { template<class T> static Player local(T&) { return {}; } NativeHandle ped_handle() { return {1}; } };
struct Protagonist { template<class T> Protagonist(T&) {} NativeHandle get_partner_ped() { return {3}; } };
}
}
constexpr int VISE_LOG_INFO=0,VISE_LOG_WARN=1;
template<class... T> void logf(int,const char*,T...) {}
namespace overkill {
struct Config { bool log=false,world_impact_damage=true,exit_momentum=true; float impact_min_speed=8,occupant_impact_strength=.35f,world_impact_strength=1; } g_cfg;
double g_time=1,g_settle_until=0;
struct Fake { bool inside=true,collided=false,ped_collided=false,ragdoll=false,struck=false; int exit_requests=0,flag_writes=0,pushes=0,damage_calls=0,damage=0,health=200; float body=1000,scale=1; vise::Vec3 car{25,0,0},ped{25,0,0}; } fake;
uint32_t joaat32(const char*) { return 0; }
bool spared(vise::NativeHandle,vise::NativeHandle,vise::NativeHandle,bool=true,const char* =nullptr) { return false; }
struct Invoker {
 template<class T,class... A> T call(uint64_t hash,A... a) {
  using namespace vise::natives;
  uint64_t entity=0;
  if constexpr(sizeof...(A)>0) {
   auto args=std::tuple<A...>(a...);
   if constexpr(std::is_same_v<std::tuple_element_t<0,decltype(args)>,vise::NativeHandle>) entity=std::get<0>(args).lo;
  }
  if constexpr(std::is_same_v<T,bool>) {
   if(hash==PED::IS_PED_SITTING_IN_ANY_VEHICLE) return fake.inside;
   if(hash==PED::IS_PED_RAGDOLL) return fake.ragdoll;
   if(hash==ENTITY::HAS_ENTITY_BEEN_DAMAGED_BY_ANY_VEHICLE) return fake.struck;
   if(hash==ENTITY::HAS_ENTITY_COLLIDED_WITH_ANYTHING) return entity==2 ? fake.collided : fake.ped_collided;
   return hash==PED::IS_PED_HUMAN;
  } else if constexpr(std::is_same_v<T,vise::NativeHandle>) return fake.inside ? vise::NativeHandle{2} : vise::NativeHandle{};
  else if constexpr(std::is_same_v<T,vise::Vec3>) {
   if(hash==ENTITY::GET_ENTITY_COORDS) return {0,0,1};
   return entity==2 ? fake.car : fake.ped;
  } else if constexpr(std::is_same_v<T,float>) return fake.body;
  else return T(hash==ENTITY::GET_ENTITY_HEALTH ? fake.health : 200);
 }
 template<class... A> bool invoke_void(uint64_t hash,A... a) {
  using namespace vise::natives;
  if(hash==TASK::TASK_LEAVE_VEHICLE) ++fake.exit_requests;
  if(hash==PED::SET_PED_CONFIG_FLAG) ++fake.flag_writes;
  if constexpr(sizeof...(A)>=2) {
   if(hash==PED::APPLY_DAMAGE_TO_PED) { ++fake.damage_calls; auto args=std::tuple<A...>(a...);
    if constexpr(std::is_same_v<std::tuple_element_t<1,decltype(args)>,int32_t>) fake.damage+=std::get<1>(args); }
  }
  if constexpr(sizeof...(A)==2) {
   auto args=std::tuple<A...>(a...);
   if constexpr(std::is_same_v<std::tuple_element_t<1,decltype(args)>,vise::Vec3>)
    if(hash==ENTITY::SET_ENTITY_VELOCITY) { ++fake.pushes; fake.ped=std::get<1>(args); }
  }
  return true;
 }
} g_inv;
namespace slowmo { void read_scale(float& v) { v=fake.scale; } }
namespace game {
struct Pool { uintptr_t storage=4096; uint32_t capacity=1,stride=1; };
bool read_pool(Pool&) { return true; }
bool pool_id(Pool&,uint32_t,uint32_t& id) { id=1; return true; }
bool to_handle(void*,vise::NativeHandle& h) { h={1}; return true; }
}
#include "vehicle_impacts.hpp"
}
int main() {
 using namespace overkill;
 int failures=0;
 auto check=[&](bool ok,const char* name) { std::printf("%s: %s\n",ok?"PASS":"FAIL",name); if(!ok) ++failures; };
 auto reset=[&](float speed) { vehicle_impacts::clear(); vehicle_impacts::previous_scale=1; fake={}; fake.car={speed,0,0}; fake.ped=fake.car; g_cfg={}; g_time=1; vehicle_impacts::tick(); };
 auto crash=[&](float after) { g_time+=.1; fake.car={after,0,0}; fake.collided=true; fake.body-=100; vehicle_impacts::tick(); };
 using Event=vehicle_impacts::Event;
 auto step=[&] { g_time+=.1; vehicle_impacts::tick(); };
 reset(25); crash(0); const int inside=fake.damage;
 check(inside>0 && vehicle_impacts::event_for(0)==Event::Occupant,"a hard crash hurts the person inside as an occupant");
 // the game throws them out: a ragdoll outside at speed, then a wall
 auto thrown=[&] { fake.inside=false; fake.ragdoll=true; fake.ped={25,0,0}; step(); };
 auto wall=[&] { fake.ped={0,0,0}; fake.ped_collided=true; step(); };
 reset(25); thrown(); check(fake.damage==0 && fake.pushes==0,"the game's own windscreen launch is left alone");
 wall(); const int outside=fake.damage;
 check(outside>inside && vehicle_impacts::event_for(0)==Event::World,"the same speed hurts more outside the car than inside");
 reset(25); crash(0); thrown(); const int before=fake.damage; wall();
 check(fake.damage>before,"hitting a wall right after the crash is not swallowed by the crash cooldown");
 reset(25); thrown(); fake.struck=true; wall();
 check(vehicle_impacts::event_for(0)==Event::VehicleStrike,"being hit by a car outside counts as a car strike");
 reset(25); g_cfg.occupant_impact_strength=0; crash(0); check(fake.damage==0,"0% inside adds no injury in a crash");
 reset(25); g_cfg.world_impact_damage=false; thrown(); wall(); check(fake.damage==0,"outside injuries can be turned off");
 reset(3); crash(0); check(fake.damage==0,"a parking bump adds no injury");
 reset(25); fake.car={0,0,0}; step(); check(fake.damage==0,"braking adds no injury");
 reset(0); crash(20); check(fake.damage>0,"a hard hit on a parked car hurts the person inside");
 reset(25); fake.health=0; crash(0);
 check(vehicle_impacts::event_for(0)==Event::Occupant,"a crash that kills still counts as a crash");
 reset(25); fake.health=20; crash(0); check(fake.damage==0,"damage the game already did is not added again");
 reset(25); fake.inside=false; fake.ped={0,0,0}; step(); step();
 check(fake.pushes==1 && fake.ped.x==25,"getting out of a moving car keeps its speed, once");
 reset(25); crash(0); thrown(); wall();
 check(fake.exit_requests==0 && fake.flag_writes==0,"Overkill never throws anyone out or changes the game's seatbelt flag");
 return failures?1:0;
}
