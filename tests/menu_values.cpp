// The real sliders and lists of the menu, and the real code that makes and updates the rows, against a fake menu.
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>
#include <utility>
#include <vector>
#define VISE_CALL
using vise_status_t=int;
constexpr int kTuneParts=8,kPresets=5,TpTorso=7,kWeaponCount=5;
enum { TPistol, TRifle, TVehicle, TCrash, TWorld, TAnimal, TOther, kTypes };
enum { ModeSimple, ModeType, ModeWeapon };
enum { IniAsk, IniAlways, IniOff };
constexpr float kNever=2.f;
constexpr const char* kTypeNames[kTypes]={"Pistols","Rifles","Cars","Crashes","Impacts","Animals","Other"};
constexpr struct { const char* name; int type; } kWeapons[kWeaponCount]={{"A",TPistol},{"B",TRifle},{"C",TPistol},{"D",TRifle},{"E",TPistol}};
int listed_type(int w) { return kWeapons[w].type; }
struct { bool your_tuning=true,enabled=true,animals=true,world_impact_damage=true,exit_momentum=true,dying=true,kill_cam=true,wounds=true,blood_pools=true,log=false,cam_under_other=true,fatal_cuts=true;
 float cam_chance[5]{85,100,60,85,50},cam_seconds[5]{1.5f,1.5f,1.5f,1.5f,1.5f},survive_small=100,survive_large=0,your_bleed=0,bleed_seconds=20,killcam_range=60,slowmo_cooldown=3,adv_long_from=100,adv_long_hold=.45f,adv_freeze=.8f,adv_fly_speed=1,
  impact_min_speed=5,world_impact_strength=1,occupant_impact_strength=.35f,slowmo_speed=.2f;
 bool cam_on[5]{},cam_adv[5]{}; int cam_approach[5]{},player_gore=2,body_seconds=0,gore_seconds=0,max_bodies=0,ini_changes=0; } g_cfg;
bool g_ini_pending=false;
struct Tune { bool own=false,cut=true; float need[kTuneParts]{.5f,.1f,.2f,.35f,.1f,.2f,.35f,.5f}; float chance=1,fall_from=0,fall_to=0,fall_min=1; };
bool impact_type(int t) { return t==TVehicle||t==TCrash||t==TWorld; }
Tune impact_defaults[kTypes];
const Tune& impact_default(int t) { return impact_defaults[t]; }
struct Tuning { int mode=ModeWeapon; Tune simple,types[kTypes],weapons[kWeaponCount]; } g_tune,g_yours;
Tuning* g_set=&g_tune; struct OnSet { Tuning* was=g_set; explicit OnSet(Tuning* t) { g_set=t; } ~OnSet() { g_set=was; } };
const Tune& inherited(int,int) { return g_set->simple; }
namespace menu {
#include "menu_api_under_test.hpp"
#include "impact_menu_under_test.hpp"
const MenuApi* api=nullptr;
#include "menu_rows_under_test.hpp"
std::string more="x";
std::array<std::string,Count> labels() { std::array<std::string,Count> l; for(int r=0;r<Count;++r) l[r]="   Row "+std::to_string(r)+": 5%"; l[HeadInjury]="--- Extra damage ---"; if(shown_tune().fall_to<=0) l[TFallFrom].clear(); l[Guide]="Guide "+more; return l; }
const char* describe(int) { return ""; }
#include "menu_build_under_test.hpp"
}
using namespace menu;
int failures=0;
void check(bool ok,const char* what) { std::printf("%s: %s\n",ok?"PASS":"FAIL",what); failures+=!ok; }
bool near_to(float a,float b) { return std::fabs(a-b)<.001f; }
struct Made { char kind; float value; std::string label; int n; float lo=0,hi=0; };
std::vector<Made> made; int removed=0,told=0,renamed=0;
int put(Made m,uint64_t* out) { made.push_back(m); *out=made.size(); return 0; }
int main()
{
    // every slider: goes through its whole range, one step at a time, and back, without sticking or wrapping
    g_tune.mode=ModeSimple; g_tune.simple.fall_to=1000; for(Tune& x : g_yours.types) { x.own=true; x.fall_to=1000; }
    int sliders=0; bool up=true,down=true,stay=true,ends=true;
    for(int r=0;r<Count;++r) { Slide s{}; if(!slide(r,s)) continue; ++sliders; if(same_row(r)==TFallTo||same_row(r)==TFallFrom) continue;
        for(int i=0;i<2000 && slide_value(r)>s.lo+.001f;++i) { const float v=slide_value(r); slide_set(r,std::max(s.lo,v-s.step)); if(!(slide_value(r)<v)) { down=false; std::printf("stuck down %d at %f\n",r,v); break; } }
        slide_set(r,s.lo); ends&=near_to(slide_value(r),s.lo);
        for(int i=0;i<2000 && slide_value(r)<s.hi-.001f;++i) { const float v=slide_value(r); slide_set(r,std::min(s.hi,v+s.step)); if(!(slide_value(r)>v)) { up=false; std::printf("stuck up %d at %f\n",r,v); break; } }
        ends&=near_to(slide_value(r),s.hi); const float v=slide_value(r); slide_set(r,v); stay&=near_to(slide_value(r),v); }
    check(sliders==3*kTuneParts+3+6+3+1+3+1+10+2+4,"every number in the menu is a slider"); // parts, chances, distance, injuries, impacts, range, kill types, slow motion, camera
    check(up,"each goes up step by step"); check(down,"and down again, so overshooting is one press back"); check(ends,"to both ends, never round"); check(stay,"Enter on one changes nothing");
    // body parts
    g_tune.simple=Tune{}; const int head=TPartFirst,body=TPartLast;
    slide_set(head,55); check(near_to(g_tune.simple.need[0],.55f),"right makes a head come off later");
    g_tune.simple.need[0]=1; slide_set(head,105); check(g_tune.simple.need[0]==kNever && row_label(head,"      Head: comes off at 100% damage")=="      Head: never comes off","past 100 it never does, and the row says so");
    slide_set(head,100); check(near_to(g_tune.simple.need[0],1),"and back");
    g_tune.simple.need[7]=1; slide_set(body,105); check(near_to(g_tune.simple.need[7],1),"the body always has a limit");
    check(row_label(head,"      Head: comes off at 35% damage")=="      Head: damage needed (%)","otherwise the slider shows the number");
    g_tune.simple.need[0]=.33f; slide_set(head,38); check(near_to(g_tune.simple.need[0],.35f),"from a value between two steps it lands on the next one up");
    g_tune.simple.need[0]=.33f; slide_set(head,28); check(near_to(g_tune.simple.need[0],.3f),"or down");
    g_tune.simple.need[0]=.33f; slide_set(head,33); check(near_to(g_tune.simple.need[0],.33f),"and is left as it is by Enter");
    // tuning goes where it should
    g_tune.mode=ModeWeapon; sel_type=TPistol; sel_weapon=2; const Tune shared=g_tune.simple; slide_set(TChance,60);
    check(g_tune.weapons[2].own && near_to(g_tune.weapons[2].chance,.6f) && near_to(g_tune.simple.chance,shared.chance),"a slider changes the picked weapon only");
    for(Tune& x : g_tune.types) x=Tune{}; sel_impact=TCrash; slide_set(ImpactChance,20); check(g_tune.types[TCrash].own && near_to(g_tune.types[TCrash].chance,.2f) && !g_tune.types[TWorld].own,"and the picked impact only");
    // distance
    g_tune.mode=ModeSimple; g_tune.simple=Tune{}; Tune& t=g_tune.simple; slide_set(TFallTo,5); check(near_to(t.fall_to,5) && t.fall_from<t.fall_to,"distance turns on from 0");
    t.fall_to=60; t.fall_from=55; slide_set(TFallTo,55); check(near_to(t.fall_to,55) && t.fall_from<55,"full strength always ends first"); slide_set(TFallFrom,55); check(t.fall_from<t.fall_to,"whichever is moved");
    t.fall_to=5; t.fall_from=0; slide_set(TFallTo,0); check(t.fall_to==0,"and off at 0");
    g_cfg.impact_min_speed=5; slide_set(ImpactMinimum,23); check(near_to(g_cfg.impact_min_speed*3.6f,20),"km/h are kept as metres per second");
    g_cfg.fatal_cuts=false; check(kind(BleedTime)==Press,"a note is not a slider"); g_cfg.fatal_cuts=true;
    const float bleed_was=g_cfg.bleed_seconds; g_cfg.your_bleed=0; slide_set(YourBleed,5); check(near_to(g_cfg.your_bleed,5) && near_to(g_cfg.bleed_seconds,bleed_was),"your bleed-out time is set apart from everyone's"); slide_set(YourBleed,0); check(g_cfg.your_bleed==0,"and 0 is theirs again");
    // lists
    bool all=true; int lists=0; for(int r=0;r<Count;++r) if(kind(r)==List) { ++lists; for(int i=0;i<int(options(r).size());++i) { choose(r,i); if(chosen(r)!=i) { all=false; std::printf("list %d at %d\n",r,i); } } const int was=chosen(r); choose(r,99); all&=chosen(r)==was; }
    check(all && lists==18,"every choice of every list can be picked");
    sel_type=TPistol; check(options(TWeapon)==std::vector<std::string>{"All of this type","A","C","E"},"the weapons are those of the type"); choose(TWeapon,2); check(sel_weapon==2,"picked by name");
    choose(TType,1); check(sel_type==TRifle && sel_weapon==-1 && options(TWeapon).size()==3,"another type starts at all of them"); check(options(TType)==std::vector<std::string>{"Pistols","Rifles","Other"},"impacts and animals are not in the list");
    g_cfg.body_seconds=45; check(kBodyTimes[chosen(BodyTime)]==60,"a time from the file shows the nearest above");
    // Jason and Lucia: the same rows on a tuning of their own
    { g_tune=Tuning{}; g_yours=Tuning{}; for(Tune& x : g_yours.types) x.own=true; sel_type=TRifle; sel_weapon=3; other_type=TPistol; other_weapon=-1;
      const Tune gun=g_tune.weapons[3]; slide_set(YPartFirst,90); check(near_to(g_yours.types[TPistol].need[0],.9f) && near_to(slide_value(YPartFirst),90) && near_to(g_tune.weapons[3].need[0],gun.need[0]) && !g_tune.weapons[3].own && !g_tune.types[TPistol].own,"their head slider moves theirs, nobody else's");
      slide_set(TPartFirst,20); check(near_to(g_tune.weapons[3].need[0],.2f) && near_to(slide_value(YPartFirst),90),"and the other way round");
      const auto all=options(YType); choose(YType,index_in(gun_types(),TPistol)); check(all.size()==options(TType).size()+3 && options(TType).size()==3,"cars, crashes and falls are in their list too");
      for(int i=0;i<int(all.size());++i) if(all[i]=="Cars") choose(YType,i); slide_set(YChance,40); check(near_to(g_yours.types[TVehicle].chance,.4f) && !g_tune.types[TVehicle].own && sel_type==TRifle && sel_weapon==3 && other_type==TVehicle,"tuned there, without moving what the other page shows");
      choose(YType,0); choose(YWeapon,1); slide_set(YChance,25); check(g_yours.weapons[0].own && near_to(g_yours.weapons[0].chance,.25f) && !g_tune.weapons[0].own && g_set==&g_tune,"one weapon as well");
      check(kind(YourTuning)==Switch && kind(YOwn)==Switch && kind(YCut)==Switch && flag(YCut)!=flag(TCut) && kind(YRealism)==Press && kind(YType)==List && kind(YFallTo)==Slider,"with the same controls");
      check(row_label(YPartFirst,"      Head: comes off at 90% damage")=="      Head: damage needed (%)" && row_label(YFallTo,"   Weaker with distance: Off")=="   Weaker with distance until (m, 0 = off)","and the same text"); g_tune=Tuning{}; sel_type=TPistol; sel_weapon=-1; g_tune.mode=ModeSimple; }
    // the rows
    static MenuApi m{}; m.size=sizeof m; m.major=1; m.minor=2;
    m.action=[](const char*,const char* l,const char*,void(*)(void*),void*,uint64_t* o) { return put({'a',0,l,0},o); };
    m.toggle=[](const char*,const char* l,const char*,int32_t v,void(*)(void*,int32_t),void*,uint64_t* o) { return put({'t',float(v),l,0},o); };
    m.remove_item=[](uint64_t) { ++removed; return 0; }; m.set_toggle=[](uint64_t,int32_t) { return 0; };
    m.whole=[](const char*,const char* l,const char*,int32_t v,int32_t lo,int32_t hi,int32_t,void(*)(void*,int32_t),void*,uint64_t* o) { return put({'s',float(v),l,0,float(lo),float(hi)},o); };
    m.real=[](const char*,const char* l,const char*,float v,float lo,float hi,float,void(*)(void*,float),void*,uint64_t* o) { return put({'s',v,l,0,lo,hi},o); };
    m.list=[](const char*,const char* l,const char*,const char* const*,uint32_t n,int32_t v,void(*)(void*,int32_t),void*,uint64_t* o) { return put({'l',float(v),l,int(n)},o); };
    m.heading=[](const char*,const char* l,uint64_t* o) { return put({'h',0,l,0},o); };
    m.set_whole=[](uint64_t h,int32_t v) { made[h-1].value=float(v); ++told; return 0; }; m.set_real=[](uint64_t h,float v) { made[h-1].value=v; ++told; return 0; }; m.set_list=[](uint64_t h,int32_t v) { made[h-1].value=float(v); ++told; return 0; };
    m.set_label=[](uint64_t h,const char* l) { made[h-1].label=l; ++renamed; return 0; };
    api=&m; g_cfg.adv_long_from=1500; build(); bool in=true; for(const auto& x : made) if(x.kind=='s') in&=x.value>=x.lo && x.value<=x.hi; check(in,"a value from the file outside a slider's range is shown at its end"); check(g_cfg.adv_long_from==1500,"but not changed"); g_cfg.adv_long_from=100;
    build(); told=0;
    auto at=[&](int r)->Made& { return made[items[r]-1]; };
    check(at(TChance).kind=='s' && at(TMode).kind=='l' && at(HeadInjury).kind=='h' && at(HeadInjury).label=="Extra damage" && at(Enabled).kind=='t' && at(TuneScaled).kind=='a',"sliders, lists, headings, switches and buttons");
    const size_t rows=made.size(); slide_set(SurviveLarge,40); sent[SurviveLarge]=40; build(); check(told==0 && made.size()==rows,"the slider being moved is not touched, and no row is made again");
    g_tune.simple.need[0]=.75f; build(); check(told==1 && at(head).value==75 && made.size()==rows,"a value changed elsewhere moves its slider");
    g_tune.simple.need[0]=kNever; more="y"; build(); check(at(head).label.find("never comes off")!=std::string::npos && at(Guide).label=="Guide y" && made.size()==rows,"new text changes the row in place");
    g_tune.simple.fall_to=60; build(); check(made.size()>rows && items[TFallFrom],"a row that appears makes the page again");
    made.clear(); items.fill(0); shown.clear(); m.size=offsetof(MenuApi,whole); build(); bool plain=true; for(const auto& x : made) plain&=x.kind=='a'||x.kind=='t'; check(plain && at(TChance).label.find("5%")!=std::string::npos,"an older menu gets the rows it knows, with the value in the text");
    return failures?1:0;
}
