// Who has hold of you, asked from the other side: a dog's grab may show only on the dog.
#include "include/vise_natives.hpp"
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <map>
#include <type_traits>
#include <vector>
namespace vise {
struct NativeHandle { uint64_t lo=0,hi=0; bool valid() const { return lo || hi; } };
struct Vec3 { float x=0,y=0,z=0; };
}
struct Ped { float x=0; int health=100; bool grappling=false; uint64_t other=0; bool attacking=false; bool exists=true; };
std::map<uint64_t,Ped> world;
int asked=0;
namespace overkill {
struct Invoker {
 template<class T,class... A> T call(uint64_t hash,vise::NativeHandle h,A...) {
  using namespace vise::natives; ++asked; const Ped& p=world[h.lo];
  if constexpr(std::is_same_v<T,bool>) return hash==ENTITY::DOES_ENTITY_EXIST ? p.exists : hash==PED::GET_PED_IS_GRAPPLING ? p.grappling : hash==PED::IS_PED_PERFORMING_MELEE_ACTION ? p.attacking : false;
  else if constexpr(std::is_same_v<T,int32_t>) return p.health;
  else if constexpr(std::is_same_v<T,vise::NativeHandle>) return {p.other};
  else return T{p.x,0,0};
 }
 template<class T> T call(uint64_t,vise::Vec3 at,float r,uint64_t,int32_t) { if constexpr(std::is_same_v<T,vise::NativeHandle>) { for(uint64_t id : {50,51}) if(world.count(id) && std::fabs(world[id].x-at.x)<=r) return {id}; } return T{}; }
} g_inv;
double g_time=10;
struct Grip { vise::NativeHandle by{}; double grabbed=0; bool shook=false; };
struct Tracked { uint32_t id=0; vise::NativeHandle self{}; bool animal=false; Grip grip; };
std::vector<Tracked> g_peds;
namespace player_gore { bool spare(const vise::NativeHandle& h) { return h.lo==9; } }
#include "holds_under_test.hpp"
}
int main()
{
 using namespace overkill;
 int failures=0;
 auto check=[&](bool ok,const char* t) { std::printf("%s: %s\n",ok?"PASS":"FAIL",t); if(!ok) ++failures; };
 auto reset=[](Ped other,bool animal,uint64_t id=2) { world.clear(); world[1]={}; world[id]=other; g_peds={{1,{1},false,{}},{uint32_t(id),{id},animal,{}}}; g_time+=1; };
 const vise::NativeHandle you{1};
 reset({1,100,false,0,false},true); check(!someone_has(you),"a dog standing next to you has no hold of you");
 reset({1,100,true,1,false},true); check(someone_has(you),"a dog whose grab shows only on the dog has");
 reset({1,100,true,1,false},false); check(someone_has(you),"and so has a man");
 reset({1,100,true,3,false},true); check(!someone_has(you),"a dog that has someone else does not count");
 reset({2,100,false,0,true},true); check(someone_has(you),"a dog at you, about to grab, counts");
 reset({20,100,false,0,true},true); check(!someone_has(you),"one attacking further off does not");
 reset({2,0,false,0,true},true); check(!someone_has(you),"nor a dead one");
 reset({2,100,false,0,true},false); check(!someone_has(you),"nor a man who only throws punches");
 reset({1,100,true,1,true,false},true); check(!someone_has(you),"nor one that is gone");
 reset({1,100,true,1,false},true,9); check(!someone_has(you),"nor your own hidden copy");
 reset({30},true); g_peds[0].grip={{2},5,false}; check(someone_has(you),"jaws the mod is already watching on you count");
 reset({1,100,true,1},true); someone_has(you); asked=0; check(someone_has(you) && asked==0,"asked twice in a frame: looked up once"); world[2].grappling=false; g_time+=.06; check(!someone_has(you),"and again a moment later");
 // what is around you when the copy is moved
 reset({3},true); world[9]={1}; g_peds.push_back({9,{9},false,{}}); world[4]={30}; g_peds.push_back({4,{4},false,{}}); world[50]={2}; world[51]={-9};
 std::vector<vise::NativeHandle> around; near_ones(you,around); auto has=[&](uint64_t id) { int n=0; for(auto& h : around) n+=h.lo==id; return n; };
 check(has(2)==1,"the dog next to you is watched"); check(has(50)==1 && has(51)==1,"so are the cars around you, each once"); check(!has(1) && !has(9) && !has(4),"not you, your copy or someone far off");
 return failures!=0;
}
