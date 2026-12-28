// Which way a cut limb goes: the plain maths.
#include "cut_push.hpp"
#include <cstdio>
using namespace cut_push;
int main()
{
 int failures=0; auto check=[&](bool ok,const char* text) { std::printf("%s: %s\n",ok?"PASS":"FAIL",text); if(!ok) ++failures; };
 const Push east=make({10,0,0},3,.15f), west=make({-2,0,0},3,.15f);
 check(east.v.x>2.9f && std::fabs(east.v.y)<.01f && west.v.x<-2.9f,"it goes the way the attack was going, however far off that came from");
 check(east.v.z>0 && east.v.z<1,"with a little lift");
 check(east.spin.y>0 && west.spin.y<0,"and tumbles over that way");
 check(make({0,0,-5},3,.15f).v.z>0 && flat_speed(make({0,0,-5},3,.15f))<.01f,"hit from straight above it is not pushed into the ground");
 check(make({0,0,5},9,.4f).v.z<=kStrongest+.01f && length(make({3,3,3},50,.4f).v)<=kStrongest+.01f,"nothing is thrown harder than the limit");
 check(make({},4,.2f).v.z>.9f && flat_speed(make({},4,.2f))==0,"with no known direction it only goes up");
 const Push bad=make({NAN,0,0},NAN,.2f); check(std::isfinite(bad.v.x) && std::isfinite(bad.v.z) && std::isfinite(bad.spin.x),"broken numbers never reach the game");
 check(speed(3,1)>speed(3,.3f) && speed(3,.3f)>speed(3,0) && speed(3,7)==speed(3,1),"a harder hit throws it harder");
 check(drops(make({1,0,0},speed(.6f,1),0)) && !drops(make({1,0,0},speed(3.4f,.5f),.15f)),"a blade's cut falls, a rifle's is thrown");
 check(from_motion(5)<from_motion(20) && from_motion(200)==kStrongest,"a faster car throws it further, up to the limit");
 const Vec blast{4,-2,0}, at{1,1,1}; auto far=[&](Vec p) { return length(minus(p,blast)); }; Vec c{};
 check(blast_centre(at,far,c) && length(minus(c,blast))<.05f,"the middle of a blast is found from how far it is from four points");
 auto rough=[&](Vec p) { return std::round(far(p)*40)/40; }; check(blast_centre(at,rough,c) && length(minus(c,blast))<.4f,"also from rough distances");
 check(!blast_centre(at,[](Vec) { return -1.f; },c),"no blast, no middle");
 check(!blast_centre(at,[&](Vec p) { return p.x>1.5f ? .1f : far(p); },c),"distances that do not fit together are not used");
 return failures?1:0;
}
