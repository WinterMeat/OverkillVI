// The real lifetime code on a copy of the game's own core_blood file, placed where its pointers expect it.
// Usage: gore_life.exe <extracted core_blood>. Without the file only the arithmetic is checked.
#include "gore_life.hpp"
#include <cstdio>
#include <fstream>
#include <iterator>
#include <map>
using namespace gore_life;
int main(int argc,char** argv)
{
    int failures=0; auto check=[&](bool ok,const char* n){ std::printf("%s: %s\n",ok?"PASS":"FAIL",n); if(!ok)++failures; };
    check(kLife==0x9FC4652B && kFile==0xA2D6E714,"names hash as in the game");
    if(argc<2){ std::printf("SKIP: no game file given\n"); return failures; }
    std::ifstream f(argv[1],std::ios::binary); std::vector<char> d((std::istreambuf_iterator<char>(f)),{});
    auto* at=static_cast<char*>(VirtualAlloc(reinterpret_cast<void*>(0x50000000),d.size()+0x10000,MEM_COMMIT|MEM_RESERVE,PAGE_READWRITE));
    if(!at||d.empty()){ std::printf("FAIL: file or address\n"); return 1; }
    std::memcpy(at,d.data(),d.size());
    State s; s.look(0x50000000); check(s.usable,"every piece is found with its life and fade");
    if(!s.usable) return 1;
    for(int p=0;p<kPieceCount;++p){ int c=0; for(auto& e:s.edits) c+=e.piece==p; std::printf("  piece %d: %.1f s, %d values\n",p,s.life[p],c); }
    std::map<uintptr_t,int> once; for(auto& e:s.edits) ++once[e.at]; bool uniq=true; for(auto& o:once) uniq&=o.second==1;
    check(uniq,"no value is changed twice");
    s.set(60);
    const uintptr_t r=rule(*reinterpret_cast<uintptr_t*>(at+0x30),kPieces[0].emitter); uint32_t name; uintptr_t k; int n;
    curve(r+0xD0,name,k,n); const Key* L=reinterpret_cast<Key*>(k); check(L->v[0]==51 && L->v[1]==60,"a finger now lives 51 to 60 s");
    bool order=true,fade=true,early=true,speed=true;
    for(size_t i=0;i<s.edits.size();++i){ const Edit& e=s.edits[i];
        if(e.kind==HeadTime||e.kind==TailTime){ Key q[2]; get(q,e.at-sizeof(Key),sizeof q); order&=q[1].t>q[0].t&&q[1].t<=1.0001f; speed&=std::fabs(q[1].inv*(q[1].t-q[0].t)-1)<.01f; }
        const float was=e.t*s.life[e.piece], is=e.now*60*.925f;
        if(e.kind==HeadTime) early&=std::fabs(was-is)<.02f;
        if(e.kind==TailTime) fade&=std::fabs((s.life[e.piece]-was)-(60*.925f-is))<.02f; }
    check(order,"curve keys stay in order"); check(speed,"each key's step matches its time"); check(early,"early changes keep their timing in seconds");
    check(fade,"the fade keeps its length and moves to the end");
    size_t diff=0; for(size_t i=0;i<d.size();i+=4) diff+=std::memcmp(at+i,&d[i],std::min<size_t>(4,d.size()-i))!=0; check(diff<=s.edits.size(),"nothing else in the file changed");
    s.set(300); s.set(0); check(!std::memcmp(at,d.data(),d.size()),"off puts back every byte");
    s.set(60); std::memcpy(at,d.data(),d.size()); s.look(0x50000000); s.set(60); check(L->v[1]==60,"a file loaded again at the same place is changed again");
    s.look(0); s.set(0); check(L->v[1]==60 && !s.usable,"an unloaded file is not written to");
    std::memcpy(at,d.data(),d.size()); *reinterpret_cast<float*>(k+16)=500; State t; t.look(0x50000000); check(!t.usable && t.edits.empty(),"an unexpected file is left alone");
    return failures?1:0;
}
