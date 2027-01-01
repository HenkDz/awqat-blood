#include "hadith.h"
static constexpr UINT_PTR reminderTimer = 3;
static constexpr int going = 301, later = 302, stopAdhan = 303;
static bool reminderTest, previewPresentation, persistentEarlyTest, earlyAccent;
static int previewHadith = -1;
static int64_t testNow;
static struct Reminder {
    int prayer = 0, snoozes = 0;
    int64_t at = 0, due = 0;
    bool deferred = false;
    bool early = false;
} reminder;
static bool plainReminder() {return !settings.notify||!settings.mosque;}
static int64_t earlyDay, earlyAt;
static int earlyPrayer = -1;
enum EarlyState { EarlyShown=1, EarlyDismissed=2, EarlyQuietNotice=4, EarlyPulsed=8, EarlyAcknowledged=16, EarlyCompleted=32 };
static unsigned earlyState;
static ULONGLONG pulseStart, previewClockStart;
static constexpr UINT_PTR pulseTimer=11;

static std::wstring earlySection() { return std::to_wstring(earlyDay / secondsPerDay); }
static std::wstring earlyFile() { return configPath + L".reminders"; }
static void recordEarly(unsigned flag) {
    if (earlyState & flag) return;
    earlyState |= flag;
    if(!demo || persistentEarlyTest)
        WritePrivateProfileStringW(earlySection().c_str(), std::to_wstring(earlyPrayer).c_str(),
            std::to_wstring(earlyState).c_str(), earlyFile().c_str());
}
static void stopPulse(bool acknowledge=false) {
    if(acknowledge && earlyAccent)recordEarly(EarlyAcknowledged);
    if(pulseStart) {
        pulseStart=0;
        KillTimer(widget,pulseTimer);
    }
    if(persistentEarlyTest)RemovePropW(widget,L"EarlyPulse");
    InvalidateRect(widget,nullptr,FALSE);
}
static void armPulse() {
    if(!settings.flash || (earlyState & (EarlyPulsed|EarlyAcknowledged)))return;
    recordEarly(EarlyPulsed);
    if(animateUI()) {
        pulseStart=GetTickCount64();
        if(!SetTimer(widget,pulseTimer,30,nullptr))pulseStart=0;
    }
    if(persistentEarlyTest && pulseStart)SetPropW(widget,L"EarlyPulse",reinterpret_cast<HANDLE>(1));
    InvalidateRect(widget,nullptr,FALSE);
}

static int64_t previewClock() {
    return demoClock+(previewClockStart?int64_t((GetTickCount64()-previewClockStart)/1000):0);
}
static int64_t reminderNow() {
    if (testNow) return testNow;
    if (demoClock) return previewClock();
    FILETIME clock;
    GetSystemTimeAsFileTime(&clock);
    return seconds(clock);
}

static bool friday(int prayer, int64_t at) { return prayer == 2 && localCalendar(at).wDayOfWeek == 5; }
static int leadMinutes(int prayer, int64_t at) { return friday(prayer, at) ? settings.fridayAhead : settings.ahead; }
static LPCWSTR prayerTitle(int prayer, int64_t at) {
    return friday(prayer, at) ? tr(L"Jumu’ah", L"الجمعة") : names[settings.arabic][prayer];
}
static std::wstring durationText(int64_t minutes,bool rtl);
static LPCWSTR earlyEncouragement() {
    return friday(reminder.prayer,reminder.at) ?
        tr(L"Make wudu and head to the mosque for Jumu’ah.",L"توضّأ وتوجّه إلى المسجد لصلاة الجمعة.") :
        tr(L"Make wudu and head to the mosque for prayer.",L"توضّأ وتوجّه إلى المسجد للصلاة.");
}
static std::wstring earlyCountdown(int64_t now) {
    return durationText(std::max<int64_t>(1,(reminder.at-now+59)/60),settings.arabic);
}

static bool quietNotice(int prayer, int64_t at, const std::wstring &text) {
    if (!trayReady) return false;
    auto notice = tray;
    notice.uFlags = NIF_INFO;
    notice.dwInfoFlags = NIIF_USER | NIIF_NOSOUND | NIIF_RESPECT_QUIET_TIME;
    notice.hBalloonIcon=tray.hIcon;
    wcsncpy_s(notice.szInfoTitle, prayerTitle(prayer, at), _TRUNCATE);
    wcsncpy_s(notice.szInfo, text.c_str(), _TRUNCATE);
    const BOOL accepted = Shell_NotifyIconW(NIM_MODIFY, &notice);
    if (reminderTest && accepted) SetPropW(host, L"NoticeAccepted", (HANDLE)1);
    return accepted != FALSE;
}

static bool presentation() {
    if(previewPresentation)return true;
    QUERY_USER_NOTIFICATION_STATE state{};
    if (SUCCEEDED(SHQueryUserNotificationState(&state)) &&
        (state == QUNS_RUNNING_D3D_FULL_SCREEN || state == QUNS_PRESENTATION_MODE)) return true;
    const auto monitor = MonitorFromWindow(GetForegroundWindow(), MONITOR_DEFAULTTONULL);
    MONITORINFO info{sizeof(info)};
    return monitor && GetMonitorInfoW(monitor, &info) && fullScreen(monitor, info.rcMonitor);
}

static void clearReminder() {
    if (card && IsWindowVisible(card)) {
        ShowWindow(card, SW_HIDE);
        if(!form&&(!panel||!IsWindowVisible(panel)))releaseDrawing();
    }
    reminder = {};
    KillTimer(host, reminderTimer);
}

static LPCWSTR encouragement() {
    if (reminder.snoozes == 2)
        return tr(L"Pause here and head to the mosque now for prayer in congregation.",
                  L"توقّف هنا، وتوجّه الآن إلى المسجد لتصلّي مع الجماعة.");
    if (reminder.snoozes == 1)
        return tr(L"It’s time to step away. Save your work and head to the mosque.",
                  L"حان وقت القيام. احفظ عملك وتوجّه إلى المسجد.");
    if (friday(reminder.prayer, reminder.at))
        return tr(L"Set your work aside and head to the mosque for Jumu’ah.",
                  L"اترك ما بيدك وتوجّه إلى المسجد لصلاة الجمعة.");
    static const LPCWSTR phrases[][2] = {
        {L"Save your work and head to the mosque to pray together.", L"احفظ عملك وتوجّه إلى المسجد لتصلّي مع الجماعة."},
        {L"Take a break from the screen. There’s time to join the congregation.", L"خذ استراحة من الشاشة، وأدرك الصلاة مع الجماعة."},
        {L"Leave the screen for a while and make your way to the mosque.", L"دع الشاشة قليلًا، وامضِ إلى المسجد لصلاة الجماعة."},
    };
    return phrases[(civilDay(reminder.at) / secondsPerDay) % ARRAYSIZE(phrases)][settings.arabic];
}

static void updateReminder(int64_t now);

static const Hadith *cardHadith() {
    if (reminder.early || plainReminder() || !settings.hadith) return nullptr;
    if (reminderTest && previewHadith >= 0) return &hadiths[previewHadith];
    const auto use = friday(reminder.prayer, reminder.at) ? HadithUse::Friday :
        reminder.prayer == 0 || reminder.prayer == 5 ? HadithUse::DawnNight : HadithUse::General;
    const Hadith *eligible[ARRAYSIZE(hadiths)]{};
    size_t count = 0;
    for (const auto &item : hadiths)
        if (item.use == use || (use == HadithUse::DawnNight && item.use == HadithUse::General))
            eligible[count++] = &item;
    const auto day = civilDay(reminder.at) / secondsPerDay;
    return count ? eligible[day % count] : nullptr;
}

static constexpr int cardWidth=420;
static float cardZoom=1;
static float cardActionY=132, cardQuoteHeight=0, cardQuoteWidth=372;
static float reminderWidth() { return reminder.early?360.f:cardWidth; }
static bool cardHasLater() { return !reminder.early && !plainReminder() && reminder.snoozes<2; }
static int cardHot,cardOldHot,cardDown;
static ULONGLONG cardHoverAt;
static Box cardButton(int id) {
    if(id==stopAdhan)return box(141,17,138,32);
    if(reminder.early) return box(settings.arabic?16:252,cardActionY,92,36);
    const bool primary=id==going, single=!cardHasLater();
    const float width=single?388:primary?208:170;
    const float x=single?16:primary?16:234;
    return box(settings.arabic?cardWidth-x-width:x,cardActionY,width,42);
}
static LPCWSTR cardButtonText(int id) {
    if(id==stopAdhan)return tr(L"Stop Adhan",L"إيقاف الأذان");
    if(reminder.early || plainReminder()) return tr(L"Okay",L"حسنًا");
    return id==going?tr(L"I’m going to the mosque",L"ذاهب إلى المسجد"):
        tr(L"Remind me in 5 minutes",L"ذكّرني بعد 5 دقائق");
}
static void drawCard(HWND window,HDC target) {
    RECT r{};GetClientRect(window,&r);
    Surface s(target,r,float(dpi)/96*cardZoom);
    if(!s.active)return;
    const bool rtl=settings.arabic;
    s.dc->Clear(paper());
    const float width=reminderWidth();
    paintSky(s,box(0,0,width,65),prayerSky(reminder.prayer));
    s.text(prayerTitle(reminder.prayer,reminder.at),box(18,10,width-36,46),24,color(0xFFFFFF),rtl,true);
    s.text(timeText(reminder.at),box(rtl?18:width-106,10,88,46),24,color(0xFFFFFF),false,true,false,false,true);
    if(reminder.early) {
        s.text(earlyCountdown(reminderNow()),box(18,74,width-36,27),15,contentInk(),rtl,true);
        if(settings.mosque)
            s.text(earlyEncouragement(),box(18,104,width-36,40),15,quietInk(),rtl,false,true);
    } else s.text(plainReminder()?tr(L"It’s time to pray.",L"حان وقت الصلاة."):encouragement(),
        box(18,77,384,47),15,contentInk(),rtl,false,true);
    if(const auto item=cardHadith()) {
        const bool ar=rtl||!*item->english;
        s.stroke(18,126,402,126,controlInk());
        s.text(ar?item->arabic:item->english,box(ar?396-cardQuoteWidth:24,139,cardQuoteWidth,cardQuoteHeight),ar?24:15,contentInk(),ar,false,true,ar);
        s.text(rtl?item->sourceAr:item->sourceEn,box(20,147+cardQuoteHeight,380,22),12,quietInk(),rtl);
    }
    for(int id:{going,later,stopAdhan}) {
        if((id==later&&!cardHasLater()) || (id==stopAdhan&&(reminder.early||!prayerAudio())))continue;
        const bool down=cardDown==id, primary=id==going&&!reminder.early;
        const auto b=down?pressBox(cardButton(id)):cardButton(id);
        const float elapsed=float(GetTickCount64()-cardHoverAt);
        const float hover=id==cardHot?std::min(1.f,elapsed/100):id==cardOldHot?1-std::min(1.f,elapsed/150):0;
        s.fill(b,actionInk(primary?amber():controlInk(),hover,down,primary),9);
        if(primary&&hover&&!down)s.outline(b,color(0xFFEDBE,hover),9);
        s.text(cardButtonText(id),b,14,primary?(hover>.25f&&!down?color(0x2A1C05):amberText()):contentInk(),rtl,true,false,false,true);
    }
}
static void hoverCard(HWND window,int next) {
    if(next==cardHot)return;
    cardOldHot=cardHot;cardHot=next;
    cardHoverAt=animateUI()?GetTickCount64():0;
    if(cardHoverAt)SetTimer(window,7,15,nullptr);
    InvalidateRect(window,nullptr,FALSE);
}
static int cardAt(LPARAM l) {
    const float x=GET_X_LPARAM(l)*96.f/(dpi*cardZoom),y=GET_Y_LPARAM(l)*96.f/(dpi*cardZoom);
    for(int id:{going,later,stopAdhan}) {
        if((id==later&&!cardHasLater()) || (id==stopAdhan&&(reminder.early||!prayerAudio())))continue;
        const auto r=cardButton(id);
        if(x>=r.left&&x<r.right&&y>=r.top&&y<r.bottom)return id;
    }
    return 0;
}
static LRESULT CALLBACK reminderProcedure(HWND window, UINT message, WPARAM w, LPARAM l) {
    switch(message) {
        case WM_GETOBJECT: if(LONG(l)==OBJID_CLIENT)return surfaceAccessible(window,w); break;
        case WM_MOUSEACTIVATE:return MA_NOACTIVATE;
        case WM_CLOSE:return 0;
        case WM_ERASEBKGND:return 1;
        case WM_MOUSEMOVE:{
            if(!demo||w!=0x10000) {
                TRACKMOUSEEVENT t{sizeof(t),TME_LEAVE,window,0};TrackMouseEvent(&t);
            }
            const int next=cardAt(l);
            SetCursor(LoadCursorW(nullptr,next?IDC_HAND:IDC_ARROW));
            hoverCard(window,next);
            return 0;
        }
        case WM_MOUSELEAVE:hoverCard(window,0);return 0;
        case WM_TIMER:
            if(w==7){InvalidateRect(window,nullptr,FALSE);if(GetTickCount64()-cardHoverAt>=150)KillTimer(window,7);return 0;}
            break;
        case WM_CAPTURECHANGED:cardDown=0;InvalidateRect(window,nullptr,FALSE);return 0;
        case WM_LBUTTONDOWN:cardDown=cardAt(l);if(cardDown)SetCapture(window);InvalidateRect(window,nullptr,FALSE);return 0;
        case WM_LBUTTONUP:{
            const auto down=cardDown;cardDown=0;ReleaseCapture();
            if(down==cardAt(l)&&down)SendMessageW(window,WM_COMMAND,down,0);
            InvalidateRect(window,nullptr,FALSE);return 0;
        }
        case WM_COMMAND:
            if (!reminder.at || !IsWindowVisible(window)) return 0;
            if (LOWORD(w) == stopAdhan && !reminder.early && prayerAudio())stopSound();
            if (LOWORD(w) == going) {
                if(reminder.early) { recordEarly(EarlyDismissed);stopPulse(true); }
                else if(prayerAudio())stopSound();
                clearReminder();
            }
            if (LOWORD(w) == later && cardHasLater()) {
                if(prayerAudio())stopSound();
                ++reminder.snoozes;
                reminder.due = reminderNow() + 300;
                updateReminder(reminderNow());
            }
            return 0;
        case WM_PAINT:{PAINTSTRUCT ps;drawCard(window,BeginPaint(window,&ps));EndPaint(window,&ps);return 0;}
        case WM_PRINTCLIENT:drawCard(window,(HDC)w);return 0;
    }
    return DefWindowProcW(window,message,w,l);
}


static void updateReminder(int64_t now) {
    KillTimer(host, reminderTimer);
    if (!reminder.at) return;
    if (reminder.early && now >= reminder.at) { clearReminder(); return; }
    if (persistentEarlyTest && card)
        SetPropW(card,L"EarlyMinutes",reinterpret_cast<HANDLE>(reminder.early?(reminder.at-now+59)/60:0));
    const bool quiet = presentation();
    if (quiet) {
        if(reminder.early && pulseStart)stopPulse();
        if (reminder.early && !(earlyState & EarlyQuietNotice) && trayReady) {
            auto text=earlyCountdown(now);
            if(settings.mosque) text+=L". "+std::wstring(earlyEncouragement());
            if(quietNotice(reminder.prayer,reminder.at,text))recordEarly(EarlyQuietNotice);
        } else if (!reminder.early && !reminder.deferred && now >= reminder.due) {
            reminder.deferred = true;
            if(settings.notify)quietNotice(reminder.prayer, reminder.at, tr(L"It’s time to pray.", L"حان وقت الصلاة."));
        }
        if (card) ShowWindow(card, SW_HIDE);
        if(!reminder.early&&prayerAudio())stopSound();
    }
    if (reminder.deferred && now - reminder.at >= 1200) { clearReminder(); return; }
    if (now < reminder.due || quiet) {
        if (card) ShowWindow(card, SW_HIDE);
        SetTimer(host, reminderTimer, UINT(now < reminder.due ? (reminder.due - now) * 1000 : 2000), nullptr);
        return;
    }
    if (card && IsWindowVisible(card)) {
        if(reminder.early) {armPulse();InvalidateRect(card,nullptr,FALSE);}
        return;
    }
    if (!card) {
        card = CreateWindowExW(WS_EX_NOACTIVATE | WS_EX_TOPMOST | WS_EX_TOOLWINDOW, cardClass,
            tr(L"Prayer reminder", L"تذكير بالصلاة"), WS_POPUP | WS_BORDER,
            0, 0, 0, 0, nullptr, nullptr, instance, nullptr);
        if (!card) return;
        rounded(card);
        if(persistentEarlyTest && reminder.early)
            SetPropW(card,L"EarlyMinutes",reinterpret_cast<HANDLE>((reminder.at-now+59)/60));
    }
    const auto monitor = MonitorFromWindow(widget, MONITOR_DEFAULTTOPRIMARY);
    MONITORINFO info{sizeof(info)};
    if (!GetMonitorInfoW(monitor, &info)) return;
    cardActionY=reminder.early?(settings.mosque?147.f:107.f):132.f;
    cardQuoteHeight=0; cardQuoteWidth=372;
    if(const auto item=cardHadith()) {
        const bool ar=settings.arabic||!*item->english;
        const auto dc=GetDC(card); RECT sample{0,0,4,4};
        {
            Surface s(dc,sample,float(dpi)/96);
            if(s.active) {
                const std::wstring text=ar?item->arabic:item->english;
                UINT32 originalCount=0, best=0;
                // Keep the same line count and give the shortest line as much text as possible.
                for(float width=372;width>=260;width-=8) {
                    auto quote=s.layout(text,width,800,ar?24:15,ar,false,true,ar);
                    DWRITE_TEXT_METRICS metrics{};
                    DWRITE_LINE_METRICS lines[8]{};
                    UINT32 count=0;
                    if(!quote || FAILED(quote->GetMetrics(&metrics)) ||
                        FAILED(quote->GetLineMetrics(lines,ARRAYSIZE(lines),&count)) || !count)break;
                    if(!originalCount)originalCount=count;
                    if(count!=originalCount)break;
                    UINT32 shortest=UINT_MAX;
                    for(UINT32 i=0;i<count;++i)shortest=std::min(shortest,lines[i].length-lines[i].trailingWhitespaceLength);
                    if(shortest>best) {
                        cardQuoteWidth=width;cardQuoteHeight=metrics.height;best=shortest;
                    }
                    if(count==1)break;
                }
            }
        }
        ReleaseDC(card,dc);
        cardActionY=177+cardQuoteHeight;
    }
    cardHot=cardOldHot=cardDown=0;
    const int heightAtDefault=scale(int(std::ceil(cardActionY+(reminder.early?48:58))));
    const int margin=scale(12);
    cardZoom=std::min({popupZoom(settings.reminderSize),
        float(info.rcWork.right-info.rcWork.left-margin)/scale(int(reminderWidth())),
        float(info.rcWork.bottom-info.rcWork.top-margin)/heightAtDefault});
    const int width=int(std::round(scale(int(reminderWidth()))*cardZoom));
    const int height=int(std::round(heightAtDefault*cardZoom));
    SetWindowPos(card, HWND_TOPMOST, info.rcWork.right-width-scale(12), info.rcWork.bottom-height-scale(12),
        width, height, SWP_NOACTIVATE | SWP_SHOWWINDOW);
    if(reminder.early)armPulse();
    InvalidateRect(card, nullptr, TRUE);
}

static void syncEarly(int prayer,int64_t at,int64_t day,int64_t now,int64_t &wake) {
    if(earlyAt && now>=earlyAt && (earlyState & EarlyShown))recordEarly(EarlyCompleted);
    const bool eligible=at>now && settings.notify && (!demo || reminderTest);
    if(eligible && (day!=earlyDay || prayer!=earlyPrayer)) {
        if(pulseStart)stopPulse();
        earlyDay=day;earlyPrayer=prayer;
        earlyState=(!demo || persistentEarlyTest)?
            GetPrivateProfileIntW(earlySection().c_str(),std::to_wstring(prayer).c_str(),0,earlyFile().c_str()):0;
    }
    if(eligible)earlyAt=at;
    const int lead=eligible?leadMinutes(prayer,at):0;
    const bool accent=lead && !(earlyState & EarlyCompleted) && ((earlyState & EarlyShown) || at-lead*60<=now);
    if(earlyAccent!=accent) {earlyAccent=accent;stopPulse();}
    if(!settings.flash && pulseStart)stopPulse();
    if(lead && !(earlyState & (EarlyDismissed|EarlyCompleted))) {
        const auto target=at-lead*60;
        if(target<=now || (earlyState & EarlyShown)) {
            recordEarly(EarlyShown);
            if(!reminder.early || reminder.at!=at || reminder.prayer!=prayer) {
                clearReminder();
                reminder={prayer,0,at,0,false,true};
            }
            wake=std::min(wake,at);
            updateReminder(now);
            return;
        }
        wake=std::min(wake,target);
    }
    if(reminder.early)clearReminder();
}

static void notifyPrayer(int prayer, int64_t at, int64_t now) {
    if (prayer == 1 || (demo && !reminderTest)) return;
    if(reminder.early)clearReminder();
    const bool quiet=presentation();
    if(!quiet && settings.adhan) {
        if(audioPreview)stopSound();
        playPrayerAdhan(prayer);
    }
    if((settings.notify&&settings.mosque) || settings.adhan) {
        if(card&&IsWindowVisible(card))ShowWindow(card,SW_HIDE);
        reminder={prayer,0,at,at,false,false};
        updateReminder(now);
    } else if(settings.notify)quietNotice(prayer,at,tr(L"It’s time to pray.",L"حان وقت الصلاة."));
}
