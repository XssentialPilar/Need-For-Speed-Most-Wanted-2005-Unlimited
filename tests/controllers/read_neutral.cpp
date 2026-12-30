// Read-only check of the bundled 32-bit SDL axes. No rumble or saved offsets.
#include <windows.h>
#include <cstdio>
#include <cmath>
#include <algorithm>
int wmain(int argc, wchar_t** argv) {
    if (argc != 2) return 1;
    auto lib = LoadLibraryW(argv[1]);
    if (!lib) return 2;
#define API(name, ret, args) auto name = reinterpret_cast<ret(__cdecl*)args>(GetProcAddress(lib,"SDL_" #name)); if (!name) return 3
    API(Init,bool,(unsigned));
    API(GetGamepads,unsigned*,(int*));
    API(OpenGamepad,void*,(unsigned));
    API(GetGamepadAxis,short,(void*,int));
    API(GetGamepadButton,bool,(void*,int));
    API(GamepadConnected,bool,(void*));
    API(UpdateGamepads,void,());
    API(CloseGamepad,void,(void*));
    API(free,void,(void*));
    API(Quit,void,());
    if (!Init(0x2000)) return 4;
    int n=0;
    unsigned* ids = GetGamepads(&n);
    for (int i=0; i<n; ++i) {
        auto pad = OpenGamepad(ids[i]);
        if (!pad) continue;
        double peak[4]{};
        bool quiet = true;
        for(int j=0;j<300;++j) {
            UpdateGamepads();
            if(!GamepadConnected(pad)) {quiet=false; break;}
            for(int k=0;k<15;++k) if(GetGamepadButton(pad,k)) quiet=false;
            for(int k=0;k<2;++k) {
                peak[k]=std::max(peak[k],std::hypot(GetGamepadAxis(pad,k*2),GetGamepadAxis(pad,k*2+1))/32767.);
                peak[k+2]=std::max(peak[k+2],GetGamepadAxis(pad,4+k)/32767.);
            }
            Sleep(10);
        }
        std::printf("pad %d peak L %.5f R %.5f LT %.5f RT %.5f quiet %d\n",i,peak[0],peak[1],peak[2],peak[3],
          quiet && peak[0]<.15 && peak[1]<.15 && peak[2]<.03 && peak[3]<.03);
        CloseGamepad(pad);
    }
    free(ids);
    Quit();
    return n ? 0 : 5;
}
