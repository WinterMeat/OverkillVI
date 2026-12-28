#define NOMINMAX
#include <windows.h>
#include <string>
#include <cstdio>
#include <cstring>
static std::wstring module_path;
static DWORD test_module_path(HMODULE, wchar_t* out, DWORD count)
{
    wcsncpy_s(out,count,module_path.c_str(),_TRUNCATE);
    return DWORD(wcslen(out));
}
#define GetModuleFileNameW test_module_path
#include "ini_path_under_test.hpp"
#undef GetModuleFileNameW
int main()
{
    int failures=0;
    auto check=[&](const wchar_t* module,const char* wanted) {
        module_path=module; char path[MAX_PATH*2]{}; ini_beside(nullptr,path,sizeof path);
        const bool ok=std::strcmp(path,wanted)==0;
        std::printf("%s: config path %s\n",ok?"PASS":"FAIL",path);
        if(!ok) ++failures;
    };
    check(L"C:\\plugins\\overkill.asi","C:\\plugins\\overkill.ini");
    check(L"C:\\plugins\\.vise-hot\\overkill.2.123.asi","C:\\plugins\\overkill.ini");
    check(L"C:\\plugins\\.VISE-HOT\\overkill.asi","C:\\plugins\\overkill.ini");
    check(L"C:\\mods\\overkill.asi","C:\\mods\\overkill.ini");
    return failures?1:0;
}
