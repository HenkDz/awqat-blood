#include "cities.h"

enum PrefId { CityQuery=201, ManualPlace, Latitude, Longitude, ZoneChoice, MethodChoice, SchoolChoice,
    HighChoice, ApplyTimes, Advanced, NotifyChoice, MosqueChoice, HadithChoice, SoundChoice, Reminder,
    FridayReminder, BrowseSound, LanguageChoice, ThemeChoice, CountdownChoice, SecondsChoice, CompactChoice, StartupChoice, DailyChoice, CheckUpdate, InstallUpdate, VisitRepo,
    PopupSizeChoice, ReminderSizeChoice, FlashChoice, OpenAdhan, DailyVoices, FajrVoices, QuietFajr,
    FileSample, VolumeSlider,
    Offset=240, Nav=300, CityResult=400, Option=500, VoicePick=1000, VoiceSample=1020 };
enum class Part { Button, Switch, Number, Choice, Field, Row, Page, Slider };
struct Hit { int id; Part kind; Box rect; std::wstring name; bool disabled=false; };
static std::vector<Hit> hits;
static int prefPage, prefHot, prefOldHot, prefPressed, prefFocus, prefPopup, prefScroll, cityOffset, prefMaxScroll;
static int editId;
static HWND prefEdit;
static HFONT editFont;
static HBRUSH editBrush;
static constexpr UINT_PTR uiTimer=6;
static ULONGLONG prefHoverAt,prefPageAt;
static bool previewSettings, prefAdvanced, setupMode, prefKeyboard;
static int prefHalf,prefOldHalf,prefDownHalf;
static Settings draft;
static std::wstring searchCity,rawLat,rawLon,prefError;
static std::vector<int> foundCities;
static std::vector<std::wstring> zones,zoneNames;
static std::vector<std::wstring> choices;
static float prefW,prefH,prefScale=1;
static int64_t draftTimes[6]{};
static DYNAMIC_TIME_ZONE_INFORMATION draftZone{};
static bool draftValid,draftUsable;

static void repaintPreferences() { if(form) InvalidateRect(form,nullptr,FALSE); }
static float progress(ULONGLONG start,float duration) {
    return start?std::min(1.f,float(GetTickCount64()-start)/duration):1.f;
}
static Box mirrored(float x,float y,float w,float h) {
    return box(settings.arabic?prefW-x-w:x,y,w,h);
}
static void previewTimes() {
    draft.lat=coordinate(rawLat); draft.lon=coordinate(rawLon);
    const auto saved=zone;
    draftValid=false;
    draftUsable=draft.valid() && findZone(draft.zone,draftZone);
    if(draftUsable) {
        zone=draftZone;
        draftValid=calculate(draft,civilDay(sampled),draftTimes);
        zone=saved;
    }
}
static bool storePreferences(const Settings &value) {
    if(!previewSettings && value.valid() && !saveSettings(value)) {
        prefError=tr(L"Could not save settings.",L"تعذر حفظ الإعدادات.");
        return false;
    }
    const bool resizeCard=settings.reminderSize!=value.reminderSize&&card&&IsWindowVisible(card);
    const bool updateCard=settings.hadith!=value.hadith || settings.arabic!=value.arabic || resizeCard;
    if(settings.adhan && !value.adhan) stopSound();
    settings=value;
    if(updateCard && card) ShowWindow(card,SW_HIDE);
    if(!settings.notify || !settings.mosque) clearReminder();
    refreshZone(); refreshTheme();
    scheduleDay=0; sampled=0; tick(); layout();
    if(resizeCard)updateReminder(reminderNow());
    prefError.clear();
    return true;
}
static void findCities() {
    foundCities.clear();
    std::wstring query=searchCity;
    for(auto &c:query)c=towlower(c);
    for(int i=0;i<ARRAYSIZE(cities);++i) {
        for(LPCWSTR raw:{cities[i].name,cities[i].arabic,cities[i].ascii}) {
            std::wstring key=raw;
            for(auto &c:key)c=towlower(c);
            if(key.find(query)!=std::wstring::npos){foundCities.push_back(i);break;}
        }
    }
    cityOffset=0;
}
static std::wstring currentField(int id) {
    if(id==CityQuery)return searchCity;
    if(id==ManualPlace)return draft.place;
    if(id==Latitude)return rawLat;
    return rawLon;
}
static void updateField() {
    if(!prefEdit)return;
    wchar_t value[128]{};
    GetWindowTextW(prefEdit,value,ARRAYSIZE(value));
    const auto digits=latinDigits(value);
    if(digits!=value) {
        DWORD first=0,last=0;
        SendMessageW(prefEdit,EM_GETSEL,(WPARAM)&first,(LPARAM)&last);
        SetWindowTextW(prefEdit,digits.c_str());
        SendMessageW(prefEdit,EM_SETSEL,first,last);
        return;
    }
    if(editId==CityQuery) {searchCity=value; findCities();}
    else {
        if(editId==ManualPlace)draft.place=value;
        else if(editId==Latitude)rawLat=latinDigits(value);
        else if(editId==Longitude)rawLon=latinDigits(value);
        previewTimes();
    }
    repaintPreferences();
}
static void closeField() {
    if(!prefEdit)return;
    updateField();
    const HWND closing=prefEdit;
    prefEdit=nullptr;
    DestroyWindow(closing);
    DeleteObject(editFont); editFont=nullptr;
}
static void setPage(int page) {
    if(page<0 || page>4 || page==prefPage)return;
    if(prefPage==4&&audioPreview)stopSound();
    closeField(); prefPage=page; prefPopup=0; prefScroll=0; prefFocus=Nav+page;
    prefPageAt=animateUI()?GetTickCount64():0;
    if(prefPageAt)SetTimer(form,uiTimer,15,nullptr);
    repaintPreferences();
}
static int shownVolume();
static void hopFocus(bool reverse);
static LRESULT CALLBACK editKeys(HWND window,UINT msg,WPARAM w,LPARAM l,UINT_PTR,DWORD_PTR) {
    if(msg==WM_KEYDOWN && (w==VK_TAB || w==VK_RETURN || w==VK_ESCAPE)) {
        const bool reverse=GetKeyState(VK_SHIFT)<0;
        closeField();
        SetFocus(form);
        if(w==VK_TAB || w==VK_RETURN)hopFocus(reverse);
        return 0;
    }
    return DefSubclassProc(window,msg,w,l);
}
static void startField(const Hit &h) {
    if(editId==h.id && prefEdit){SetFocus(prefEdit);return;}
    closeField();
    editId=h.id;
    RECT r{LONG((h.rect.left+12)*prefScale),LONG((h.rect.top+9)*prefScale),
        LONG((h.rect.right-12)*prefScale),LONG((h.rect.bottom-9)*prefScale)};
    prefEdit=CreateWindowExW(settings.arabic&&(h.id==CityQuery||h.id==ManualPlace)?WS_EX_RTLREADING:0,
        L"EDIT",currentField(h.id).c_str(),WS_CHILD|WS_VISIBLE|ES_AUTOHSCROLL|(settings.arabic?ES_RIGHT:ES_LEFT),
        r.left,r.top,r.right-r.left,r.bottom-r.top,form,(HMENU)(INT_PTR)h.id,instance,nullptr);
    editFont=CreateFontW(-int(15*prefScale),0,0,0,FW_NORMAL,FALSE,FALSE,FALSE,DEFAULT_CHARSET,0,0,CLEARTYPE_QUALITY,0,L"Segoe UI");
    SendMessageW(prefEdit,WM_SETFONT,(WPARAM)editFont,TRUE);
    SendMessageW(prefEdit,EM_SETLIMITTEXT,100,0);
    SetWindowSubclass(prefEdit,editKeys,1,0);
    SetFocus(prefEdit);
    SendMessageW(prefEdit,EM_SETSEL,0,-1);
}
static float partHover(int id,int half=0) {
    const float in=id==prefHot && half==prefHalf?progress(prefHoverAt,100):0;
    const float out=id==prefOldHot && half==prefOldHalf?1-progress(prefHoverAt,150):0;
    return std::max(in,out);
}
static void placePart(Surface &s,int id,Part kind,Box r,const std::wstring &name,const std::wstring &label,
    bool checked=false,bool disabled=false,bool primary=false,Box rowArea={}) {
    const bool sw=kind==Part::Switch, page=kind==Part::Page, item=kind==Part::Row;
    const auto hit=sw?rowArea:r;
    hits.push_back({id,kind,hit,name,disabled});
    const float hot=disabled?0:partHover(id);
    const bool down=id==prefPressed;
    const auto original=r;
    const auto fg=disabled?quietInk():primary?(hot>.25f?color(0x2A1C05):amberText()):contentInk();
    if(down&&kind!=Part::Number)r=pressBox(r);
    if(sw) {
        const auto rowFill=color(dark?0x313F59:0xE4EAF3);
        if(hot||down) {
            const auto area=box(hit.left+2,hit.top+1,hit.right-hit.left-4,hit.bottom-hit.top-2);
            s.fill(down?pressBox(area):area,down?mixInk(group(),color(0x080D19),.18f):mixInk(group(),rowFill,hot),8);
        }
        const float cy=(r.top+r.bottom)/2, cx=(r.left+r.right)/2;
        const auto toggle=down?pressBox(box(cx-22,cy-11,44,22)):box(cx-22,cy-11,44,22);
        auto track=actionInk(checked&&!disabled?amber():controlInk(),hot,down,checked);
        if(!checked&&hot&&!down)track=mixInk(controlInk(),color(dark?0x53688C:0xFFFFFF),hot);
        s.fill(toggle,track,11);
        if(checked&&hot&&!down)s.outline(toggle,color(0xFFEDBE,hot),11);
        const bool right=checked!=settings.arabic;
        s.dot(cx+(right?11:-11),cy,7+(down?0:hot),checked&&!disabled?amberText():quietInk());
    } else if(kind==Part::Slider) {
        const float left=r.left+12,right=r.right-12,cy=(r.top+r.bottom)*.5f;
        const float amount=shownVolume()/100.f;
        const float knob=settings.arabic?right-(right-left)*amount:left+(right-left)*amount;
        s.stroke(left,cy,right,cy,actionInk(controlInk(),hot,down),5);
        s.stroke(settings.arabic?right:left,cy,knob,cy,amber(),5);
        s.dot(knob,cy,down?6:7+hot,amber());
    } else {
        const bool selected=page&&id==Nav+prefPage;
        const auto base=disabled?group():primary?amber():page||item?(selected?controlInk():group()):controlInk();
        if((!page&&!item)||selected||hot||down)s.fill(r,actionInk(base,hot,down&&kind!=Part::Number,primary),page||item?8:9);
        if(primary&&hot&&!down)s.outline(r,color(0xFFEDBE,hot),9);
        if(selected)s.fill(box(settings.arabic?r.right-3:r.left,r.top+9,3,r.bottom-r.top-18),amber(),1);
        if(kind==Part::Number) {

            for(int side:{-1,1}) {
                const float hover=partHover(id,side);
                const bool press=down&&prefDownHalf==side;
                const auto area=box(side<0?r.left:r.right-32,r.top,32,r.bottom-r.top);
                if(hover||press) s.fill(press?pressBox(area):area,actionInk(base,hover,press),8);
            }
            s.text(L"−",box(r.left,r.top,32,r.bottom-r.top),20,fg,false,false,false,false,true);
            s.text(L"+",box(r.right-32,r.top,32,r.bottom-r.top),20,fg,false,false,false,false,true);
            s.text(label,box(r.left+33,r.top,r.right-r.left-66,r.bottom-r.top),14,fg,false,false,false,false,true);
        } else if(kind==Part::Field && editId==id && prefEdit) {
            // The single edit HWND is only present for an active text session.
        } else {
            const bool centered=kind==Part::Button;
            const float left=(kind==Part::Page&&!settings.arabic)?36:12;
            const float right=(kind==Part::Page&&settings.arabic)?36:12;
            s.text(label,{r.left+left,r.top,r.right-right,r.bottom},15,
                kind==Part::Field&&currentField(id).empty()?quietInk():fg,settings.arabic,false,false,false,centered);
            if(kind==Part::Choice) {
                const float x=settings.arabic?r.left+12:r.right-12, y=(r.top+r.bottom)/2;
                s.stroke(x-3,y-2,x,y+1,quietInk()); s.stroke(x,y+1,x+3,y-2,quietInk());
            }
        }
    }
    if(prefKeyboard && id==prefFocus && !disabled)s.outline(original,amber());
}

static bool readSwitch(int id) {
    switch(id){
        case NotifyChoice:return settings.notify; case MosqueChoice:return settings.mosque;
        case HadithChoice:return settings.hadith; case SoundChoice:return settings.adhan;
        case FlashChoice:return settings.flash;
        case CountdownChoice:return settings.countdown; case SecondsChoice:return settings.seconds;
        case DailyChoice:return dailyUpdates(); case CompactChoice:return settings.compact; case StartupChoice:return !previewSettings&&startup();
        default:return false;
    }
}
static std::wstring numberLabel(int id) {
    const int value=id==Reminder?settings.ahead:id==FridayReminder?settings.fridayAhead:draft.adjustments[id-Offset];
    return std::to_wstring(value);
}
static std::vector<std::wstring> optionsFor(int id) {
    if(id==MethodChoice){
        std::vector<std::wstring> list; for(const auto &m:methods)list.push_back(tr(m.en,m.ar)); return list;
    }
    if(id==ZoneChoice)return zoneNames;
    if(id==SchoolChoice)return {tr(L"Standard",L"قياسي"),tr(L"Hanafi",L"حنفي")};
    if(id==HighChoice)return {tr(L"Middle of the night",L"منتصف الليل"),tr(L"One seventh",L"سبع الليل"),tr(L"Twilight angle",L"زاوية الشفق")};
    if(id==LanguageChoice)return {L"English",L"العربية"};
    if(id==PopupSizeChoice||id==ReminderSizeChoice)
        return {tr(L"Small",L"صغير"),tr(L"Standard",L"عادي"),tr(L"Large",L"كبير")};
    return {tr(L"Follow Windows",L"حسب ويندوز"),tr(L"Light",L"فاتح"),tr(L"Dark",L"داكن")};
}
static int selectedOption(int id) {
    if(id==MethodChoice)return draft.method;
    if(id==ZoneChoice){const auto it=std::find(zones.begin(),zones.end(),draft.zone);return it==zones.end()?0:int(it-zones.begin());}
    if(id==SchoolChoice)return draft.hanafi;
    if(id==HighChoice)return draft.rule;
    if(id==LanguageChoice)return settings.arabic;
    if(id==PopupSizeChoice)return settings.popupSize;
    if(id==ReminderSizeChoice)return settings.reminderSize;
    return settings.theme;
}
static int popupScroll;
static void pageIcon(Surface &s,int id,float x,float y,Ink ink) {
    constexpr float weight=1.45f;
    const auto line=[&](float a,float b,float c,float d){s.stroke(x+a,y+b,x+c,y+d,ink,weight);};
    const auto ring=[&](float radius){
        s.dc->DrawEllipse(D2D1::Ellipse(D2D1::Point2F(x,y),radius,radius),s.ink(ink),weight);
    };
    if(id==0){ring(6);line(0,-4,0,0);line(0,0,3,1);}
    else if(id==1) {
        line(-6,3,6,3);line(-6,3,-4,0);line(6,3,4,0);
        line(-4,0,-4,-3);line(4,0,4,-3);
        line(-4,-3,-2,-5);line(4,-3,2,-5);line(-2,-5,2,-5);line(-2,5,2,5);
    } else if(id==3) {
        ring(6);s.dot(x,y-3,.8f,ink);line(0,-.5f,0,3);
    } else if(id==4) {
        line(-7,-1,-7,1);line(-3,-4,-3,4);line(0,-7,0,7);line(3,-4,3,4);line(7,-1,7,1);
    } else {
        ring(4);
        for(int i=0;i<8;++i){
            const float a=i*.78539816f,c=std::cos(a),d=std::sin(a);
            line(5.5f*c,5.5f*d,7*c,7*d);
        }
    }
}
#include "adhan-preferences.h"
static void paintPreferences(HWND window,HDC target) {
    RECT r{};GetClientRect(window,&r);
    prefW=r.right/prefScale; prefH=r.bottom/prefScale;
    Surface s(target,r,prefScale);
    if(!s.active)return;
    s.dc->Clear(paper()); hits.clear();
    const bool rtl=settings.arabic;
    s.fill(mirrored(0,0,184,prefH),group());
    s.text(tr(L"Awqat",L"أوقات الصلاة"),mirrored(18,22,148,35),20,contentInk(),rtl,true);
    const LPCWSTR nav[]={tr(L"Prayer times",L"أوقات الصلاة"),tr(L"Reminders",L"التذكيرات"),tr(L"Appearance",L"المظهر واللغة"),tr(L"About",L"حول"),tr(L"Adhan voices",L"أصوات الأذان")};
    const int order[]={0,1,4,2,3};
    int position=0;
    for(int i:order) {
        if(setupMode&&i==4)continue;
        const float y=73+position++*48.f;
        auto cell=mirrored(10,y,164,42);
        placePart(s,Nav+i,Part::Page,cell,nav[i],nav[i]);
        const auto icon=mirrored(19,y,20,42);
        pageIcon(s,i,icon.left+10,icon.top+21,i==prefPage?amber():quietInk());
    }
    const auto news=updateLine();
    if(prefPage!=3&&!news.empty())
        s.text(news,mirrored(14,prefH-45,156,30),12,quietInk(),rtl);
    const float x=208,w=prefW-232;
    s.text(nav[prefPage],mirrored(x,19,w,43),24,contentInk(),rtl,true);
    const auto view=mirrored(x,70,w,prefH-87);
    s.dc->PushAxisAlignedClip(view,D2D1_ANTIALIAS_MODE_ALIASED);
    const float p=progress(prefPageAt,180);
    float y=70-prefScroll+(1-p)*14;
    float groupTop=y;
    auto beginGroup=[&](int length) {
        groupTop=y;
        s.fill(mirrored(x,y,w,60.f*length),group(),10);
    };
    auto row=[&](int id,Part kind,LPCWSTR label,LPCWSTR help=nullptr,bool disabled=false) {
        if(y>groupTop){const auto edge=mirrored(x+16,y,w-32,1);s.fill(edge,controlInk());}
        const float width=kind==Part::Switch?44:kind==Part::Number?120:std::min(218.f,w*.45f);
        const auto rect=mirrored(x+w-16-width,y+10,width,40);
        if(kind==Part::Switch)placePart(s,id,kind,rect,label,L"",readSwitch(id),disabled,false,mirrored(x,y,w,60));
        s.text(label,mirrored(x+16,y+(help?5:0),w*.48f-20,help?28:60),15,contentInk(),rtl,true);
        if(help)s.text(help,mirrored(x+16,y+30,w*.54f,25),12,quietInk(),rtl);
        std::wstring val;
        if(kind==Part::Choice){const auto c=optionsFor(id);const int index=selectedOption(id);val=index>=0&&index<c.size()?c[index]:tr(L"Choose",L"اختر");}
        else if(kind==Part::Number)val=numberLabel(id);
        else if(kind==Part::Field) val=currentField(id);
        else if(kind==Part::Button) val=id==OpenAdhan?selectedAdhan(false):label;
        if(kind!=Part::Switch)placePart(s,id,kind,rect,label,val,false,disabled);
        y+=60;
    };
    if(prefPage==0) {
        s.fill(mirrored(x,y,w,104),group(),10);
        const auto title=draft.place.empty()?tr(L"Choose a city",L"اختر مدينة"):draft.place;
        s.text(title,mirrored(x+16,y+12,w*.52f-16,45),20,contentInk(),rtl,true);
        const auto m=draft.method>=0?tr(methods[draft.method].en,methods[draft.method].ar):tr(L"Calculation method",L"طريقة الحساب");
        placePart(s,MethodChoice,Part::Choice,mirrored(x+w*.52f,y+15,w*.48f-16,36),
            tr(L"Calculation method",L"طريقة الحساب"),m);
        const auto saved=zone; if(draftValid)zone=draftZone;
        for(int i=0;i<6;++i){
            auto cell=mirrored(x+12+i*(w-24)/6,y+65,(w-24)/6,17);
            s.text(names[rtl][i],cell,12,quietInk(),rtl,false,false,false,true);
            cell.top+=16;cell.bottom+=18;
            s.text(draftValid?timeText(draftTimes[i]):L"—",cell,14,contentInk(),false,true,false,false,true);
        }
        zone=saved;
        y+=115;
        placePart(s,CityQuery,Part::Field,mirrored(x,y,w,42),tr(L"Search for a city",L"ابحث عن مدينة"),
            searchCity.empty()?tr(L"Search for a city",L"ابحث عن مدينة"):searchCity);
        y+=50;
        const int count=std::min<int>(3,int(foundCities.size())-cityOffset);
        if(count)s.fill(mirrored(x,y,w,count*41.f),group(),10);
        for(int i=0;i<count;++i) {
            const int index=foundCities[cityOffset+i];
            const auto &city=cities[index];
            if(i)s.fill(mirrored(x+12,y,w-24,1),controlInk());
            placePart(s,CityResult+index,Part::Row,mirrored(x+2,y+2,w-4,37),tr(city.name,city.arabic),tr(city.name,city.arabic));
            s.text(rtl?city.name:city.arabic,mirrored(x+w/2,y+2,w/2-14,37),14,quietInk(),!rtl);
            y+=41;
        }
        if(!count) {s.text(tr(L"No matching cities",L"لا توجد مدن مطابقة"),mirrored(x,y,w,38),14,quietInk(),rtl);y+=42;}
        y+=10;
        placePart(s,Advanced,Part::Button,mirrored(x,y,155,40),tr(L"Advanced",L"خيارات متقدمة"),tr(L"Advanced",L"خيارات متقدمة"));
        placePart(s,ApplyTimes,Part::Button,mirrored(x+w-145,y,145,40),tr(L"Apply times",L"اعتماد الأوقات"),tr(L"Apply times",L"اعتماد الأوقات"),false,!draftUsable,true);
        y+=52;
        if(prefAdvanced) {
            beginGroup(6);
            row(ManualPlace,Part::Field,tr(L"Place name",L"اسم المكان"));
            row(Latitude,Part::Field,tr(L"Latitude",L"خط العرض"));row(Longitude,Part::Field,tr(L"Longitude",L"خط الطول"));
            row(ZoneChoice,Part::Choice,tr(L"Time zone",L"المنطقة الزمنية"));
            row(SchoolChoice,Part::Choice,tr(L"Asr school",L"مذهب صلاة العصر"));row(HighChoice,Part::Choice,tr(L"High latitude",L"خطوط العرض العليا"));
            y+=16;beginGroup(6);
            for(int i=0;i<6;++i)row(Offset+i,Part::Number,names[rtl][i]);
        }
    } else if(prefPage==1) {
        beginGroup(4);
        row(NotifyChoice,Part::Switch,tr(L"Prayer alerts",L"تنبيهات الصلاة"),tr(L"Shows reminders before and at prayer time.",L"عرض التذكير قبل الصلاة وعند دخول وقتها."));
        row(MosqueChoice,Part::Switch,tr(L"Encourage mosque prayer",L"التشجيع على صلاة الجماعة"),tr(L"Shows a card when alerts are on.",L"عرض بطاقة المسجد عند تشغيل التنبيهات."));
        row(HadithChoice,Part::Switch,tr(L"Hadith on the reminder",L"عرض حديث في التذكير"));
        row(FlashChoice,Part::Switch,tr(L"Taskbar pulse",L"وميض شريط المهام"));
        y+=16;beginGroup(2);
        row(Reminder,Part::Number,tr(L"Early reminder (min)",L"التذكير المبكر (دقيقة)"));row(FridayReminder,Part::Number,tr(L"Friday reminder (min)",L"تذكير الجمعة (دقيقة)"));
        y+=16;beginGroup(2);
        row(SoundChoice,Part::Switch,tr(L"Play Adhan",L"تشغيل الأذان"));
        row(OpenAdhan,Part::Button,tr(L"Adhan voice",L"صوت الأذان"));
    } else if(prefPage==2) {
        beginGroup(2);
        row(LanguageChoice,Part::Choice,tr(L"Language",L"اللغة"));row(ThemeChoice,Part::Choice,tr(L"Theme",L"المظهر"));
        y+=16;beginGroup(4);
        row(CountdownChoice,Part::Switch,tr(L"Show countdown",L"عرض العد التنازلي"));
        row(SecondsChoice,Part::Switch,tr(L"Show seconds",L"عرض الثواني"),nullptr,!settings.countdown);
        row(CompactChoice,Part::Switch,tr(L"Smaller on the taskbar",L"حجم أصغر على شريط المهام"),tr(L"The widget takes less room.",L"تأخذ الأداة مساحة أقل."));
        row(StartupChoice,Part::Switch,tr(L"Start with Windows",L"التشغيل مع ويندوز"),nullptr,previewSettings);
        y+=16;beginGroup(2);
        row(PopupSizeChoice,Part::Choice,tr(L"Prayer panel size",L"حجم نافذة المواقيت"));
        row(ReminderSizeChoice,Part::Choice,tr(L"Reminder card size",L"حجم بطاقة التذكير"));
    } else if(prefPage==4)paintAdhanPreferences(s,x,y,w);
    if(prefPage==3) {
        beginGroup(3);
        row(DailyChoice,Part::Switch,tr(L"Check daily",L"التحقق يوميًا"),tr(L"Contacts GitHub for updates.",L"يتصل بـ GitHub للتحقق من التحديثات."));
        row(CheckUpdate,Part::Button,tr(L"Check now",L"تحقق الآن"),nullptr,updateThread!=nullptr);
        row(VisitRepo,Part::Button,tr(L"GitHub and licences",L"GitHub والتراخيص"));
        wchar_t own[24];versionText(ownVersion(),own);
        s.text(std::wstring(tr(L"Version ",L"الإصدار "))+own+L" · MIT · SIL OFL · CC BY 4.0",mirrored(x,y+7,w,28),15,quietInk(),rtl);
        ComPtr<IWICImagingFactory> images;
        ComPtr<IWICBitmap> source;
        ComPtr<ID2D1Bitmap> logo;
        if(SUCCEEDED(CoCreateInstance(CLSID_WICImagingFactory,nullptr,CLSCTX_INPROC_SERVER,IID_PPV_ARGS(&images)))&&
            SUCCEEDED(images->CreateBitmapFromHICON(icon,&source))&&
            SUCCEEDED(s.dc->CreateBitmapFromWicBitmap(source.Get(),nullptr,&logo)))
            s.dc->DrawBitmap(logo.Get(),mirrored(x+w-30,y+7,26,26));
        y+=38;
        if(!updateStatus.empty()){s.text(updateStatus,mirrored(x,y,w,32),14,quietInk(),rtl);y+=32;}
        if(!updateLine().empty()){
            const auto label=updateLine()+L" · "+std::to_wstring((offered.size+1023)/1024)+L" KiB";
            s.text(label,mirrored(x,y,w,30),14,amber(),rtl);y+=31;
            placePart(s,InstallUpdate,Part::Button,mirrored(x,y,235,38),tr(L"Download and restart",L"تنزيل وإعادة التشغيل"),
                tr(L"Download and restart",L"تنزيل وإعادة التشغيل"),false,updateThread!=nullptr,true);
            y+=48;
            auto notes=s.layout(offered.notes,w,900,14,rtl,false,true);
            DWRITE_TEXT_METRICS metrics{};
            if(notes&&SUCCEEDED(notes->GetMetrics(&metrics))) {
                s.text(offered.notes,mirrored(x,y,w,metrics.height),14,contentInk(),rtl,false,true);
                y+=metrics.height;
            }
        }
        std::wstring credits=tr(L"Adhan recordings",L"تسجيلات الأذان");
        credits+=L"\n";
        for(const auto &voice:voices) {
            if(&voice!=&voices[0])credits+=L" · ";
            credits+=adhanName(voice);
        }
        credits+=tr(L" · Islamic Center Malmö",L" · المركز الإسلامي في مالمو");
        s.text(credits,mirrored(x,y+9,w,75),12,quietInk(),rtl,false,true);
        y+=84;
    }
    if(!prefError.empty()){s.text(prefError,mirrored(x,y,w,48),14,amber(),rtl,false,true);y+=48;}
    prefMaxScroll=std::max(0,int(std::ceil(y+prefScroll-view.bottom)));
    if(p<1)s.fill(view,color(dark?0x172136:0xF6F9FD,(1-p)*.72f),8);
    s.dc->PopAxisAlignedClip();
    hits.erase(std::remove_if(hits.begin(),hits.end(),[&](const Hit &h){return h.id<Nav||h.id>=CityResult?
        h.rect.top<view.top || h.rect.bottom>view.bottom:false;}),hits.end());
    if(prefPopup) {
        const auto it=std::find_if(hits.begin(),hits.end(),[](const Hit &h){return h.id==prefPopup;});
        if(it!=hits.end()) {
            const auto anchor=it->rect;
            const int count=std::min(7,int(choices.size())-popupScroll);
            const float width=std::max(218.f,anchor.right-anchor.left);
            const float left=std::clamp(anchor.left,8.f,prefW-width-8);
            const float top=std::min(anchor.bottom+4,prefH-8-count*35.f);
            const auto menu=box(left,top,width,count*35.f);
            for(int i=6;i>=1;--i)
                s.fill({menu.left-i,menu.top+2-i,menu.right+i,menu.bottom+2+i},color(0x080D19,dark?.07f:.035f),10+i);
            s.fill(menu,group(),10);s.outline(menu,controlInk());
            for(int i=0;i<count;++i){
                const auto &label=choices[popupScroll+i];
                const auto choice=box(left+4,top+i*35.f+2,width-8,31);
                placePart(s,Option+popupScroll+i,Part::Row,choice,label,label);
                if(popupScroll+i==selectedOption(prefPopup)) {
                    const float x=rtl?choice.left+13:choice.right-13,y=choice.top+15;
                    s.stroke(x-4,y,x-1,y+3,amber(),1.5f);s.stroke(x-1,y+3,x+5,y-4,amber(),1.5f);
                }
            }
        }
    }
}

static void selectOption(int id,int option) {
    if(option<0 || option>=choices.size())return;
    auto value=settings;
    switch(id) {
        case MethodChoice:draft.method=option;break;
        case ZoneChoice:draft.zone=zones[option];break;
        case SchoolChoice:draft.hanafi=option==1;break;
        case HighChoice:draft.rule=option;break;
        case LanguageChoice:value.arabic=option==1;storePreferences(value);break;
        case ThemeChoice:value.theme=option;storePreferences(value);break;
        case PopupSizeChoice:value.popupSize=option;storePreferences(value);break;
        case ReminderSizeChoice:value.reminderSize=option;storePreferences(value);break;
    }
    previewTimes(); prefPopup=0; prefFocus=id; repaintPreferences();
}
static void activate(const Hit &h,float x=-1) {
    if(h.disabled)return;
    const int id=h.id;
    prefFocus=id;
    if(h.kind==Part::Field){startField(h);return;}
    closeField();
    if(prefPopup&&id>=Option&&id<VoicePick){selectOption(prefPopup,id-Option);return;}
    prefPopup=0;
    if(id>=CityResult && id<CityResult+ARRAYSIZE(cities)) {
        const auto &c=cities[id-CityResult];
        draft.place=tr(c.name,c.arabic);rawLat=std::to_wstring(c.latitude);rawLon=std::to_wstring(c.longitude);
        draft.zone=L"W. Central Africa Standard Time";if(draft.method<0)draft.method=0;
        previewTimes();repaintPreferences();return;
    }
    if(h.kind==Part::Page){setPage(id-Nav);return;}
    if(activateAdhan(h,x))return;
    if(h.kind==Part::Choice){
        choices=optionsFor(id);prefPopup=id;
        popupScroll=std::clamp(selectedOption(id)-3,0,std::max(0,int(choices.size())-7));
        repaintPreferences();return;
    }
    auto value=settings;
    if(h.kind==Part::Number){
        const int delta=x>=0 && x<(h.rect.left+h.rect.right)/2?-1:1;
        if(id==Reminder||id==FridayReminder) {
            auto &n=id==Reminder?value.ahead:value.fridayAhead;n=std::clamp(n+delta,0,120);storePreferences(value);
        } else if(id>=Offset&&id<Offset+6){auto &n=draft.adjustments[id-Offset];n=std::clamp(n+delta,-60,60);previewTimes();}
    } else switch(id) {
        case ApplyTimes:
            value.place=draft.place;value.lat=draft.lat;value.lon=draft.lon;value.zone=draft.zone;value.method=draft.method;
            value.hanafi=draft.hanafi;value.rule=draft.rule;std::copy_n(draft.adjustments,6,value.adjustments);
            if(draftUsable&&storePreferences(value)&&setupMode){DestroyWindow(form);return;}
            break;
        case Advanced:prefAdvanced=!prefAdvanced;if(!prefAdvanced)prefScroll=0;break;
        case DailyChoice:setDaily(!dailyUpdates());break;
        case CheckUpdate:requestUpdate(false);break;
        case InstallUpdate:requestUpdate(true);break;
        case VisitRepo:ShellExecuteW(form,L"open",L"https://github.com/HenkDz/awqat-blood",nullptr,nullptr,SW_SHOWNORMAL);break;
        case NotifyChoice:value.notify=!value.notify;storePreferences(value);break;
        case MosqueChoice:value.mosque=!value.mosque;storePreferences(value);break;
        case HadithChoice:value.hadith=!value.hadith;storePreferences(value);break;
        case FlashChoice:value.flash=!value.flash;storePreferences(value);break;
        case SoundChoice:value.adhan=!value.adhan;storePreferences(value);break;
        case CountdownChoice:value.countdown=!value.countdown;storePreferences(value);break;
        case SecondsChoice:value.seconds=!value.seconds;storePreferences(value);break;
        case CompactChoice:value.compact=!value.compact;storePreferences(value);break;
        case StartupChoice:if(!previewSettings)startup(true,!startup());break;
    }
    repaintPreferences();
}
static void hopFocus(bool reverse) {
    std::vector<int> keys;
    for(const auto &h:hits)
        if(!h.disabled && (!prefPopup || h.id>=Option))keys.push_back(h.id);
    if(keys.empty())return;
    const auto at=std::find(keys.begin(),keys.end(),prefFocus);
    const int index=at==keys.end()?(reverse?0:-1):int(at-keys.begin());
    prefFocus=keys[(index+(reverse?-1:1)+int(keys.size()))%int(keys.size())];
    repaintPreferences();
}
static bool placementTest;
static std::wstring settingsPlacement(HWND window) {
    WINDOWPLACEMENT place{sizeof(place)};
    MONITORINFO screen{sizeof(screen)};
    if(!GetWindowPlacement(window,&place)||!GetMonitorInfoW(MonitorFromWindow(window,MONITOR_DEFAULTTONEAREST),&screen))return {};
    const auto r=place.rcNormalPosition;
    wchar_t value[128];
    swprintf_s(value,L"%ld %ld %ld %ld %u %u",r.left+screen.rcWork.left-screen.rcMonitor.left,
        r.top+screen.rcWork.top-screen.rcMonitor.top,r.right-r.left,r.bottom-r.top,
        GetDpiForWindow(window),place.showCmd==SW_SHOWMAXIMIZED?1u:0u);
    return value;
}
static void writeSettingsPlacement(const std::wstring &placement) {
    if(!placement.empty()&&(!demo||placementTest)&&GetFileAttributesW(configPath.c_str())!=INVALID_FILE_ATTRIBUTES)
        WritePrivateProfileStringW(L"Window",L"Placement",placement.c_str(),configPath.c_str());
}
static std::wstring previousSettingsPlacement(DWORD pid) {
    for(HWND window=nullptr;(window=FindWindowExW(nullptr,window,settingsClass,nullptr));) {
        DWORD owner=0;
        GetWindowThreadProcessId(window,&owner);
        if(owner==pid)return settingsPlacement(window);
    }
    return {};
}
static void showSettings() {
    if(demo && !previewSettings)return;
    if(form){SetForegroundWindow(form);return;}
    if(panel)ShowWindow(panel,SW_HIDE);
    prefScale=float(dpi)/96;
    const auto style=WS_OVERLAPPED|WS_CAPTION|WS_SYSMENU|WS_THICKFRAME;
    RECT bounds{0,0,LONG(760*prefScale),LONG(560*prefScale)};
    AdjustWindowRectExForDpi(&bounds,style,FALSE,0,dpi);
    LONG x=0,y=0,width=0,height=0;
    unsigned savedDpi=0,maximized=0;
    wchar_t saved[128]{};
    if(!demo||placementTest)GetPrivateProfileStringW(L"Window",L"Placement",L"",saved,ARRAYSIZE(saved),configPath.c_str());
    const bool valid=swscanf_s(saved,L"%ld %ld %ld %ld %u %u",&x,&y,&width,&height,&savedDpi,&maximized)==6&&
        std::abs(double(x))<100000&&std::abs(double(y))<100000&&width>=400&&height>=300&&
        width<=10000&&height<=10000&&savedDpi>=48&&savedDpi<=768;
    RECT title{x+12,y+6,x+std::min(width-12,190L),y+40};
    MONITORINFO screen{sizeof(screen)};
    const auto savedScreen=valid?MonitorFromRect(&title,MONITOR_DEFAULTTONULL):nullptr;
    const bool restore=savedScreen&&GetMonitorInfoW(savedScreen,&screen)&&
        title.left>=screen.rcWork.left&&title.top>=screen.rcWork.top&&
        title.right<=screen.rcWork.right&&title.bottom<=screen.rcWork.bottom;
    if(!restore) {
        GetMonitorInfoW(MonitorFromWindow(widget,MONITOR_DEFAULTTONEAREST),&screen);
        width=std::min(bounds.right-bounds.left,screen.rcWork.right-screen.rcWork.left);
        height=std::min(bounds.bottom-bounds.top,screen.rcWork.bottom-screen.rcWork.top);
        x=(screen.rcWork.left+screen.rcWork.right-width)/2;y=(screen.rcWork.top+screen.rcWork.bottom-height)/2;
    }
    form=CreateWindowExW(0,settingsClass,tr(L"Awqat",L"أوقات الصلاة"),style,
        x,y,width,height,nullptr,nullptr,instance,nullptr);
    if(!form)return;
    if(restore) {
        const auto current=GetDpiForWindow(form);
        width=std::min<LONG>(MulDiv(width,current,savedDpi),screen.rcWork.right-screen.rcWork.left);
        height=std::min<LONG>(MulDiv(height,current,savedDpi),screen.rcWork.bottom-screen.rcWork.top);
        SetWindowPos(form,nullptr,std::clamp(x,screen.rcWork.left,screen.rcWork.right-width),
            std::clamp(y,screen.rcWork.top,screen.rcWork.bottom-height),width,height,SWP_NOACTIVATE|SWP_NOZORDER);
        prefScale=float(current)/96;
    }
    setupMode=!settings.valid();
    draft=settings;
    rawLat=std::isfinite(draft.lat)?std::to_wstring(draft.lat):L"";
    rawLon=std::isfinite(draft.lon)?std::to_wstring(draft.lon):L"";
    searchCity.clear();prefError.clear();findCities();
    zones={L""};zoneNames={tr(L"Windows time zone",L"منطقة ويندوز الزمنية")};
    DYNAMIC_TIME_ZONE_INFORMATION tz{};
    for(DWORD i=0;EnumDynamicTimeZoneInformation(i,&tz)==ERROR_SUCCESS;++i){
        zones.emplace_back(tz.TimeZoneKeyName);
        if(zones.back()==L"W. Central Africa Standard Time")zoneNames.push_back(tr(L"Algiers (UTC+01:00)",L"الجزائر (UTC+01:00)"));
        else zoneNames.emplace_back(tz.StandardName);
    }
    previewTimes();prefPage=prefScroll=prefPopup=prefPressed=prefHot=prefOldHot=0;prefAdvanced=false;prefFocus=Nav;prefKeyboard=false;prefHalf=prefOldHalf=prefDownHalf=0;
    const BOOL immersive=dark;
    DwmSetWindowAttribute(form,DWMWA_USE_IMMERSIVE_DARK_MODE,&immersive,sizeof(immersive));
    rounded(form);ShowWindow(form,restore&&maximized?SW_SHOWMAXIMIZED:SW_SHOW);SetForegroundWindow(form);SetFocus(form);
}
static bool prefMessage(UINT message,WPARAM w,LPARAM l,LRESULT &result) {
    result=0;
    switch(message) {
        case WM_ACTIVATE:
            if(LOWORD(w)==WA_INACTIVE||LOWORD(w)==WA_CLICKACTIVE){prefKeyboard=false;repaintPreferences();}
            return false;
        case WM_ERASEBKGND:result=1;return true;
        case WM_PAINT:{PAINTSTRUCT ps;paintPreferences(form,BeginPaint(form,&ps));EndPaint(form,&ps);return true;}
        case WM_PRINTCLIENT:paintPreferences(form,(HDC)w);return true;
        case WM_SIZE:closeField();repaintPreferences();return true;
        case WM_DPICHANGED:{
            closeField();prefScale=float(HIWORD(w))/96;
            const auto r=reinterpret_cast<const RECT *>(l);
            SetWindowPos(form,nullptr,r->left,r->top,r->right-r->left,r->bottom-r->top,SWP_NOZORDER|SWP_NOACTIVATE);
            return true;
        }
        case WM_GETMINMAXINFO:{
            auto info=reinterpret_cast<MINMAXINFO *>(l);
            info->ptMinTrackSize={LONG(665*prefScale),LONG(470*prefScale)};return true;
        }
        case WM_CTLCOLOREDIT:{
            if(editBrush)DeleteObject(editBrush);
            const auto bg=dark?RGB(42,57,87):RGB(230,237,246);
            editBrush=CreateSolidBrush(bg);SetBkColor((HDC)w,bg);SetTextColor((HDC)w,dark?RGB(240,244,250):RGB(22,36,58));
            result=(LRESULT)editBrush;return true;
        }
        case WM_COMMAND:
            if((HWND)l==prefEdit&&HIWORD(w)==EN_CHANGE)updateField();
            return true;
        case WM_APP+14:
            if(demo&&previewSettings) {
                if(w==1){prefAdvanced=true;repaintPreferences();}
                else if(w==2) {prefScroll=std::max(0,int(l));repaintPreferences();}
                else if(w==3 && l>=0 && l<5)setPage(int(l));
                else if(w==4 && l>=0 && l<4) {
                    const LPCWSTR samples[]={L"الجلفة",L"قسنطينة",L"برج باجي مختار",L"Huntingdon Valley"};
                    draft.place=samples[l];repaintPreferences();
                }
            }
            return true;
        case WM_APP+13:
            for(const auto &h:hits)if(h.id==w) {
                if(l){prefKeyboard=true;prefFocus=h.id;SetFocus(form);repaintPreferences();}
                else {const auto item=h;activate(item);}
                break;
            }
            return true;
        case WM_MOUSEMOVE:case WM_LBUTTONDOWN:case WM_LBUTTONUP:{
            const float x=GET_X_LPARAM(l)/prefScale,y=GET_Y_LPARAM(l)/prefScale;
            Hit hit{};
            for(auto it=hits.rbegin();it!=hits.rend();++it)
                if(inside(it->rect,x,y)&&(!prefPopup||it->id>=Option)){hit=*it;break;}
            const bool stepper=hit.kind==Part::Number;
            const int half=stepper?(x<hit.rect.left+32?-1:x>=hit.rect.right-32?1:0):0;
            const int id=hit.disabled||(stepper&&!half)?0:hit.id;
            if(message==WM_MOUSEMOVE){
                if(prefPressed==VolumeSlider&&id==VolumeSlider&&(w&MK_LBUTTON))updateAdhanVolume(hit.rect,x,false);
                if(!demo||w!=0x10000) {
                    TRACKMOUSEEVENT track{sizeof(track),TME_LEAVE,form,0};TrackMouseEvent(&track);
                }
                SetCursor(LoadCursorW(nullptr,id?(hit.kind==Part::Field?IDC_IBEAM:IDC_HAND):IDC_ARROW));
                if(id!=prefHot||half!=prefHalf){
                    prefOldHot=prefHot;prefOldHalf=prefHalf;prefHot=id;prefHalf=half;
                    prefHoverAt=animateUI()?GetTickCount64():0;
                    if(prefHoverAt)SetTimer(form,uiTimer,15,nullptr);repaintPreferences();}
            } else if(message==WM_LBUTTONDOWN){
                prefKeyboard=false;prefPressed=id;prefDownHalf=half;SetCapture(form);repaintPreferences();
            } else {
                const auto down=prefPressed;prefPressed=0;ReleaseCapture();
                if(down==VolumeSlider) {
                    for(const auto &h:hits)if(h.id==VolumeSlider){updateAdhanVolume(h.rect,x,true);break;}
                } else if(id&&down==id&&prefDownHalf==half)activate(hit,x);else if(!id)prefPopup=0;
                repaintPreferences();}
            return true;
        }
        case WM_CAPTURECHANGED:
            prefPressed=0;volumeDrag=-1;setAudioVolume(settings.adhanVolume);repaintPreferences();return true;
        case WM_MOUSELEAVE:
            prefOldHot=prefHot;prefOldHalf=prefHalf;prefHot=0;prefHoverAt=animateUI()?GetTickCount64():0;
            if(prefHoverAt)SetTimer(form,uiTimer,15,nullptr);repaintPreferences();return true;
        case WM_MOUSEWHEEL:
            closeField();
            if(prefPopup)popupScroll=std::clamp(popupScroll+(GET_WHEEL_DELTA_WPARAM(w)<0?3:-3),0,std::max(0,int(choices.size())-7));
            else if(!prefPage&&!prefAdvanced)cityOffset=std::clamp(cityOffset+(GET_WHEEL_DELTA_WPARAM(w)<0?1:-1),0,std::max(0,int(foundCities.size())-3));
            else prefScroll=std::clamp(prefScroll-GET_WHEEL_DELTA_WPARAM(w)/2,0,prefMaxScroll);
            repaintPreferences();return true;
        case WM_KEYDOWN:
            prefKeyboard=true;repaintPreferences();
            if(w==VK_ESCAPE){if(prefPopup){prefPopup=0;repaintPreferences();}else DestroyWindow(form);}
            else if(w==VK_TAB||w==VK_UP||w==VK_DOWN)hopFocus(w==VK_UP || GetKeyState(VK_SHIFT)<0);
            else if(w==VK_RETURN||w==VK_SPACE){
                for(const auto &h:hits)if(h.id==prefFocus){const auto copy=h;activate(copy);break;}
            } else if(w==VK_LEFT||w==VK_RIGHT) {
                for(const auto &h:hits)if(h.id==prefFocus){
                    if(h.kind==Part::Number){const auto copy=h;activate(copy,w==VK_LEFT?0:prefW);}
                    else if(h.kind==Part::Slider)adjustAdhanVolume(w==VK_RIGHT);
                    break;
                }
            } else if(w==VK_NEXT||w==VK_PRIOR) SendMessageW(form,WM_MOUSEWHEEL,MAKEWPARAM(0,w==VK_NEXT?-480:480),0);
            return true;
        case WM_TIMER:
            if(w!=uiTimer)return false;
            repaintPreferences();
            if(progress(prefHoverAt,150)==1&&progress(prefPageAt,180)==1)KillTimer(form,uiTimer);
            return true;
        case WM_DESTROY:
            if(audioPreview)stopSound();
            writeSettingsPlacement(settingsPlacement(form));
            prefEdit=nullptr;DeleteObject(editFont);editFont=nullptr;DeleteObject(editBrush);editBrush=nullptr;
            form=nullptr;hits.clear();
            if((!panel||!IsWindowVisible(panel))&&(!card||!IsWindowVisible(card)))releaseDrawing();
            return true;
    }
    return false;
}
