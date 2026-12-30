#pragma once

namespace {

constexpr char splashPackage[] = "MW_LS_Splash.fng";
constexpr unsigned splashMatte = 0xe893027f;
constexpr unsigned splashPicture = 0x9c8fc0ee;
constexpr unsigned splashLogo = 0x0cd55e13;
constexpr unsigned splashBrand = 0x69ef31d7;
constexpr unsigned splashCopyright = 0x5b9d88b9;
constexpr ULONGLONG splashHoldMs = 6200;
constexpr ULONGLONG splashFadeMs = 1500;
constexpr ULONGLONG splashSlideMs = splashHoldMs + splashFadeMs;

struct SplashRect {
    float left, top, right, bottom;
    float Width() const { return right-left; }
    float Height() const { return bottom-top; }
    float CenterX() const { return (left+right)*.5f; }
    float CenterY() const { return (top+bottom)*.5f; }
};

struct SplashFrame {
    SplashRect viewport, picture, logo;
    float brandY, promptY, copyrightY;
};

SplashFrame FitSplashFrame(const AspectLayout& aspect, float pictureAspect) {
    constexpr float margin = 18.0f;
    constexpr float footerHeight = 68.0f;
    const float width = 640.0f/aspect.hudX, height = 480.0f/aspect.hudY;
    const SplashRect viewport{320-width*.5f,240-height*.5f,320+width*.5f,240+height*.5f};
    const bool stacked = aspect.aspect < 1.3f;
    const float headerHeight = stacked ? 130.0f : 0.0f;
    const float artWidth = std::min(width-2*margin,(height-2*margin-headerHeight-footerHeight)*pictureAspect);
    const float artHeight = artWidth/pictureAspect;
    const float top = 240 - (headerHeight+artHeight+footerHeight)*.5f;
    const SplashRect picture{320-artWidth*.5f,top+headerHeight,320+artWidth*.5f,top+headerHeight+artHeight};

    const float logoWidth = std::min(360.0f,artWidth*(stacked ? .76f : .60f));
    const float logoHeight = logoWidth*.25f;
    const float right = stacked ? 320+logoWidth*.5f : picture.right-18.0f;
    const float logoTop = stacked ? picture.top-logoHeight-19.0f : picture.top+16.0f;
    const SplashRect logo{right-logoWidth,logoTop,right,logoTop+logoHeight};
    return {viewport,picture,logo,logo.bottom+11.0f,
            picture.bottom+21.0f,picture.bottom+44.0f};
}

bool responsiveSplash = false;
bool splashHd = false;
enum class SplashLayer { Stock, Backdrop, Picture, Logo };
thread_local SplashLayer splashLayer = SplashLayer::Stock;
thread_local void* splashOverlay = nullptr;
ULONGLONG splashStarted = 0;
unsigned splashSlide = 0;
unsigned splashSlideCount = 0;
float splashBlend = 0;
unsigned splashPrimaryArt = 0;
unsigned splashNextArt = 0;

void* FindSplashTexture(unsigned hash) {
    using FindTexture = void*(__cdecl*)(unsigned,int,int);
    auto* result = GameFunction<FindTexture>(0x103400)(hash,0,0);
    return result && HudField<unsigned>(result,0x24)==hash ? result : nullptr;
}

void SelectSplashArt() {
    const auto now=GetTickCount64();
    if (!splashStarted) splashStarted=now;
    std::array<unsigned,std::size(unlimited_split_screen::splashArtworkHashes)> ready{};
    splashSlideCount=0;
    for (unsigned i=0;i<ready.size();++i) {
        const auto hash=unlimited_split_screen::splashArtworkHashes[i];
        auto* image=FindSplashTexture(hash);
        if (image && HudField<std::uint16_t>(image,0x44)==4096 && HudField<std::uint16_t>(image,0x46)==2048)
            ready[splashSlideCount++]=i;
    }
    splashHd=splashSlideCount>0;
    if (!splashHd) return;
    const auto elapsed=now-splashStarted;
    splashSlide=static_cast<unsigned>((elapsed/splashSlideMs)%splashSlideCount);
    splashPrimaryArt=ready[splashSlide];
    splashNextArt=ready[(splashSlide+1)%splashSlideCount];
    const auto phase=static_cast<float>(elapsed%splashSlideMs);
    const float fade=std::clamp((phase-splashHoldMs)/splashFadeMs,0.0f,1.0f);
    splashBlend=splashSlideCount>1 ? fade*fade*(3.0f-2.0f*fade) : 0;
}

bool IsSplashPackage(const char* name) {
    return name && !_stricmp(name,splashPackage);
}

SplashFrame CurrentSplashFrame() {
    return FitSplashFrame(activeLayout,splashHd ? 2.0f : referenceAspect);
}

void FitSplashImage(D3DMATRIX& matrix, const SplashRect& rect) {
    matrix._11 = rect.Width();
    matrix._12 = matrix._21 = 0;
    matrix._22 = rect.Height();
    matrix._41 = rect.CenterX();
    matrix._42 = rect.CenterY();
}

void __fastcall RenderSplashImage(void* renderer,void*,void* object,void* cached,void* view) {
    using Render = void(__thiscall*)(void*,void*,void*,void*);
    const auto render = GameFunction<Render>(0x19a500);
    auto* pkg = GameValue<void*>(0x51cfac);
    if (!object || !pkg || !IsSplashPackage(HudField<const char*>(pkg,0x0c))) {
        render(renderer,object,cached,view);
        return;
    }

    auto& texture = HudField<unsigned>(object,0x24);
    const auto original = texture;
    switch (HudField<unsigned>(object,0x10)) {
    case splashMatte: {
        if (!splashStarted) SelectSplashArt();
        constexpr auto backdrop=unlimited_split_screen::splashBackdropHash;
        if (splashHd && FindSplashTexture(backdrop+splashPrimaryArt)) {
            texture=backdrop+splashPrimaryArt;
            splashLayer=SplashLayer::Backdrop;
            if (splashBlend>0) splashOverlay=FindSplashTexture(backdrop+splashNextArt);
        }
        break;
    }
    case splashPicture: {
        if (splashHd) {
            texture=unlimited_split_screen::splashArtworkHashes[splashPrimaryArt];
            if (splashBlend>0) splashOverlay=FindSplashTexture(unlimited_split_screen::splashBlendArtworkHash+splashNextArt);
        }
        splashLayer=SplashLayer::Picture;
        break;
    }
    case splashLogo:
        splashLayer=SplashLayer::Logo;
        break;
    default:
        // These overlays were registered against the cropped 4:3 demo art.
        return;
    }
    render(renderer,object,cached,view);
    splashLayer=SplashLayer::Stock;
    splashOverlay=nullptr;
    texture=original;
}

void PaintSplashQuad(void* cache,void* view,void* texture,const SplashRect& box,
                     const SplashRect& uv,const unsigned* colors) {
    auto* pool=GameValue<void*>(0x51cfa0);
    if (!texture || !pool || HudField<int>(pool,0x2c)-HudField<int>(pool,0x18)<96) return;
    auto& matrix=HudField<D3DMATRIX>(cache,0x30);
    const auto previous=matrix;
    matrix={};
    matrix._11=matrix._22=matrix._33=matrix._44=1;
    using Add=void(__thiscall*)(void*,float,float,float,float,float,float,float,float,float,
                              const unsigned*,void*,void*);
    GameFunction<Add>(0x182820)(cache,box.left,box.top,box.right,box.bottom,1,
                              uv.left,uv.top,uv.right,uv.bottom,colors,texture,view);
    matrix=previous;
}

void PaintSplashArt(void* cache,void* view,void* texture,const SplashRect& box,unsigned ink,bool flipped=false) {
    const unsigned colors[]{ink,ink,ink,ink};
    const SplashRect uv=flipped ? SplashRect{0,1,1,0} : SplashRect{0,0,1,1};
    PaintSplashQuad(cache,view,texture,box,uv,colors);
}

struct SplashFeather {
    std::array<float,4> x,y;
};

SplashFeather FitSplashFeather(const SplashRect& art) {
    const float side=std::min(38.0f,art.Width()*.07f);
    const float top=std::min(33.0f,art.Height()*.12f);
    const float bottom=std::min(59.0f,art.Height()*.22f);
    return {{art.left,art.left+side,art.right-side,art.right},
            {art.top,art.top+top,art.bottom-bottom,art.bottom}};
}

void PaintFeatheredSplash(void* cache,void* view,void* artwork,void* incoming,const SplashRect& art,unsigned ink) {
    const auto feather=FitSplashFeather(art);
    constexpr std::array<float,4> coverage{0,1,1,0};
    const float opacity=(ink>>24)/255.0f;
    const unsigned tint=ink&0xffffff;
    const float mix=incoming ? splashBlend : 0;
    for (unsigned row=0;row<3;++row) for (unsigned column=0;column<3;++column) {
        const SplashRect area{feather.x[column],feather.y[row],feather.x[column+1],feather.y[row+1]};
        const SplashRect uv{(area.left-art.left)/art.Width(),(area.top-art.top)/art.Height(),
                            (area.right-art.left)/art.Width(),(area.bottom-art.top)/art.Height()};
        const float edges[]{coverage[column]*coverage[row],coverage[column+1]*coverage[row],
                            coverage[column+1]*coverage[row+1],coverage[column]*coverage[row+1]};
        unsigned outgoingInk[4]{}, incomingInk[4]{};
        for (unsigned i=0;i<4;++i) {
            const float amount=edges[i]*opacity;
            const float newAlpha=amount*mix;
            // Keep the edge at the same opacity while both photos are visible.
            const float oldAlpha=amount*(1-mix)/std::max(1-newAlpha,.001f);
            outgoingInk[i]=(static_cast<unsigned>(255*oldAlpha+.5f)<<24)|tint;
            incomingInk[i]=(static_cast<unsigned>(255*newAlpha+.5f)<<24)|tint;
        }
        PaintSplashQuad(cache,view,artwork,area,uv,outgoingInk);
        if (incoming) PaintSplashQuad(cache,view,incoming,area,uv,incomingInk);
    }
}

void PaintSplashPolice(void* cache,void* view,const SplashRect& art,unsigned alpha) {
    const float visibility=splashPrimaryArt==0 ? 1-splashBlend : splashNextArt==0 ? splashBlend : 0;
    if (!splashHd || visibility<=0) return;
    auto* glow=FindSplashTexture(0x3394fe62); // HEADLIGHTGLOW
    if (!glow) return;

    const float phase=static_cast<float>((GetTickCount64()-splashStarted)%1640)/1640*6.2831853f;
    const float redWave=.5f+.5f*std::sin(phase);
    const float blueWave=1-redWave;
    struct Light { float x,y,radius,level; unsigned rgb; bool blue; };
    constexpr Light lights[]{
        {.704f,.445f,.019f,.87f,0x004c79ff,false}, {.716f,.447f,.019f,.87f,0x00ffac58,true},
        {.733f,.459f,.014f,.65f,0x00598aff,false}, {.743f,.458f,.013f,.65f,0x00ffc16d,true},
        {.776f,.449f,.016f,.68f,0x005f91ff,false},
        {.873f,.431f,.019f,.76f,0x00598dff,false}, {.889f,.430f,.021f,.76f,0x00ffc69b,true},
    };
    for (const auto& light:lights) {
        const float wave=light.blue ? blueWave : redWave;
        const float gain=visibility*light.level*(.10f+.78f*wave*wave);
        const unsigned ink=(static_cast<unsigned>(alpha*gain)<<24)|light.rgb;
        const float x=art.left+art.Width()*light.x, y=art.top+art.Height()*light.y;
        const float r=art.Width()*light.radius;
        PaintSplashArt(cache,view,glow,{x-r,y-r*.64f,x+r,y+r*.64f},ink);
    }
}

struct SplashDecor {
    SplashRect headerInk, footerInk, tag, shield;
};

SplashDecor FitSplashDecor(const SplashFrame& frame) {
    const auto& art=frame.picture;
    const auto& logo=frame.logo;
    const float footer=std::min(219.0f,art.Width()*.43f);
    const float wing=std::clamp((art.Width()*.5f-footer-30)*.72f,0.0f,55.0f);
    const float edge=art.left+19;
    const float y=(frame.promptY+frame.copyrightY)*.5f-2;
    return {{logo.left-8,logo.top-7,logo.right+8,frame.brandY+11},
            {320-footer,art.bottom-10,320+footer,frame.copyrightY+13},
            {edge,y-wing*.5f,edge+wing,y+wing*.5f},
            {art.right-19-wing,y-wing*.5f,art.right-19,y+wing*.5f}};
}

void PaintSplashAccents(void* cache,void* view,const SplashFrame& frame,unsigned alpha) {
    const auto decor=FitSplashDecor(frame);
    auto* brush=FindSplashTexture(0xb5bdbd24); // GRIT_LONG
    auto* underlay=FindSplashTexture(unlimited_split_screen::splashAlphaSpriteHash);
    PaintSplashArt(cache,view,underlay,decor.headerInk,((alpha*167/255)<<24)|0x141717);
    PaintSplashArt(cache,view,underlay,decor.footerInk,((alpha*188/255)<<24)|0x151919);

    const auto& panel=decor.footerInk;
    const float stripe=std::min(78.0f,panel.Width()*.19f);
    PaintSplashArt(cache,view,brush,{panel.left+16,frame.copyrightY+4,panel.left+16+stripe,frame.copyrightY+11},
                   ((alpha*165/255)<<24)|0x477883,true);
    PaintSplashArt(cache,view,brush,{panel.right-16-stripe,frame.copyrightY+4,panel.right-16,frame.copyrightY+11},
                   ((alpha*165/255)<<24)|0x477883,true);

    if (decor.tag.Width()>=30 && activeLayout.aspect>=1.3f) {
        PaintSplashArt(cache,view,FindSplashTexture(0x4e19a58b),decor.tag,((alpha*205/255)<<24)|0xb6d8e4);
        PaintSplashArt(cache,view,FindSplashTexture(0x79e20af8),decor.shield,((alpha*167/255)<<24)|0xa0c3d1);
    }
    if (splashSlideCount<2) return;
    constexpr float step=23;
    const float left=320-step*(splashSlideCount-1)*.5f;
    const float y=frame.copyrightY+11;
    const unsigned next=(splashSlide+1)%splashSlideCount;
    for (unsigned i=0;i<splashSlideCount;++i) {
        const float strength=i==splashSlide ? 1-splashBlend : i==next ? splashBlend : 0;
        const unsigned markerAlpha=static_cast<unsigned>(alpha*(.32f+.59f*strength));
        PaintSplashArt(cache,view,brush,{left+i*step-9,y,left+i*step+9,y+3},
                       (markerAlpha<<24)|0x72beef);
    }
}

void __fastcall RenderSplashQuad(void* cache,void*,float x0,float y0,float x1,float y1,float z,
                                float u0,float v0,float u1,float v1,const std::uint32_t* colors,DWORD material,void* view) {
    if (splashLayer==SplashLayer::Picture && colors && splashHd) {
        if (auto* picture=FindSplashTexture(unlimited_split_screen::splashBlendArtworkHash+splashPrimaryArt)) {
            const auto frame=CurrentSplashFrame();
            const unsigned alpha=colors[0]>>24;
            PaintFeatheredSplash(cache,view,picture,splashOverlay,frame.picture,colors[0]);
            PaintSplashPolice(cache,view,frame.picture,alpha);
            PaintSplashAccents(cache,view,frame,alpha);
            return;
        }
    }
    const std::uint32_t* ink=colors;
    std::uint32_t backdropInk[4]{};
    if (splashLayer!=SplashLayer::Stock) {
        const auto frame=CurrentSplashFrame();
        auto& matrix=HudField<D3DMATRIX>(cache,0x30);
        const auto& box=splashLayer==SplashLayer::Backdrop ? frame.viewport :
                        splashLayer==SplashLayer::Picture ? frame.picture : frame.logo;
        FitSplashImage(matrix,box);
        if (splashLayer==SplashLayer::Backdrop) {
            constexpr float artworkAspect=2.0f;
            const float visibleWidth=std::min(1.0f,activeLayout.aspect/artworkAspect);
            const float visibleHeight=std::min(1.0f,artworkAspect/activeLayout.aspect);
            u0=(1-visibleWidth)*.5f;
            u1=1-u0;
            v0=(1-visibleHeight)*.5f;
            v1=1-v0;
            if (colors) {
                for (unsigned i=0;i<4;++i) backdropInk[i]=(colors[i]&0xff000000)|0x00ffffff;
                ink=backdropInk;
            }
        }
    }
    using Draw=void(__thiscall*)(void*,float,float,float,float,float,float,float,float,float,const std::uint32_t*,DWORD,void*);
    GameFunction<Draw>(0x191460)(cache,x0,y0,x1,y1,z,u0,v0,u1,v1,ink,material,view);
    if (splashOverlay && ink) {
        const auto mix=static_cast<unsigned>(splashBlend*255+.5f);
        std::uint32_t overlay[4]{};
        for (unsigned i=0;i<4;++i) overlay[i]=((ink[i]>>24)*mix/255<<24)|(ink[i]&0x00ffffff);

        using Add=void(__thiscall*)(void*,float,float,float,float,float,float,float,float,float,
                                  const unsigned*,void*,void*);
        GameFunction<Add>(0x182820)(cache,x0,y0,x1,y1,z,u0,v0,u1,v1,overlay,splashOverlay,view);
    }
    if (splashLayer==SplashLayer::Picture && colors) {
        const auto frame=CurrentSplashFrame();
        PaintSplashPolice(cache,view,frame.picture,colors[0]>>24);
        PaintSplashAccents(cache,view,frame,colors[0]>>24);
    }
}

bool InstallResponsiveSplash() {
    constexpr std::uintptr_t imageCall=0x1a4613, quadCall=0x19a76b;
    constexpr std::uint8_t imageBytes[]{0xe8,0xe8,0x5e,0xff,0xff};
    constexpr std::uint8_t quadBytes[]{0xe8,0xf0,0x6c,0xff,0xff};
    if (!MatchGameBytes(imageCall,imageBytes,5) || !MatchGameBytes(quadCall,quadBytes,5)) return false;
    if (!RedirectCall(imageCall,0x19a500,reinterpret_cast<std::uintptr_t>(&RenderSplashImage))) return false;
    if (!RedirectCall(quadCall,0x191460,reinterpret_cast<std::uintptr_t>(&RenderSplashQuad))) {
        WriteGameBytes(imageCall,imageBytes,5);
        return false;
    }
    responsiveSplash=true;
    return true;
}

using SplashInput=UnlimitedPadPrompts::Style;
void ServiceResponsiveSplash() {
    if (!responsiveSplash) return;
    static void* visibleBrand=nullptr;
    static float aspect=0;
    static SplashInput style=SplashInput::Keyboard;

    auto* frontend=GameValue<void*>(0x51cadc);
    using Active=bool(__thiscall*)(void*,const char*);
    if (GameValue<int>(gameFlowStateRva)!=3 || !frontend ||
        !GameFunction<Active>(0x116b90)(frontend,splashPackage)) {
        visibleBrand=nullptr;
        splashStarted=0;
        return;
    }

    const auto previousArt=splashPrimaryArt;
    const auto previousBlend=splashBlend;
    const auto previousHd=splashHd;
    SelectSplashArt();

    auto* brand=FindHudObject(splashPackage,splashBrand);
    const auto current=UnlimitedPadPrompts::CurrentStyle();
    if (brand!=visibleBrand || aspect!=activeLayout.aspect || style!=current) {
        constexpr unsigned refs[]{splashMatte,splashPicture,splashLogo,splashBrand,splashCopyright};
        for (const auto hash:refs)
            if (auto* item=FindHudObject(splashPackage,hash)) MarkHudTransformDirty(item);
        visibleBrand=brand;
        aspect=activeLayout.aspect;
        style=current;
    } else {
        // FEng caches static quads. The bloom moves on the pursuit artwork and
        // both artwork layers change during a fade.
        const bool artChanged=previousArt!=splashPrimaryArt || previousBlend!=splashBlend || previousHd!=splashHd;
        if (artChanged)
            if (auto* item=FindHudObject(splashPackage,splashMatte)) MarkHudTransformDirty(item);
        if (artChanged || (splashHd && splashPrimaryArt==0))
            if (auto* item=FindHudObject(splashPackage,splashPicture)) MarkHudTransformDirty(item);
    }
}

} // namespace
