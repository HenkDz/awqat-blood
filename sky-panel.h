static constexpr int panelWidth=360, panelHeight=632;
static bool panelHot, panelDown;
static ULONGLONG panelHoverAt;
static float panelHoverFrom;
static float panelHoverAmount() {
    const float end=panelHot?1.f:0.f;
    const auto progress=std::min(1.f,float(GetTickCount64()-panelHoverAt)/(panelHot?100.f:150.f));
    return panelHoverFrom+(end-panelHoverFrom)*progress;
}
static Box panelAction() { return box(settings.arabic?16:300,590,44,40); }
static bool inside(Box r,float x,float y) {return x>=r.left && x<r.right && y>=r.top && y<r.bottom;}
static bool panelActionAt(LPARAM l) {
    const float f=float(dpi)/96*panelShrink;
    return inside(panelAction(),GET_X_LPARAM(l)/f,GET_Y_LPARAM(l)/f);
}

static std::wstring durationText(int64_t minutes,bool rtl) {
    const auto unit=[&](int64_t n,bool hours){
        if(!rtl)return std::to_wstring(n)+(hours?(n==1?L" hour":L" hours"):(n==1?L" minute":L" minutes"));
        if(n==1)return std::wstring(hours?L"ساعة":L"دقيقة");
        if(n==2)return std::wstring(hours?L"ساعتين":L"دقيقتين");
        const bool few=n%100>=3 && n%100<=10;
        return std::to_wstring(n)+(hours?(few?L" ساعات":L" ساعة"):(few?L" دقائق":L" دقيقة"));
    };
    const auto hours=minutes/60, remainder=minutes%60;
    std::wstring result=rtl?L"بعد ":L"In ";
    if(!hours)return result+unit(remainder,false);
    result+=unit(hours,true);
    if(remainder)result+=(rtl?L" و":L" and ")+unit(remainder,false);
    return result;
}
static void drawSkyPanel(HWND window,HDC target) {
    RECT bounds{};
    GetClientRect(window,&bounds);
    Surface s(target,bounds,float(dpi)/96*panelShrink);
    if(!s.active) return;
    s.dc->Clear(paper());
    const bool rtl=settings.arabic;
    const auto now=sampled;
    paintSky(s,box(0,0,360,190),now);
    const auto white=color(0xFFFFFF);
    s.text(summaryName,box(rtl?117:22,22,221,45),30,white,rtl,true);
    s.text(L"\u200E"+summaryTime+L"\u200E",box(rtl?22:247,22,92,45),30,white,false,true,false,false,true);
    if(nextIndex>=0) {
        const auto mins=std::max<int64_t>(0,(timetable[nextIndex]-now+59)/60);
        const auto caption=durationText(mins,rtl);
        s.text(caption,box(22,68,316,28),15,white,rtl);
    }
    const auto news=updateLine();
    if(!news.empty()) {
        s.fill(box(94,168,172,19),color(0x0C1533,.76f),9);
        s.text(news,box(94,168,172,19),12,white,rtl,false,false,false,true);
    }
    const int start=int((shownDay-scheduleDay)/secondsPerDay+1)*6;
    constexpr int horizonDay=6;
    if(timetable[horizonDay] && timetable[horizonDay+5]>timetable[horizonDay]) {
        const auto dawn=timetable[horizonDay], night=timetable[horizonDay+5];
        const auto point=[&](float p) {return D2D1::Point2F(rtl?332-304*p:28+304*p,164-44*std::sin(3.14159265f*p));};
        const auto fraction=[&](int64_t at) {return std::clamp(float(at-dawn)/float(night-dawn),0.f,1.f);};
        s.stroke(24,164,336,164,color(0xFFFFFF,.36f));
        for(int step=1;step<=48;++step) {
            const auto a=point(float(step-1)/48), b=point(float(step)/48);
            s.stroke(a.x,a.y,b.x,b.y,color(0xFFFFFF,.62f),1.15f);
        }
        for(int i=0;i<6;++i) {
            const auto p=point(fraction(timetable[horizonDay+i]));
            s.dot(p.x,p.y,i+horizonDay==nextIndex?3:2.25f,white);
        }
        const auto p=point(fraction(now));
        if(now<timetable[start+1] || now>=timetable[start+4]) {
            s.dot(p.x,p.y,7,color(0xFFF7E8));
            s.dot(p.x+3,p.y-3,6,color(0x465779));
        } else {
            for(int r=13;r>=7;--r) s.dot(p.x,p.y,float(r),color(0xFFE0A0,.09f));
            s.dot(p.x,p.y,6,color(0xFFF2C0));
        }
    }
    const auto date=calendar(shownDay);
    wchar_t weekday[32]{};
    GetDateFormatEx(rtl?L"ar-DZ":L"en-GB",0,&date,L"dddd",weekday,ARRAYSIZE(weekday),nullptr);
    s.text(std::wstring(weekday)+L" "+hijriText(shownDay),box(rtl?120:20,199,220,36),15,contentInk(),rtl,true);
    s.text(settings.place,box(rtl?20:240,199,100,36),14,quietInk(),!rtl);
    for(int i=0;i<6;++i) {
        const float y=240+i*40.f;
        const int index=start+i;
        const bool upcoming=index==nextIndex;
        const auto at=index>=0 && index<ARRAYSIZE(timetable)?timetable[index]:0;
        if(upcoming) s.fill(box(12,y+1,336,38),color(dark?0x493820:0xFFF0D9),9);
        const auto tone=upcoming?amber():at && at<=now?quietInk():contentInk();
        s.text(names[rtl][i],box(rtl?176:24,y,160,40),15,tone,rtl,upcoming);
        s.text(timeText(at),box(rtl?21:274,y,64,40),15,tone,false,upcoming,false,false,true);
    }
    s.stroke(22,488,338,488,controlInk());
    s.text(L"إِنَّ ٱلصَّلَوٰةَ كَانَتْ عَلَى",box(16,491,328,36),24,contentInk(),true,false,false,true,true);
    s.text(L"ٱلْمُؤْمِنِينَ كِتَـٰبًا مَّوْقُوتًا",box(16,541,328,36),24,contentInk(),true,false,false,true,true);
    s.text(tr(L"An-Nisa \u200E4:103\u200E",L"النساء \u200E4:103\u200E"),box(66,587,228,30),12,quietInk(),rtl,false,false,false,true);
    const auto action=panelDown?pressBox(panelAction()):panelAction();
    s.fill(action,actionInk(group(),panelHoverAmount(),panelDown),9);
    s.text(L"⚙",action,20,contentInk(),false,false,false,false,true);
}
