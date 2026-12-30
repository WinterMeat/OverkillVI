// The game, found in real memory: under any name, in plain memory, without a header, among look-alikes.
#define NOMINMAX
#include <windows.h>
#include <tlhelp32.h>
#include <cstdint>
#include <cstdio>
#include <cstring>
uintptr_t g_base=0;
#include "find_game_under_test.hpp"
using namespace game;
void put(uint8_t* base,uintptr_t rva,const void* what,size_t n)
{
 uint8_t* page=reinterpret_cast<uint8_t*>(uintptr_t(base+rva)&~uintptr_t(0xFFF));
 VirtualAlloc(page,0x2000,MEM_COMMIT,PAGE_EXECUTE_READWRITE); std::memcpy(base+rva,what,n);
}
// as a runner maps it: reserved in one block, only the pages that matter filled in
uint8_t* map(bool header,bool code,uint32_t date=image_date,uint32_t size=image_bytes)
{
 auto* b=static_cast<uint8_t*>(VirtualAlloc(nullptr,image_bytes,MEM_RESERVE,PAGE_EXECUTE_READWRITE));
 VirtualAlloc(b,0x1000,MEM_COMMIT,PAGE_READWRITE);
 if(header) {
  IMAGE_DOS_HEADER d{}; d.e_magic=IMAGE_DOS_SIGNATURE; d.e_lfanew=0x100; std::memcpy(b,&d,sizeof d);
  IMAGE_NT_HEADERS64 n{}; n.Signature=IMAGE_NT_SIGNATURE; n.OptionalHeader.Magic=IMAGE_NT_OPTIONAL_HDR64_MAGIC; n.OptionalHeader.SizeOfImage=size; n.FileHeader.TimeDateStamp=date; std::memcpy(b+0x100,&n,sizeof n);
 }
 if(code) { put(b,ctor_rva,ctor_sig,sizeof ctor_sig); put(b,mask_helper_rva,mask_sig,sizeof mask_sig); put(b,execute_rva,execute_sig,sizeof execute_sig); std::memcpy(b+0x033A8EDD,force_sig,sizeof force_sig); }
 return b;
}
int main()
{
 int failures=0;
 auto check=[&](bool ok,const char* t) { std::printf("%s: %s\n",ok?"PASS":"FAIL",t); if(!ok) ++failures; };
 auto drop=[](uint8_t* b) { VirtualFree(b,0,MEM_RELEASE); };
 const char* how="";
 auto found=[&](uint8_t* b) { return find_image_base(how)==uintptr_t(b); };
 check(found(nullptr),"no game: nothing is found");
 auto* a=map(true,true); LARGE_INTEGER f,t0,t1; QueryPerformanceFrequency(&f); QueryPerformanceCounter(&t0); check(found(a) && !std::strcmp(how,"by its header"),"the game in plain memory, with no file name");
 QueryPerformanceCounter(&t1); check(double(t1.QuadPart-t0.QuadPart)/f.QuadPart<2,"quickly"); g_base=uintptr_t(a); check(verify(),"and its code is accepted");
 DWORD o; VirtualProtect(a,0x1000,PAGE_NOACCESS,&o); check(found(nullptr),"a block that may not be read is left alone"); VirtualProtect(a,0x1000,PAGE_READONLY,&o); check(found(a),"read-only is enough"); drop(a);
 a=map(false,true); check(found(a) && !std::strcmp(how,"by its code"),"a runner that wiped the header: by its code"); drop(a);
 a=map(true,false); auto* b=map(true,true); check(found(b),"a copy of the file without its code is passed over"); drop(b);
 check(found(a),"alone it is still named"); g_base=uintptr_t(a); check(!verify() && !available,"but not accepted: Overkill stays off"); drop(a);
 a=map(true,false,image_date+1); check(found(nullptr),"another version of the game is not taken for it"); drop(a);
 a=map(true,false,image_date,image_bytes-4096); check(found(nullptr),"nor something of another size"); drop(a);
 return failures!=0;
}
