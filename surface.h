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
    ComPtr<IDWriteTextLayout> layout(const std::wstring &raw,float w,float h,float size,bool rtl=false,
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
static void paintSky(Surface &s,Box bounds,int64_t now,int fixedPhase=-1) {
    static constexpr unsigned colors[5][3]={
        {0x1B2450,0x4B4A86,0xB87A8C},{0x1F69B3,0x3E86C7,0x5DA3DA},{0x2F6BA8,0x6F93B0,0xD9A866},
        {0x3B2A63,0xA84A68,0xE88F57},{0x0C1533,0x19264D,0x263768}};
    static constexpr int prayers[]={0,2,3,4,5};
    int phase=4; float blend=0;
    for(int i=0;i<5;++i) {
        const auto at=timetable[6+prayers[i]];
        if(at && now>=at-1800) {
            phase=(i+4)%5;
            blend=std::clamp(float(now-(at-1800))/1800,0.f,1.f);
        }
    }
    if(fixedPhase>=0||previewSky>=0) { phase=fixedPhase>=0?fixedPhase:previewSky; blend=0; }
    D2D1_GRADIENT_STOP stops[3]{};
    for(int i=0;i<3;++i) {
        const auto a=color(colors[phase][i]), b=color(colors[(phase+1)%5][i]);
        stops[i]={i*.5f,{a.r+(b.r-a.r)*blend,a.g+(b.g-a.g)*blend,a.b+(b.b-a.b)*blend,1}};
    }
    s.gradient(bounds,stops,3);
    const D2D1_GRADIENT_STOP shade[]={{0,color(0x08142C,.60f)},{.44f,color(0x08142C,.55f)},{1,color(0x08142C,0)}};
    s.gradient(bounds,shade,3);
}
