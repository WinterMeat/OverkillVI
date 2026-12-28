// The real vehicles-and-impacts page routing and impact tuning: impacts keep their own settings, separate from
// the guns' in every tuning mode, and nothing on the page can change a gun.
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <cstdio>
#include <algorithm>
#include <cstring>
#include <string>
#include <utility>
#include <vector>
constexpr int kTuneParts=8,kPresets=5;
enum { TPistol, TRifle, TVehicle, TCrash, TWorld, TAnimal, TOther, kTypes };
enum { ModeSimple, ModeType, ModeWeapon };
enum PClass { PcVehicle, PcCrash, PcWorld, PcAnimal };
struct { bool enabled=true,animals=true,your_tuning=false; } g_cfg;
struct Tune { bool own=false,cut=true; float need[kTuneParts]{.5f}; float drop=.4f,chance=1,fall_from=0,fall_to=0,fall_min=1; };
enum Style { Realistic, Rockstar, Overkill }; Tune class_tune(PClass c,Style) { Tune t; t.own=true; t.cut=c!=PcCrash; t.need[0]=c==PcVehicle?.3f:c==PcCrash?.7f:.9f; return t; }
constexpr float kNever=9.f; constexpr const char* kTunePartKeys[kTuneParts]={"head","hand","forearm","upperarm","foot","calf","thigh","torso"};
#include "tune_text_under_test.hpp"
struct Tuning { int mode=ModeWeapon; Tune simple,types[kTypes],weapons[4]; } g_tune,g_yours;
Tuning* g_set=&g_tune; struct OnSet { Tuning* was=g_set; explicit OnSet(Tuning* t) { g_set=t; } ~OnSet() { g_set=was; } };
const Tune& inherited(int,int) { return g_tune.simple; }
#include "impact_effective_under_test.hpp"
struct MenuApi {};
#include "impact_menu_under_test.hpp"
#include "setup_steps_under_test.hpp"
int main()
{
    int failures=0;
    auto check=[&](bool ok,const char* name) { std::printf("%s: %s\n",ok?"PASS":"FAIL",name); if(!ok) ++failures; };
    bool routed=true;
    for(int row=HeadInjury;row<=ImpactReset;++row) routed &= page_of(row)==ImpactPage;
    check(routed,"every vehicle, injury and impact gore row is on its own page");
    check(page_of(Enabled)==MainPage && page_of(Wounds)==MainPage && page_of(PlayerGore)==MainPage && page_of(KillCam)==MainPage && page_of(Guide)==MainPage && page_of(IniApply)==MainPage,
          "the main page has the switch of every feature");
    check(HeadInjury<WorldDamage && ImpactMinimum<HeadExit && ExitMomentum<HeadGore,
          "rows are grouped under their headings in page order");
    check(page_of(PresetSlot)==PresetPage && page_of(PresetLast)==PresetPage && page_of(IniMode)==PresetPage && page_of(Logging)==PresetPage,"presets, the settings file and the log share a page");

    // Simple mode: the guns share one set, impacts never do
    g_tune.mode=ModeSimple;
    g_tune.simple.need[0]=.11f;
    check(&effective(TWorld,-1)!=&g_tune.simple && effective(TWorld,-1).need[0]==.9f,
          "Simple mode: a world impact uses its own default, not the guns' Simple settings");
    check(&effective(TPistol,-1)==&g_tune.simple,"Simple mode: guns still share the Simple settings");
    sel_impact=TWorld;
    impact_edit().need[0]=.6f;
    check(g_tune.simple.need[0]==.11f && g_tune.types[TWorld].own && effective(TWorld,-1).need[0]==.6f,
          "editing an impact in Simple mode changes only that impact");
    sel_impact=TCrash;
    impact_edit().cut=false;
    check(!g_tune.types[TCrash].cut && g_tune.types[TWorld].cut && g_tune.simple.cut,
          "turning cutting off for crashes leaves world impacts and guns alone");

    // by weapon: the selected gun is never touched
    g_tune.mode=ModeWeapon; sel_type=TPistol; sel_weapon=2; g_tune.weapons[2].need[0]=.2f;
    sel_impact=TVehicle; impact_edit().need[0]=.8f;
    check(g_tune.weapons[2].need[0]==.2f && sel_type==TPistol && sel_weapon==2,
          "impact edits leave the weapon page's gun and selection alone");

    // the sever chance: saved and read back, and always for settings from before it existed
    { Tune t; t.own=true; t.chance=.3f; const std::string text=tune_text(t,true); Tune u; parse_tune(text.c_str(),u); check(u.chance==.3f && text.find("drop")==std::string::npos,"the sever chance is saved and read back; whether limbs fall or fly is no setting");
      check(parse_tune("cut head=0.45 torso=0.40 falloff=off drop=0.50",u) && u.chance==1 && u.drop==Tune{}.drop,"older settings and presets sever every time, as before"); }
    check(page_of(TChance)==DismemberPage && page_of(ImpactChance)==ImpactPage,"weapons and impacts each have the sever chance on their page");
    // reset puts an impact back on its built-in default
    sel_impact=TWorld; g_tune.types[TWorld].own=false;
    check(impact_shown().need[0]==.9f && &effective(TWorld,-1)==&impact_default(TWorld),
          "reset puts an impact back on its built-in default");

    // the selector cycles the three impacts only
    sel_impact=TWorld; next_impact(); const int a=sel_impact; next_impact(); const int b=sel_impact; next_impact();
    check(a==TCrash && b==TVehicle && sel_impact==TWorld,"the impact selector cycles world, crashes, car strikes");

    // the weapons page's type list skips the impacts
    bool skipped=true; sel_type=TPistol;
    for(int i=0;i<2*kTypes;++i) { next_type(); skipped &= !impact_type(sel_type) && sel_type!=TAnimal && sel_weapon==-1; }
    check(skipped,"the weapons page's type list leaves out impacts and animals");
    g_tune.mode=ModeSimple; g_tune.types[TAnimal].own=true; g_tune.types[TAnimal].cut=false;
    check(&effective(TAnimal,-1)!=&g_tune.simple && effective(TAnimal,-1).cut,"animals ignore old tuning and the guns' settings");
    g_cfg.animals=false; const bool off=!effective(TAnimal,-1).cut; g_cfg.animals=true;
    g_cfg.enabled=false; check(!effective(TAnimal,-1).cut,"nor do animals take anything with dismemberment off"); g_cfg.enabled=true;
    check(off && effective(TAnimal,-1).cut,"the animal switch turns their dismemberment off and on");
    check(page_of(TuneScaled)==DismemberPage && page_of(Animals)==DismemberPage && page_of(TFallMin)==DismemberPage,"weapons and animals are on the dismemberment page");
    check(page_of(SurviveSmall)==InjuryPage && page_of(BleedTime)==InjuryPage && page_of(Dying)==InjuryPage,"surviving and bleeding out have a page");
    check(page_of(BodyTime)==BodyPage && page_of(GoreTime)==BodyPage && page_of(Blood)==BodyPage,"so do bodies and blood");
    check(page_of(CamKind)==CamPage && page_of(CamFirst)==CamPage && page_of(CamLast)==CamPage && page_of(AdvFly)==CamPage,"and the kill cam's settings");
    { bool order=true; for(int p=1;p<kPages;++p) order&=kPageList[p].first>kPageList[p-1].first; check(order,"the pages follow the rows"); }
    auto step_page=[](const char* title)->const Step* {
        for(const auto& s:steps()) if(std::strcmp(s.title,title)==0) return &s;
        return nullptr;
    };
    auto has=[&](const char* title,int row) {
        const auto* s=step_page(title);
        return s && std::find(s->rows.begin(),s->rows.end(),row)!=s->rows.end();
    };
    check(has("Kill types",CamKind) && has("Kill types",CamFirst) && has("Kill types",CamLast),
          "setup keeps the kill selector and its controls on the same page");
    check(step_page("Ready") && step_page("Ready")->rows.empty(),"setup ends without misplaced kill settings or INI controls");
    check(has("What do you want?",Enabled) && has("What do you want?",Wounds) && has("What do you want?",PlayerGore) && has("What do you want?",KillCam),"setup starts with every feature's switch");
    check(has("Dismemberment",TuneScaled) && has("Dismemberment",TuneRealism) && has("Dismemberment",Animals),"then a starting point for the weapons");
    check(has("Injuries",SurviveSmall) && has("Injuries",BleedTime) && has("Injuries",Dying),"and the injuries");
    check(has("Bodies and blood",BodyTime) && has("Bodies and blood",BodyMax) && has("Bodies and blood",GoreTime) && has("Bodies and blood",Blood),"setup includes body cleanup and blood pools");
    check(has("Crashes and impacts",WorldDamage) && has("Crashes and impacts",OccupantStrength) &&
          has("Crashes and impacts",WorldStrength) && has("Crashes and impacts",ImpactMinimum) &&
          has("Crashes and impacts",ExitMomentum),"setup includes current collision damage and exit controls");
    check(has("Dismemberment from impacts",ImpactType) && has("Dismemberment from impacts",ImpactCut) && has("Dismemberment from impacts",ImpactPartLast),
          "setup can select and tune impact gore without changing weapons");
    bool own_page=true; for(int r=YourBleed;r<=YFallMin;++r) own_page&=page_of(r)==YourPage; check(own_page,"Jason and Lucia's tuning has a page of its own");
    check(same_row(YRealism)==TuneRealism && same_row(YScaled)==TuneScaled && same_row(YOverkill)==TuneOverkill && same_row(YType)==TType && same_row(YPartLast)==TPartLast && same_row(YFallMin)==TFallMin && same_row(YourTuning)==YourTuning && same_row(TMode)==TMode,"its rows are the same ones as on the dismemberment page");
    { // every setting is somewhere in the setup
        bool every=true;
        for(int r=0;r<Count;++r) {
            if(r==IniApply||r==IniAlwaysApply||r==IniStopAsking||r==Guide||r==HeadInjury||r==HeadExit||r==HeadGore) continue;
            int n=0; for(const auto& s:steps()) n+=int(std::count(s.rows.begin(),s.rows.end(),r));
            if(n!=1) { every=false; std::printf("row %d is in the setup %d times\n",r,n); }
        }
        check(every,"every setting in the menu is in the setup, once");
    }
    { // long pages scroll with the chosen row
        bool seen=true; int top=0; for(int i=0;i<15;++i) { top=first_row(top,i,15); seen&=i>=top && i<top+kRoom && top<=15-kRoom; } for(int i=14;i>=0;--i) { top=first_row(top,i,15); seen&=i>=top && i<top+kRoom && top>=0; }
        check(seen && top==0 && first_row(3,2,5)==0 && first_row(8,16,15)==8 && first_row(8,0,4)==0,"the chosen row is always in sight, and short pages never scroll");
    }
    bool concise=true;
    for(const auto& s:steps()) concise &= std::strlen(s.text)<=80;
    check(concise,"setup page introductions stay short");
    return failures?1:0;
}
