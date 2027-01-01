using Microsoft::WRL::ComPtr;
using Box=D2D1_RECT_F;
using Ink=D2D1_COLOR_F;
static Ink color(unsigned hex,float alpha=1) { return D2D1::ColorF(hex,alpha); }
static Box box(float x,float y,float w,float h) { return D2D1::RectF(x,y,x+w,y+h); }
static Ink paper() { return color(dark?0x172136:0xF6F9FD); }
static Ink group() { return color(dark?0x202D47:0xFFFFFF); }
static Ink controlInk() { return color(dark?0x2A3957:0xE6EDF6); }
static Ink contentInk() { return color(dark?0xF0F4FA:0x16243A); }
static Ink quietInk() { return color(dark?0xA5B4CC:0x566780); }
static Ink amber() { return color(dark?0xF4B860:0xB86A08); }
static Ink amberText() { return color(dark?0x2A1C05:0xFFFFFF); }

static Ink mixInk(Ink a,Ink b,float amount) {
    return {a.r+(b.r-a.r)*amount,a.g+(b.g-a.g)*amount,a.b+(b.b-a.b)*amount,1};
}
static Box pressBox(Box b) {
    const float x=(b.right-b.left)*.008f,y=(b.bottom-b.top)*.008f;
    return {b.left+x,b.top+y,b.right-x,b.bottom-y};
}
static Ink actionInk(Ink rest,float hover,bool down,bool gold=false) {
    if(down)return mixInk(rest,color(0x080D19),.27f);
    const auto target=color(gold?(dark?0xFFE1A3:0xD99337):(dark?0x4B6085:0xC0CEE1));
    return mixInk(rest,target,hover);
}

static std::wstring latinDigits(std::wstring value) {
    for(auto &c:value) {
        if(c>=0x660 && c<=0x669) c=wchar_t(L'0'+c-0x660);
        else if(c>=0x6f0 && c<=0x6f9) c=wchar_t(L'0'+c-0x6f0);
    }
    return value;
}

static bool animateUI() {
    BOOL allowed=FALSE;
    return SystemParametersInfoW(SPI_GETCLIENTAREAANIMATION,0,&allowed,0) && allowed;
}
static ComPtr<ID2D1Factory> drawingFactory;
static ComPtr<IDWriteFactory5> writingFactory;
static ComPtr<IDWriteFontCollection1> localFonts;
static ComPtr<IDWriteInMemoryFontFileLoader> embeddedFonts;
static void releaseDrawing() {
    localFonts.Reset();
    if(embeddedFonts)writingFactory->UnregisterFontFileLoader(embeddedFonts.Get());
    embeddedFonts.Reset();writingFactory.Reset();drawingFactory.Reset();
}
static const void *embedded(int id,DWORD &size) {
    const auto resource=FindResourceW(nullptr,MAKEINTRESOURCEW(id),RT_RCDATA);
    size=resource?SizeofResource(nullptr,resource):0;
    return size?LockResource(LoadResource(nullptr,resource)):nullptr;
}
static bool initDrawing() {
    if(drawingFactory && writingFactory) return true;
    if(FAILED(D2D1CreateFactory(D2D1_FACTORY_TYPE_SINGLE_THREADED,drawingFactory.GetAddressOf())) ||
       FAILED(DWriteCreateFactory(DWRITE_FACTORY_TYPE_SHARED,__uuidof(IDWriteFactory5),
        reinterpret_cast<IUnknown **>(writingFactory.GetAddressOf())))) return false;
    ComPtr<IDWriteFontSetBuilder1> builder;
    wchar_t path[MAX_PATH]{};
    if(FAILED(writingFactory->CreateFontSetBuilder(builder.GetAddressOf())) ||
       !GetModuleFileNameW(nullptr,path,ARRAYSIZE(path)) || !PathRemoveFileSpecW(path)) return true;
    if(SUCCEEDED(writingFactory->CreateInMemoryFontFileLoader(embeddedFonts.GetAddressOf())))
        writingFactory->RegisterFontFileLoader(embeddedFonts.Get());
    int id=100;
    for(LPCWSTR name:{L"IBMPlexSansArabic-Regular.ttf",L"IBMPlexSansArabic-Medium.ttf",
        L"IBMPlexSansArabic-SemiBold.ttf",L"AmiriQuran-Regular.ttf"}) {
        ComPtr<IDWriteFontFile> file;
        const auto full=std::wstring(path)+L"\\"+name;
        DWORD length=0;
        const auto data=embedded(++id,length);
        if((embeddedFonts && data && SUCCEEDED(embeddedFonts->CreateInMemoryFontFileReference(
            writingFactory.Get(),data,length,nullptr,file.GetAddressOf()))) ||
            SUCCEEDED(writingFactory->CreateFontFileReference(full.c_str(),nullptr,file.ReleaseAndGetAddressOf())))
            builder->AddFontFile(file.Get());
    }
    ComPtr<IDWriteFontSet> fontSet;
    if(SUCCEEDED(builder->CreateFontSet(fontSet.GetAddressOf())))
        writingFactory->CreateFontCollectionFromFontSet(fontSet.Get(),localFonts.GetAddressOf());
    return true;
}
struct Surface {
    ComPtr<ID2D1DCRenderTarget> dc;
    ComPtr<ID2D1SolidColorBrush> brush;
    bool active=false;
    Surface(HDC target,RECT bounds,float factor) {
        if(!initDrawing()) return;
        auto props=D2D1::RenderTargetProperties(D2D1_RENDER_TARGET_TYPE_SOFTWARE,
            D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM,D2D1_ALPHA_MODE_IGNORE));
        if(FAILED(drawingFactory->CreateDCRenderTarget(&props,dc.GetAddressOf())) ||
           FAILED(dc->BindDC(target,&bounds)) || FAILED(dc->CreateSolidColorBrush(paper(),brush.GetAddressOf()))) return;
        dc->SetTransform(D2D1::Matrix3x2F::Scale(factor,factor));
        dc->SetTextAntialiasMode(D2D1_TEXT_ANTIALIAS_MODE_GRAYSCALE);
        dc->BeginDraw();
        active=true;
    }
    ~Surface() { if(active) dc->EndDraw(); }
    ID2D1SolidColorBrush *ink(Ink c) { brush->SetColor(c); return brush.Get(); }
    void fill(Box b,Ink c,float radius=0) {
        if(radius) dc->FillRoundedRectangle(D2D1::RoundedRect(b,radius,radius),ink(c));
        else dc->FillRectangle(b,ink(c));
    }
    void outline(Box b,Ink c,float radius=8) { dc->DrawRoundedRectangle(D2D1::RoundedRect(b,radius,radius),ink(c)); }
    void dot(float x,float y,float r,Ink c) { dc->FillEllipse(D2D1::Ellipse(D2D1::Point2F(x,y),r,r),ink(c)); }
    void stroke(float x,float y,float xx,float yy,Ink c,float w=1) {
        dc->DrawLine(D2D1::Point2F(x,y),D2D1::Point2F(xx,yy),ink(c),w);
    }
    static ComPtr<IDWriteTextLayout> layout(const std::wstring &raw,float w,float h,float size,bool rtl=false,
        bool bold=false,bool wrap=false,bool scripture=false,bool center=false) {
        const auto text=latinDigits(raw);
        ComPtr<IDWriteTextFormat> format;
        LPCWSTR family=scripture ? L"Amiri Quran" : L"IBM Plex Sans Arabic";
        const auto weight=bold?DWRITE_FONT_WEIGHT_SEMI_BOLD:DWRITE_FONT_WEIGHT_NORMAL;
        if(!localFonts || FAILED(writingFactory->CreateTextFormat(family,localFonts.Get(),weight,
            DWRITE_FONT_STYLE_NORMAL,DWRITE_FONT_STRETCH_NORMAL,size,rtl?L"ar-DZ":L"en-GB",format.GetAddressOf())))
            writingFactory->CreateTextFormat(L"Segoe UI",nullptr,weight,DWRITE_FONT_STYLE_NORMAL,
                DWRITE_FONT_STRETCH_NORMAL,size,L"en-GB",format.GetAddressOf());
        ComPtr<IDWriteTextLayout> result;
        if(!format) return result;
        format->SetReadingDirection(rtl?DWRITE_READING_DIRECTION_RIGHT_TO_LEFT:DWRITE_READING_DIRECTION_LEFT_TO_RIGHT);
        format->SetTextAlignment(center?DWRITE_TEXT_ALIGNMENT_CENTER:DWRITE_TEXT_ALIGNMENT_LEADING);
        format->SetParagraphAlignment(wrap?DWRITE_PARAGRAPH_ALIGNMENT_NEAR:DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
        format->SetWordWrapping(wrap?DWRITE_WORD_WRAPPING_WRAP:DWRITE_WORD_WRAPPING_NO_WRAP);
        writingFactory->CreateTextLayout(text.c_str(),UINT32(text.size()),format.Get(),std::max(1.f,w),std::max(1.f,h),result.GetAddressOf());
        ComPtr<IDWriteTypography> numbers;
        if(result && SUCCEEDED(writingFactory->CreateTypography(numbers.GetAddressOf()))) {
            numbers->AddFontFeature({DWRITE_FONT_FEATURE_TAG_TABULAR_FIGURES,1});
            result->SetTypography(numbers.Get(),{0,UINT32(text.size())});
        }
        return result;
    }
    void text(const std::wstring &s,Box b,float size,Ink c,bool rtl=false,bool bold=false,bool wrap=false,bool scripture=false,bool center=false) {
        auto l=layout(s,b.right-b.left,b.bottom-b.top,size,rtl,bold,wrap,scripture,center);
        if(l) dc->DrawTextLayout(D2D1::Point2F(b.left,b.top),l.Get(),ink(c),D2D1_DRAW_TEXT_OPTIONS_NONE);
    }
    void gradient(Box b,const D2D1_GRADIENT_STOP *stops,UINT count) {
        ComPtr<ID2D1GradientStopCollection> colors;
        ComPtr<ID2D1LinearGradientBrush> gradient;
        if(SUCCEEDED(dc->CreateGradientStopCollection(stops,count,colors.GetAddressOf())) &&
           SUCCEEDED(dc->CreateLinearGradientBrush(D2D1::LinearGradientBrushProperties(
               D2D1::Point2F(0,b.top),D2D1::Point2F(0,b.bottom)),colors.Get(),gradient.GetAddressOf())))
            dc->FillRectangle(b,gradient.Get());
    }
};

static int previewSky=-1;
struct SkyPaint { Ink stops[3]; float stars; };
static Ink blendLight(Ink a,Ink b,float t) {
    const auto channel=[&](float x,float y){return std::sqrt(x*x*(1-t)+y*y*t);};
    return {channel(a.r,b.r),channel(a.g,b.g),channel(a.b,b.b),1};
}
static Ink blendSkyLab(Ink a,Ink b,float t) {
    if(t<=0)return a;
    if(t>=1)return b;
    const auto linear=[](float x){return x<=.04045f?x/12.92f:std::pow((x+.055f)/1.055f,2.4f);};
    const auto lab=[&](Ink c) {
        const float r=linear(c.r),g=linear(c.g),b=linear(c.b);
        const float l=std::cbrt(.41222147f*r+.53633254f*g+.05144599f*b);
        const float m=std::cbrt(.21190350f*r+.68069955f*g+.10739696f*b);
        const float s=std::cbrt(.08830246f*r+.28171884f*g+.62997870f*b);
        return Ink{.21045426f*l+.79361779f*m-.00407205f*s,
            1.97799850f*l-2.42859221f*m+.45059371f*s,
            .02590404f*l+.78277177f*m-.80867577f*s,1};
    };
    const auto v=mixInk(lab(a),lab(b),t);
    const auto cube=[](float x){return x*x*x;};
    const float l=cube(v.r+.39633778f*v.g+.21580376f*v.b);
    const float m=cube(v.r-.10556135f*v.g-.06385417f*v.b);
    const float s=cube(v.r-.08948418f*v.g-1.29148555f*v.b);
    const auto srgb=[](float x){
        x=std::clamp(x,0.f,1.f);
        return x<=.0031308f?12.92f*x:1.055f*std::pow(x,1.f/2.4f)-.055f;
    };
    return {srgb(4.07674166f*l-3.30771159f*m+.23096993f*s),
        srgb(-1.26843800f*l+2.60975740f*m-.34131940f*s),
        srgb(-.00419609f*l-.70341861f*m+1.70761470f*s),1};
}
static SkyPaint prayerSky(int prayer) {
    static constexpr unsigned colors[6][3]={
        {0x101E4B,0x292E68,0xC36F71},{0x67345B,0xAE5972,0xF4B06B},
        {0x165C9F,0x277FC4,0x63B0E8},{0x194D86,0x386395,0xE4A56B},
        {0x342351,0x91465F,0xEE9256},{0x09132F,0x182852,0x303B70}};
    return {{color(colors[prayer][0]),color(colors[prayer][1]),color(colors[prayer][2])},
        prayer==0?.62f:prayer==5?1.f:0.f};
}
static SkyPaint blendSky(SkyPaint a,SkyPaint b,float t) {
    for(int i=0;i<3;++i)a.stops[i]=blendSkyLab(a.stops[i],b.stops[i],t);
    a.stars+=(b.stars-a.stars)*t;
    return a;
}
static SkyPaint liveSky(int64_t now) {
    if(previewSky>=0)return prayerSky(previewSky);
    int phase=5;float blend=0;
    for(int i=0;i<6;++i) {
        const auto at=timetable[6+i];
        if(at&&now>=at-1500){phase=(i+5)%6;blend=std::clamp(float(now-(at-1500))/1500,0.f,1.f);}
    }
    return blendSky(prayerSky(phase),prayerSky((phase+1)%6),blend);
}
static void paintSky(Surface &s,Box bounds,SkyPaint sky) {
    D2D1_GRADIENT_STOP stops[3]{};
    for(int i=0;i<3;++i)stops[i]={i*.5f,sky.stops[i]};
    s.gradient(bounds,stops,3);
    const D2D1_GRADIENT_STOP shade[]={{0,color(0x08142C,.57f)},{.46f,color(0x08142C,.49f)},{1,color(0x08142C,.05f)}};
    s.gradient(bounds,shade,3);
    if(sky.stars>.01f)for(int i=0;i<24;++i) {
        const float x=float((i*137+29)%353)/360,y=.38f+float((i*41+17)%103)/420;
        s.dot(bounds.left+(bounds.right-bounds.left)*x,bounds.top+(bounds.bottom-bounds.top)*y,
            i%5==0?1.05f:.58f,color(0xFFF2DA,sky.stars*(i%3==0?.52f:.31f)));
    }
}
