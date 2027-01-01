static constexpr int panelWidth=360, panelHeight=676;
static constexpr float panelMargin=22, panelEdge=panelWidth-panelMargin;
static bool panelHot, panelDown, panelGearFocus, previewNoVerse;
static float panelFooterY() { return previewNoVerse?558.f:644.f; }
static ULONGLONG panelHoverAt;
static float panelHoverFrom;
static float panelHoverAmount() {
    const float end=panelHot?1.f:0.f;
    const auto progress=std::min(1.f,float(GetTickCount64()-panelHoverAt)/(panelHot?100.f:150.f));
    return panelHoverFrom+(end-panelHoverFrom)*progress;
}
static Box panelAction() { return box(settings.arabic?14:310,panelFooterY()-18,36,36); }
static void panelGear(Surface &s) {
    const auto hit=panelAction();
    const float hover=panelHoverAmount();
    if(hover>0 || panelDown)
        s.fill(panelDown?pressBox(hit):hit,actionInk(group(),hover,panelDown),9);
    if(panelGearFocus && GetFocus()==panel)s.outline(hit,amber(),9);
    const float x=(hit.left+hit.right)*.5f, footerY=panelFooterY();
    // Eight shallow teeth follow the same 1.25 px stroke as the inner ring.
    const auto point=[&](int i){
        const float angle=(i+.5f)*.19634954f;
        const float radius=i%4==1 || i%4==2 ? 9.5f : 7.4f;
        return D2D1::Point2F(x+radius*std::cos(angle),footerY+radius*std::sin(angle));
    };
    const auto ink=quietInk();
    for(int i=0;i<32;++i) {
        const auto a=point(i), b=point((i+1)%32);
        s.stroke(a.x,a.y,b.x,b.y,ink,1.25f);
    }
    s.dc->DrawEllipse(D2D1::Ellipse(D2D1::Point2F(x,footerY),3.25f,3.25f),s.ink(ink),1.25f);
}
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
static std::wstring timeAgo(int64_t seconds,bool rtl) {
    const auto duration=durationText(seconds/60,rtl);
    return rtl?L"منذ "+duration.substr(4):duration.substr(3)+L" ago";
}
static constexpr float horizonY=170;
static constexpr int skySteps=144;
static struct PanelSky {
    int64_t day=0,from=0,to=0;
    double latitude=0,longitude=0, altitude[skySteps+1]{};
    int64_t times[6]{};
    float dots[6]{};
    float axis[6]{};
    int order[6]{};
    bool ready=false;
} skyPlot;

static float skyFraction(int64_t time,const PanelSky &skyPlot=::skyPlot) {
    return std::clamp(float(time-skyPlot.from)/float(std::max<int64_t>(1,skyPlot.to-skyPlot.from)),0.f,1.f);
}
static void prepareSky(PanelSky &skyPlot=::skyPlot,int64_t day=shownDay) {
    const int start=int((day-scheduleDay)/secondsPerDay+1)*6;
    int64_t times[6]{};
    if(start>=0&&start+5<ARRAYSIZE(timetable))std::copy_n(timetable+start,6,times);
    if(skyPlot.day==day&&skyPlot.latitude==settings.lat&&skyPlot.longitude==settings.lon&&
        std::equal(times,times+6,skyPlot.times))return;
    skyPlot={};
    skyPlot.day=day;skyPlot.latitude=settings.lat;skyPlot.longitude=settings.lon;
    std::copy_n(times,6,skyPlot.times);
    auto midnight=[](int64_t day) {
        auto local=calendar(day);SYSTEMTIME utc{};
        return TzSpecificLocalTimeToSystemTimeEx(&zone,&local,&utc)?seconds(utc):day;
    };
    skyPlot.from=midnight(day);
    skyPlot.to=midnight(day+secondsPerDay);
    if(start>0&&start<=18&&sampled<skyPlot.from&&timetable[start-1])
        skyPlot.from=std::min(skyPlot.from,timetable[start-1]);
    for(const auto time:times)if(time){skyPlot.from=std::min(skyPlot.from,time-1800);skyPlot.to=std::max(skyPlot.to,time+1800);}
    if(!settings.valid()||skyPlot.to<=skyPlot.from)return;
    skyPlot.ready=awqat_heights(windowsEpoch+double(day/secondsPerDay),settings.lat,settings.lon,
        double(skyPlot.from-day)/secondsPerDay,double(skyPlot.to-skyPlot.from)/secondsPerDay/skySteps,
        skyPlot.altitude,ARRAYSIZE(skyPlot.altitude))!=0;
    constexpr float gap=11.f/316;
    float previous=0;
    for(int i=0;i<6;++i){skyPlot.order[i]=i;if(times[i])skyPlot.dots[i]=skyFraction(times[i],skyPlot);}
    std::stable_sort(skyPlot.order,skyPlot.order+6,[&](int a,int b){return times[a]<times[b];});
    for(int rank=0;rank<6;++rank) {
        const int i=skyPlot.order[rank];
        if(times[i])skyPlot.axis[i]=previous=std::clamp(skyPlot.dots[i],previous+gap,1-(6-rank)*gap);
    }
}
static float solarAt(float fraction,const PanelSky &skyPlot) {
    const float sample=std::clamp(fraction,0.f,1.f)*skySteps;
    const int index=std::min(skySteps-1,int(sample));
    return float(skyPlot.altitude[index]+(skyPlot.altitude[index+1]-skyPlot.altitude[index])*(sample-index));
}
static float skyElevation(float p,const PanelSky &skyPlot=::skyPlot) {
    if(!skyPlot.times[1]||!skyPlot.times[4]||skyPlot.dots[4]<=skyPlot.dots[1])return solarAt(p,skyPlot)+.833f;
    const float rise=skyPlot.dots[1],set=skyPlot.dots[4];
    const float boundary=solarAt(rise,skyPlot)+(solarAt(set,skyPlot)-solarAt(rise,skyPlot))*std::clamp((p-rise)/(set-rise),0.f,1.f);
    return solarAt(p,skyPlot)-boundary;
}
static D2D1_POINT_2F skyPoint(float p,const PanelSky &skyPlot=::skyPlot) {
    const float h=skyElevation(p,skyPlot);
    const float height=h>=0?82*h/(h+18):26*std::tanh(-h/18);
    float lo=0,x0=0,hi=1,x1=1;
    for(int i:skyPlot.order)if(skyPlot.times[i]) {
        if(skyPlot.dots[i]>=p){hi=skyPlot.dots[i];x1=skyPlot.axis[i];break;}
        lo=skyPlot.dots[i];x0=skyPlot.axis[i];
    }
    const float x=hi>lo?x0+(x1-x0)*(p-lo)/(hi-lo):x1;
    return D2D1::Point2F(settings.arabic?338-316*x:22+316*x,horizonY+(h>=0?-height:height));
}
static int panelPick=-1,panelHover=-1,panelKeyboard=-1;
static ULONGLONG panelEnter,panelChanged,panelIdle;
static SkyPaint panelSkyFrom{};
static bool skyViaAsr;
static float orbitFrom,moonFrom;
static float headerFrom[7]{1},rowFrom=-1;
static float ease(ULONGLONG since,float duration) {
    const float t=since?std::min(1.f,float(GetTickCount64()-since)/duration):1.f;
    return t*t*(3-2*t);
}
static float headerWeight(int i) {
    const float p=ease(panelChanged,205);
    return headerFrom[i]*(1-p)+(i==panelPick+1?p:0);
}
static float panelRowPosition() {
    const auto next=int(nextIndex)-int((shownDay-scheduleDay)/secondsPerDay+1)*6;
    const float target=panelPick>=0?float(panelPick):next>=0&&next<6?float(next):0.f;
    return rowFrom<0?target:rowFrom+(target-rowFrom)*ease(panelChanged,220);
}
static SkyPaint panelSkyNow() {
    const auto current=skyFraction(sampled);
    const auto settled=panelPick>=0?prayerSky(panelPick):
        skyPlot.ready&&!skyPlot.times[1]&&skyElevation(current)>0?prayerSky(2):liveSky(sampled);
    const auto p=ease(panelChanged,510);
    if(skyViaAsr&&p<1) {
        const auto asr=prayerSky(3);
        return p<.5f?blendSky(panelSkyFrom,asr,p*2):blendSky(asr,settled,(p-.5f)*2);
    }
    return p>=1?settled:blendSky(panelSkyFrom,settled,p);
}
static float panelOrbit() {
    const auto to=panelPick>=0?skyPlot.dots[panelPick]:skyFraction(sampled);
    return orbitFrom+(to-orbitFrom)*ease(panelChanged,510);
}
static float panelMoon() {
    const float target=panelPick>=0?(panelPick==5||panelPick==0?1.f:0.f):
        skyElevation(skyFraction(sampled))<0?1.f:0.f;
    return moonFrom+(target-moonFrom)*ease(panelChanged,510);
}
static void renewPanelSelection() {
    if(panelPick<0)return;
    panelIdle=GetTickCount64()+8000;
    SetTimer(panel,10,8000,nullptr);
}
static void selectPanel(int index) {
    if(index==panelPick)return;
    prepareSky();
    if(index>=0&&!skyPlot.times[index])return;
    panelSkyFrom=panelSkyNow();orbitFrom=panelOrbit();moonFrom=panelMoon();
    skyViaAsr=ease(panelChanged,510)>=1&&((panelPick==2&&index==4)||(panelPick==4&&index==2));
    float snapshot[7];
    for(int i=0;i<7;++i)snapshot[i]=headerWeight(i);
    std::copy_n(snapshot,7,headerFrom);
    rowFrom=panelRowPosition();
    panelPick=index;
    panelChanged=animateUI()?GetTickCount64():0;
    if(index<0)KillTimer(panel,10);else renewPanelSelection();
    NotifyWinEvent(EVENT_OBJECT_SELECTION,panel,OBJID_CLIENT,index<0?CHILDID_SELF:index+2);
}
static float dotFrom[6]{};
static ULONGLONG dotChanged;
static float dotGlow(int i) {
    const float p=ease(dotChanged,155);
    return dotFrom[i]*(1-p)+((panelHover==i||panelKeyboard==i)?p:0);
}
static void hoverPanel(int index,bool keyboard=false) {
    const int hover=keyboard?-1:index,key=keyboard?index:-1;
    if(hover==panelHover&&key==panelKeyboard)return;
    float snapshot[6];
    for(int i=0;i<6;++i)snapshot[i]=dotGlow(i);
    std::copy_n(snapshot,6,dotFrom);
    panelHover=hover;panelKeyboard=key;
    dotChanged=animateUI()?GetTickCount64():0;
    if(key>=0)NotifyWinEvent(EVENT_OBJECT_FOCUS,panel,OBJID_CLIENT,key+2);
}
static int panelHit(LPARAM l) {
    prepareSky();
    const float f=float(dpi)/96*panelShrink;
    const float x=GET_X_LPARAM(l)/f,y=GET_Y_LPARAM(l)/f;
    if(x>=12&&x<348&&y>=284&&y<524)return std::min(5,int((y-284)/40));
    if(!skyPlot.ready)return -1;
    int best=-1;
    float distance=14*14;
    for(int i=0;i<6;++i)if(skyPlot.times[i]) {
        const auto p=skyPoint(skyPlot.dots[i]);
        const float dx=x-p.x,dy=y-p.y,d=dx*dx+dy*dy;
        if(d<distance){best=i;distance=d;}
    }
    return best;
}
static void panelMotion() {
    InvalidateRect(panel,nullptr,FALSE);
    if(ease(panelEnter,500)<1||ease(panelChanged,510)<1||ease(dotChanged,155)<1)SetTimer(panel,9,15,nullptr);
}
static void panelLeave() {
    hoverPanel(-1);renewPanelSelection();
    panelMotion();
}
static void openPanelMotion() {
    panelPick=panelHover=panelKeyboard=-1;
    panelGearFocus=false;
    panelEnter=animateUI()?GetTickCount64():0;
    panelChanged=dotChanged=0;rowFrom=-1;
    skyViaAsr=false;
    KillTimer(panel,10);
    prepareSky();panelMotion();
}
static void drawSkyPanel(HWND window,HDC target) {
    RECT bounds{};
    GetClientRect(window,&bounds);
    Surface s(target,bounds,float(dpi)/96*panelShrink);
    if(!s.active) return;
    s.dc->Clear(paper());
    const bool rtl=settings.arabic;
    const auto now=sampled;
    const int start=int((shownDay-scheduleDay)/secondsPerDay+1)*6;
    prepareSky();
    const float current=skyFraction(now);
    paintSky(s,box(0,0,360,234),panelSkyNow());
    for(int i=0;i<7;++i) {
        const float opacity=headerWeight(i);
        if(opacity<.01f)continue;
        const auto white=color(0xFFFFFF,opacity);
        const auto at=i?skyPlot.times[i-1]:nextIndex>=0?timetable[nextIndex]:0;
        s.text(i?names[rtl][i-1]:summaryName,box(rtl?117:panelMargin,18,221,45),30,white,rtl,true);
        s.text(L"\u200E"+(i?timeText(at):summaryTime)+L"\u200E",
            box(rtl?panelMargin:panelEdge-100,18,100,45),30,white,!rtl,true);
        if(at) {
            const auto caption=at<now?timeAgo(now-at,rtl):durationText((at-now+59)/60,rtl);
            s.text(caption,box(panelMargin,61,panelEdge-panelMargin,22),15,white,rtl);
        }
        if(!i&&previousIndex>=0) {
            const auto caption=std::wstring(names[rtl][previousIndex%6])+L" · "+timeAgo(now-timetable[previousIndex],rtl);
            s.text(caption,box(panelMargin,82,panelEdge-panelMargin,20),14,color(0xF0F4FA,opacity),rtl);
        }
    }
    if(skyPlot.ready) {
        const float entrance=ease(panelEnter,500);
        for(int glow=5;glow>=1;--glow)
            s.stroke(0,horizonY,360,horizonY,color(0xFFE2A3,.034f),float(glow*2));
        s.stroke(0,horizonY,360,horizonY,color(0xF8E5BC,.55f));
        for(int n=1;n<=skySteps;++n) {
            const float a=float(n-1)/skySteps,b=std::min(entrance,float(n)/skySteps);
            if(b<=a)break;
            const auto from=skyPoint(a),to=skyPoint(b);
            const bool below=(from.y+to.y)*.5f>horizonY;
            s.stroke(from.x,from.y,to.x,to.y,color(0xFFFFFF,below?.33f:.72f),below?.8f:1.45f);
        }
        const float moon=panelMoon();
        const float orbStart=moon>.5f?(current<.5f?0.f:1.f):skyPlot.times[1]?skyPlot.dots[1]:0.f;
        const auto orb=skyPoint(orbStart+(panelOrbit()-orbStart)*entrance);
        const auto focal=blendLight(color(0xFFF2C0),color(0xDFEBFF),moon);
        for(int r=12;r>=6;--r)s.dot(orb.x,orb.y,float(r),color(0xFFE0B0,.08f));
        s.dot(orb.x,orb.y,5.6f,focal);
        if(moon>.01f)s.dot(orb.x+2.8f,orb.y-2.7f,4.5f,color(0x172A50,moon));
        const float ghost=std::min(1.f,std::abs(panelOrbit()-current)*24);
        if(ghost>.01f){
            const auto nowDot=skyPoint(current);
            s.outline(box(nowDot.x-4,nowDot.y-4,8,8),color(0xF0F4FA,.63f*ghost),4);
        }
        for(int i=0;i<6;++i)if(skyPlot.times[i]&&skyPlot.dots[i]<=entrance) {
            const auto point=skyPoint(skyPlot.dots[i]);
            const bool upcoming=start+i==nextIndex;
            const float glow=std::max(dotGlow(i),panelPick==i?.8f:0.f);
            if(glow>.01f)s.dot(point.x,point.y,5+2*glow,color(0xFFE2A0,.32f*glow));
            s.dot(point.x,point.y,(upcoming?3.1f:2.25f)+1.45f*glow,color(upcoming||glow>.3f?0xFFE2A0:0xFFFFFF));
        }
        const int hint=panelHover>=0?panelHover:panelKeyboard>=0?panelKeyboard:panelPick;
        if(hint>=0&&skyPlot.times[hint]) {
            const auto point=skyPoint(skyPlot.dots[hint]);
            const float alpha=panelPick==hint?1.f:dotGlow(hint);
            const auto label=box(std::clamp(point.x-53,6.f,248.f),209,106,21);
            s.fill(label,color(0x0C1533,.92f*alpha),8);
            s.text(std::wstring(names[rtl][hint])+L" "+timeText(skyPlot.times[hint]),label,12,color(0xFFFFFF,alpha),rtl,false,false,false,true);
        }
    }
    const auto news=updateLine();
    if(!news.empty()&&panelHover<0&&panelPick<0&&panelKeyboard<0) {
        s.fill(box(94,211,172,19),color(0x0C1533,.76f),9);
        s.text(news,box(94,211,172,19),12,color(0xFFFFFF),rtl,false,false,false,true);
    }
    const auto date=calendar(shownDay);
    wchar_t weekday[32]{};
    GetDateFormatEx(rtl?L"ar-DZ":L"en-GB",0,&date,L"dddd",weekday,ARRAYSIZE(weekday),nullptr);
    s.text(std::wstring(weekday)+L" "+hijriText(shownDay),box(rtl?panelEdge-220:panelMargin,243,220,36),15,contentInk(),rtl,true);
    s.text(settings.place,box(rtl?panelMargin:panelEdge-100,243,100,36),14,quietInk(),!rtl);
    if(panelPick>=0||ease(panelChanged,220)<1)
        s.fill(box(12,285+40*panelRowPosition(),336,38),color(dark?0x2A3957:0xE6EDF6, panelPick>=0?1:ease(panelChanged,220)<1?1-ease(panelChanged,220):0),9);
    for(int i=0;i<6;++i) {
        const float y=284+i*40.f;
        const int index=start+i;
        const bool upcoming=index==nextIndex;
        const auto at=index>=0 && index<ARRAYSIZE(timetable)?timetable[index]:0;
        if(upcoming) s.fill(box(12,y+1,336,38),color(dark?0x493820:0xFFF0D9),9);
        if(dotGlow(i)>.01f)s.fill(box(12,y+1,336,38),color(dark?0x7292BF:0x7495BD,.18f*dotGlow(i)),9);
        const auto tone=upcoming?amber():at && at<=now?quietInk():contentInk();
        s.text(names[rtl][i],box(rtl?panelEdge-160:panelMargin,y,160,40),15,tone,rtl,upcoming);
        s.text(L"\u200E"+timeText(at)+L"\u200E",box(rtl?panelMargin:panelEdge-64,y,64,40),15,tone,!rtl,upcoming);
    }
    s.stroke(panelMargin,532,panelEdge,532,controlInk());
    if(!previewNoVerse) {
        s.text(L"إِنَّ ٱلصَّلَوٰةَ كَانَتْ عَلَى",box(16,535,328,36),24,contentInk(),true,false,false,true,true);
        s.text(L"ٱلْمُؤْمِنِينَ كِتَـٰبًا مَّوْقُوتًا",box(16,585,328,36),24,contentInk(),true,false,false,true,true);
        s.text(tr(L"An-Nisa \u200E4:103\u200E",L"النساء \u200E4:103\u200E"),box(66,panelFooterY()-15,228,30),12,quietInk(),rtl,false,false,false,true);
    }
    panelGear(s);
}
