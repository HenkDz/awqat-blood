#include "hadith.h"
static constexpr UINT_PTR reminderTimer = 3, audioTimer = 4;
static constexpr int going = 301, later = 302;
static bool reminderTest, previewPresentation;
static int previewHadith = -1;
static int64_t testNow;
static struct Reminder {
    int prayer = 0, snoozes = 0;
    int64_t at = 0, due = 0;
    bool deferred = false;
} reminder;

static int64_t reminderNow() {
    if (testNow) return testNow;
    FILETIME clock;
    GetSystemTimeAsFileTime(&clock);
    return seconds(clock);
}

static bool friday(int prayer, int64_t at) { return prayer == 2 && localCalendar(at).wDayOfWeek == 5; }
static int leadMinutes(int prayer, int64_t at) { return friday(prayer, at) ? settings.fridayAhead : settings.ahead; }
static LPCWSTR prayerTitle(int prayer, int64_t at) {
    return friday(prayer, at) ? tr(L"Jumu’ah", L"الجمعة") : names[settings.arabic][prayer];
}

static void quietNotice(int prayer, int64_t at, const std::wstring &text) {
    if (!trayReady) return;
    auto notice = tray;
    notice.uFlags = NIF_INFO;
    notice.dwInfoFlags = NIIF_USER | NIIF_NOSOUND | NIIF_RESPECT_QUIET_TIME;
    notice.hBalloonIcon=tray.hIcon;
    wcsncpy_s(notice.szInfoTitle, prayerTitle(prayer, at), _TRUNCATE);
    wcsncpy_s(notice.szInfo, text.c_str(), _TRUNCATE);
    const BOOL accepted = Shell_NotifyIconW(NIM_MODIFY, &notice);
    if (reminderTest && accepted) SetPropW(host, L"NoticeAccepted", (HANDLE)1);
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

static void stopSound() {
    if (audioPlaying) PlaySoundW(nullptr, nullptr, 0);
    audioPlaying = false;
    KillTimer(host, audioTimer);
}

static void clearReminder() {
    if (card) ShowWindow(card, SW_HIDE);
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
    if (!settings.hadith) return nullptr;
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
static int cardHot,cardOldHot,cardDown;
static ULONGLONG cardHoverAt;
static Box cardButton(int id) {
    const bool primary=id==going, single=reminder.snoozes>=2;
    const float width=single?388:primary?208:170;
    const float x=single?16:primary?16:234;
    return box(settings.arabic?cardWidth-x-width:x,cardActionY,width,42);
}
static LPCWSTR cardButtonText(int id) {
    return id==going?tr(L"I’m going to the mosque",L"ذاهب إلى المسجد"):
        tr(L"Remind me in 5 minutes",L"ذكّرني بعد 5 دقائق");
}
static void drawCard(HWND window,HDC target) {
    RECT r{};GetClientRect(window,&r);
    Surface s(target,r,float(dpi)/96*cardZoom);
    if(!s.active)return;
    const bool rtl=settings.arabic;
    s.dc->Clear(paper());
    paintSky(s,box(0,0,420,65),prayerSky(reminder.prayer));
    s.text(prayerTitle(reminder.prayer,reminder.at),box(18,10,384,46),24,color(0xFFFFFF),rtl,true);
    s.text(timeText(reminder.at),box(rtl?18:314,10,88,46),24,color(0xFFFFFF),false,true,false,false,true);
    s.text(encouragement(),box(18,77,384,47),15,contentInk(),rtl,false,true);
    if(const auto item=cardHadith()) {
        const bool ar=rtl||!*item->english;
        s.stroke(18,126,402,126,controlInk());
        s.text(ar?item->arabic:item->english,box(ar?396-cardQuoteWidth:24,139,cardQuoteWidth,cardQuoteHeight),ar?24:15,contentInk(),ar,false,true,ar);
        s.text(rtl?item->sourceAr:item->sourceEn,box(20,147+cardQuoteHeight,380,22),12,quietInk(),rtl);
    }
    for(int id:{going,later}) {
        if(id==later&&reminder.snoozes>=2)continue;
        const bool down=cardDown==id, primary=id==going;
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
    for(int id:{going,later}) {
        if(id==later&&reminder.snoozes>=2)continue;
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
            if (LOWORD(w) == going) { stopSound(); clearReminder(); }
            if (LOWORD(w) == later && reminder.snoozes < 2) {
                stopSound();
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
    const bool quiet = presentation();
    if (quiet) {
        if (!reminder.deferred && now >= reminder.due) {
            reminder.deferred = true;
            quietNotice(reminder.prayer, reminder.at, tr(L"It’s time to pray.", L"حان وقت الصلاة."));
        }
        if (card) ShowWindow(card, SW_HIDE);
        stopSound();
    }
    if (reminder.deferred && now - reminder.at >= 1200) { clearReminder(); return; }
    if (now < reminder.due || quiet) {
        if (card) ShowWindow(card, SW_HIDE);
        SetTimer(host, reminderTimer, UINT(now < reminder.due ? (reminder.due - now) * 1000 : 2000), nullptr);
        return;
    }
    if (card && IsWindowVisible(card)) return;
    if (!card) {
        card = CreateWindowExW(WS_EX_NOACTIVATE | WS_EX_TOPMOST | WS_EX_TOOLWINDOW, cardClass,
            tr(L"Prayer reminder", L"تذكير بالصلاة"), WS_POPUP | WS_BORDER,
            0, 0, 0, 0, nullptr, nullptr, instance, nullptr);
        if (!card) return;
        rounded(card);
    }
    const auto monitor = MonitorFromWindow(widget, MONITOR_DEFAULTTOPRIMARY);
    MONITORINFO info{sizeof(info)};
    if (!GetMonitorInfoW(monitor, &info)) return;
    cardActionY=132; cardQuoteHeight=0; cardQuoteWidth=372;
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
    const int heightAtDefault=scale(int(std::ceil(cardActionY+58)));
    const int margin=scale(12);
    cardZoom=std::min({popupZoom(settings.reminderSize),
        float(info.rcWork.right-info.rcWork.left-margin)/scale(cardWidth),
        float(info.rcWork.bottom-info.rcWork.top-margin)/heightAtDefault});
    const int width=int(std::round(scale(cardWidth)*cardZoom));
    const int height=int(std::round(heightAtDefault*cardZoom));
    SetWindowPos(card, HWND_TOPMOST, info.rcWork.right-width-scale(12), info.rcWork.bottom-height-scale(12),
        width, height, SWP_NOACTIVATE | SWP_SHOWWINDOW);
    InvalidateRect(card, nullptr, TRUE);
}

static void notifyPrayer(int prayer, bool before, int64_t at, int64_t now) {
    if (prayer == 1 || (demo && !reminderTest)) return;
    if (before && settings.notify) {
        const int lead = leadMinutes(prayer, at);
        const auto minutes = std::to_wstring(lead);
        auto text = std::wstring(prayerTitle(prayer, at)) + tr(L" in ", L" بعد ");
        if (!settings.arabic) text += minutes + L" min.";
        else if (lead == 1) text += L"دقيقة.";
        else if (lead == 2) text += L"دقيقتين.";
        else text += minutes + (lead % 100 >= 3 && lead % 100 <= 10 ? L" دقائق." : L" دقيقة.");
        if (settings.mosque) text += tr(L" Save your work, make wudu, and head to the mosque.",
                                       L" احفظ عملك، توضّأ، وتوجّه إلى المسجد.");
        quietNotice(prayer, at, text);
    } else if (!before) {
        const bool quiet = presentation();
        if (settings.notify && settings.mosque) {
            reminder = {prayer, 0, at, at, false};
            updateReminder(now);
        } else if (settings.notify) quietNotice(prayer, at, tr(L"It’s time to pray.", L"حان وقت الصلاة."));
        if (!quiet && settings.adhan && !settings.wave.empty()) {
            stopSound();
            audioPlaying = PlaySoundW(settings.wave.c_str(), nullptr, SND_FILENAME | SND_ASYNC | SND_NODEFAULT) != FALSE;
            if (audioPlaying) {
                SetTimer(host, audioTimer, 30000, nullptr);
                if (reminderTest) SetPropW(host, L"AudioStarted", (HANDLE)1);
            }
        }
    }
}
