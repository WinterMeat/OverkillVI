// The black window, for real, over a small window of the test's own, far outside the screen.
#include "black_window.hpp"
#include <cstdio>
int main()
{
 using namespace black_window;
 int failures=0; auto check=[&](bool ok,const char* t) { std::printf("%s: %s\n",ok?"PASS":"FAIL",t); if(!ok) ++failures; };
 WNDCLASSW c{}; c.lpfnWndProc=DefWindowProcW; c.lpszClassName=L"OverkillTestGame"; RegisterClassW(&c);
 const HWND game=CreateWindowExW(WS_EX_NOACTIVATE,c.lpszClassName,L"",WS_POPUP,-20000,-20000,320,200,nullptr,nullptr,nullptr,nullptr);
 ShowWindow(game,SW_SHOWNOACTIVATE);
 auto pump=[&](int ms,bool tell,float a) { bool always=true; for(ULONGLONG e=GetTickCount64()+ms;GetTickCount64()<e;) { MSG m; while(PeekMessageW(&m,nullptr,0,0,PM_REMOVE)) DispatchMessageW(&m); if(tell) set(a); if(!window || !IsWindowVisible(window)) always=false; Sleep(5); } return always; };
 check(set(0) && state==None,"nothing is made until the screen has to go black");
 pump(400,true,1);
 check(state==Up && window.load(),"the window is made");
 check(!IsWindowVisible(window),"not shown while another program is in front");
 anywhere=true; pump(400,true,1);
 {
  RECT r{}; GetWindowRect(window,&r); check(IsWindowVisible(window) && r.right-r.left==320 && r.bottom-r.top==200 && r.left==-20000,"it covers the game's window exactly");
  check(GetForegroundWindow()!=window.load(),"and does not take the keyboard");
  check(pump(700,false,1),"it stays up, without a gap, when ticks are missed");
  pump(kStale,false,1); check(!IsWindowVisible(window),"but goes by itself when the game's tick has stopped");
  pump(300,true,1); check(IsWindowVisible(window),"and is back when it goes on");
 }
 pump(300,true,0); check(!IsWindowVisible(window),"gone when the change is over");
 stop(); for(int i=0;i<100 && window.load();++i) Sleep(10); check(!window.load(),"and cleared away when the mod stops");
 DestroyWindow(game);
 return failures?1:0;
}
