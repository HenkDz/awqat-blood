#define WIN32_LEAN_AND_MEAN
#define UNICODE
#define _UNICODE
#define NOMINMAX
#include <windows.h>
#include <windowsx.h>
#include <shellapi.h>
#include <shlwapi.h>
#include <uiautomation.h>
#include <xmllite.h>
#include <dwmapi.h>
#include <mfplay.h>
#include <mmdeviceapi.h>
#include <commdlg.h>
#include <commctrl.h>
#include <gdiplus.h>
#include <d2d1.h>
#include <dwrite_3.h>
#include <wincodec.h>
#include <wrl/client.h>
#include <oleacc.h>
#include <stdint.h>
#include <cstdio>
#include <cmath>
#include <algorithm>
#include <map>
#include <string>
#include <vector>
#include <memory>
#include "settings.h"

extern "C" int awqat_times(double jd, double lat, double lon, double fajr, double isha, double interval,
    double shadow, int rule, int *results, size_t count);
extern "C" int awqat_heights(double,double,double,double,double,double *,size_t);
extern "C" int awqat_algeria(double jd, double lat, double lon, double shadow, int rule, int *out, size_t count);

static constexpr int64_t secondsPerDay = 86400, ticksPerSecond = 10000000;
static constexpr double windowsEpoch = 2305813.5;
static LPCWSTR tr(LPCWSTR en, LPCWSTR ar) { return settings.arabic ? ar : en; }
static const wchar_t *names[2][6] = {
    {L"Fajr", L"Sunrise", L"Dhuhr", L"Asr", L"Maghrib", L"Isha"},
    {L"الفجر", L"الشروق", L"الظهر", L"العصر", L"المغرب", L"العشاء"}
};

static int64_t seconds(FILETIME time) {
    ULARGE_INTEGER value;
    value.LowPart = time.dwLowDateTime;
    value.HighPart = time.dwHighDateTime;
    return int64_t(value.QuadPart / ticksPerSecond);
}

static int64_t seconds(const SYSTEMTIME &date) {
    FILETIME value{};
    return SystemTimeToFileTime(&date, &value) ? seconds(value) : 0;
}

static SYSTEMTIME calendar(int64_t instant) {
    ULARGE_INTEGER value;
    value.QuadPart = instant * ticksPerSecond;
    const FILETIME time{value.LowPart, value.HighPart};
    SYSTEMTIME date{};
    FileTimeToSystemTime(&time, &date);
    return date;
}

static DYNAMIC_TIME_ZONE_INFORMATION zone{};

static bool findZone(const std::wstring &key, DYNAMIC_TIME_ZONE_INFORMATION &result) {
    if (key.empty()) return GetDynamicTimeZoneInformation(&result) != TIME_ZONE_ID_INVALID;
    for (DWORD i = 0; EnumDynamicTimeZoneInformation(i, &result) == ERROR_SUCCESS; ++i)
        if (key == result.TimeZoneKeyName) return true;
    return false;
}

static bool refreshZone() { return findZone(settings.zone, zone); }

static SYSTEMTIME localCalendar(int64_t now) {
    const auto utc = calendar(now);
    SYSTEMTIME local{};
    SystemTimeToTzSpecificLocalTimeEx(&zone, &utc, &local);
    return local;
}

static int64_t civilDay(int64_t utc) {
    auto local = localCalendar(utc);
    local.wHour = local.wMinute = local.wSecond = local.wMilliseconds = 0;
    return seconds(local);
}

static bool calculate(const Settings &s, int64_t day, int64_t (&values)[6]) {
    if (!s.valid()) return false;
    const auto &method = methods[s.method];
    int minutes[6]{};
    const double jd = windowsEpoch + double(day / secondsPerDay), shadow = s.hanafi ? 2 : 1;
    const int okay = s.method == 0 ? awqat_algeria(jd, s.lat, s.lon, shadow, s.rule, minutes, ARRAYSIZE(minutes)) :
        awqat_times(jd, s.lat, s.lon, method.fajr, method.isha, method.interval, shadow, s.rule, minutes, ARRAYSIZE(minutes));
    if (!okay) return false;
    minutes[2] += method.noon;
    for (int i = 0; i < 6; ++i) values[i] = day + 60LL * (minutes[i] + s.adjustments[i]);
    return true;
}

// Offline diagnostic. The private comparison never writes coordinates or actual prayer times.
static int calculateFile(const wchar_t *input, const wchar_t *output, bool privateConfig, bool wallTime = false) {
    FILE *in = _wfopen(input, L"rt");
    if (!in) return 2;
    FILE *out = _wfopen(output, L"wt");
    if (!out) { fclose(in); return 2; }
    const auto original = privateConfig ? fromFields(readOriginal(), true) : Settings{};
    char line[512];
    int count = 0, status = 0;
    while (fgets(line, sizeof(line), in)) {
        int y, m, d, school, expected[6];
        Settings sample = original;
        sample.place = privateConfig ? original.place : L"Fixture";
        int fields;
        if (privateConfig) {
            fields = sscanf_s(line, "%d %d %d %d %d %d %d %d %d", &y, &m, &d,
                &expected[0], &expected[1], &expected[2], &expected[3], &expected[4], &expected[5]);
            if (fields != 9) { status = 3; break; }
        } else {
            fields = sscanf_s(line, "%d %d %d %lf %lf %d %d %d", &y, &m, &d,
                &sample.lat, &sample.lon, &sample.method, &sample.rule, &school);
            if (fields != 8) { status = 3; break; }
            sample.hanafi = school != 0;
        }
        SYSTEMTIME date{};
        date.wYear = WORD(y); date.wMonth = WORD(m); date.wDay = WORD(d);
        const int64_t base = seconds(date);
        int64_t values[6]{};
        if (privateConfig && !sample.valid()) { status = 4; break; }
        if (!base || !calculate(sample, base, values)) fputs("unavailable\n", out);
        else {
            for (int i = 0; i < 6; ++i) {
                int minute = int((values[i] - base) / 60);
                if (privateConfig || wallTime) {
                    const auto local = localCalendar(values[i]);
                    minute = local.wHour * 60 + local.wMinute;
                    if (privateConfig) {
                        minute -= expected[i];
                        if (minute > 720) minute -= 1440;
                        if (minute < -720) minute += 1440;
                    }
                }
                fprintf(out, i == 5 ? "%d\n" : "%d ", minute);
            }
        }
        ++count;
    }
    fclose(in);
    fclose(out);
    return count ? status : 3;
}

static constexpr wchar_t hostClass[] = L"AwqatBlood.Host", widgetClass[] = L"AwqatBlood.Widget";
static constexpr wchar_t panelClass[] = L"AwqatBlood.Panel", settingsClass[] = L"AwqatBlood.Settings";
static constexpr UINT trayEvent = WM_APP + 1;
static constexpr UINT_PTR timeTimer = 1, layoutTimer = 2;
static constexpr int toggleCmd = 100, settingsCmd = 101, quitCmd = 102;
static HINSTANCE instance;
static HWND host, widget, panel, form;
static HWND card;
static constexpr wchar_t cardClass[] = L"AwqatBlood.Reminder";


static IUIAutomation *automation;
static HWINEVENTHOOK shellHook, reorderHook, foregroundHook, foregroundLocationHook;
static NOTIFYICONDATAW tray{};
static bool trayReady, widgetEnabled = true, demo;
static UINT taskbarCreated, dpi = 96;
static UINT previewDpi;
static RECT widgetRect{};
static RECT lastTaskbarRect{};
static HWND lastTaskbar;
static unsigned layoutFailures;
static ULONGLONG layoutDue, previewFailureUntil;
static bool fullscreenRetry, emptyTaskbar;
static unsigned previewLayoutFailure;
static float panelShrink = 1.0f;

static HICON icon;
static int64_t shownDay, sampled, scheduleDay, demoClock, announced[18];
static int previousIndex = -1, nextIndex = -1;
static int64_t timetable[18];
static std::wstring summaryName, summaryTime, countdown, panelKey, widgetName, widgetTime;
static int64_t widgetSample=0;
static bool widgetUrgent,widgetDown;
static COLORREF barSample=CLR_INVALID;

static std::wstring shortCountdown(int64_t secondsLeft,bool secondsEnabled,bool elapsed=false) {
    const auto mins=(secondsLeft+(secondsEnabled||elapsed?0:59))/60;
    std::wstring text;
    if(mins>=60)text=std::to_wstring(mins/60)+tr(L"h ",L" س ");
    text+=std::to_wstring(mins%60)+tr(L"m",L" د");
    if(secondsEnabled)text+=L" "+std::to_wstring(secondsLeft%60)+tr(L"s",L" ث");
    if(elapsed)return settings.arabic?L"مضى "+text:text+L" elapsed";
    return std::wstring(tr(L"In ",L"بعد "))+text;
}
struct PrayerInterval {int previous=-1, next=-1;};
static PrayerInterval prayerInterval(int64_t now,const int64_t *times,int count) {
    PrayerInterval interval;
    for(int i=0;i<count;++i) {
        if(i%6==1||!times[i])continue;
        if(times[i]<=now) {
            if(interval.previous<0||times[i]>=times[interval.previous])interval.previous=i;
        }
        else if(interval.next<0||times[i]<times[interval.next])interval.next=i;
    }
    return interval;
}
static int64_t prayerMidpoint(int64_t previous,int64_t next) {
    return next-(next-previous)/2;
}
static bool dark = true;
#include "surface.h"

static int scale(int n) { return MulDiv(n, dpi, 96); }
static void repaintPreferences();

static void refreshTheme() {
    DWORD value = 0, bytes = sizeof(value);
    RegGetValueW(HKEY_CURRENT_USER, L"Software\\Microsoft\\Windows\\CurrentVersion\\Themes\\Personalize",
        L"SystemUsesLightTheme", RRF_RT_REG_DWORD, nullptr, &value, &bytes);
    const bool current = settings.theme ? settings.theme == 2 : value == 0;
    if (current != dark) {
        dark = current;
        InvalidateRect(widget, nullptr, FALSE);
        if (panel) InvalidateRect(panel, nullptr, FALSE);
        if (card) RedrawWindow(card,nullptr,nullptr,RDW_INVALIDATE|RDW_ALLCHILDREN);
        if (form) repaintPreferences();
    }
}

static std::wstring timeText(int64_t when) {
    if (!when) return L"—";
    const auto time = localCalendar(when);
    wchar_t text[16];
    swprintf_s(text, L"%02u:%02u", time.wHour, time.wMinute);
    return text;
}

static std::wstring hijriText(int64_t day) {
    const auto date = calendar(day + settings.hijri * secondsPerDay);
    wchar_t text[100];
    if (GetDateFormatEx(L"ar-SA", 0, &date, L"d M yyyy", text, ARRAYSIZE(text), nullptr)) {
        int d, m, y;
        if (swscanf_s(latinDigits(text).c_str(), L"%d %d %d", &d, &m, &y) == 3 && m >= 1 && m <= 12) {
            static const wchar_t *months[2][12] = {
                {L"Muharram", L"Safar", L"Rabi I", L"Rabi II", L"Jumada I", L"Jumada II",
                 L"Rajab", L"Sha'ban", L"Ramadan", L"Shawwal", L"Dhu al-Qidah", L"Dhu al-Hijjah"},
                {L"محرم", L"صفر", L"ربيع الأول", L"ربيع الآخر", L"جمادى الأولى", L"جمادى الآخرة",
                 L"رجب", L"شعبان", L"رمضان", L"شوال", L"ذو القعدة", L"ذو الحجة"}
            };
            return std::to_wstring(d) + L" " + months[settings.arabic][m-1] + L" " + std::to_wstring(y);
        }
    }
    return tr(L"Hijri date unavailable", L"التاريخ الهجري غير متاح");
}

static void addTray() {
    if (Shell_NotifyIconW(NIM_ADD, &tray)) trayReady = true;
    else trayReady = Shell_NotifyIconW(NIM_MODIFY, &tray) != FALSE;
}

static bool fullScreen(HMONITOR monitor, RECT monitorRect);
static void rounded(HWND window);
static LRESULT surfaceAccessible(HWND,WPARAM);
#include "adhan.h"
#include "reminder.h"
#include "updater.h"
#include "adhan-download.h"

static void prayerEvent(int prayer, int64_t at, int64_t previous, int64_t now, int64_t &wake,
    int64_t &record) {
    if (!at || prayer == 1 || (!settings.notify && !settings.adhan)) return;
    if (at > now) wake = std::min(wake,at);
    if ((!previous && !(reminder.early && reminder.at==at)) || at<=previous || at>now ||
        now-at>=60 || std::find(std::begin(announced),std::end(announced),at)!=std::end(announced)) return;
    record=at;
    notifyPrayer(prayer,at,now);
}

static void tick() {
    KillTimer(host, timeTimer);
    FILETIME clock;
    GetSystemTimePreciseAsFileTime(&clock);
    const int64_t now = demoClock?previewClock():seconds(clock), day = civilDay(now);
    if (day != scheduleDay) {
        scheduleDay = day;
        for (int i = 0; i < 3; ++i) {
            int64_t values[6]{};
            calculate(settings, day + (i - 1) * secondsPerDay, values);
            std::copy_n(values, 6, timetable + i * 6);
        }
    }
    const auto interval=prayerInterval(now,timetable,ARRAYSIZE(timetable));
    previousIndex=interval.previous;
    nextIndex=interval.next;
    const auto lastTime=previousIndex>=0?timetable[previousIndex]:0;
    const auto midpoint=lastTime&&nextIndex>=0?prayerMidpoint(lastTime,timetable[nextIndex]):0;
    const int elapsedIndex=midpoint&&now<midpoint?previousIndex:-1;
    shownDay = nextIndex >= 0 ? day + (nextIndex / 6 - 1) * secondsPerDay : day;
    auto title = nextIndex >= 0 ? names[settings.arabic][nextIndex % 6] :
        settings.valid() ? tr(L"Times unavailable", L"الأوقات غير متاحة") : tr(L"Set place", L"إعداد الموقع");
    const int64_t remaining = nextIndex >= 0 ? timetable[nextIndex] - now : 0;
    const auto time = remaining ? timeText(timetable[nextIndex]) : std::wstring{};
    const int entered=lastTime&&now-lastTime<60?previousIndex:-1;
    std::wstring left;
    if(settings.countdown) {
        if(entered>=0)left=tr(L"Now",L"الآن");
        else if(elapsedIndex>=0)left=shortCountdown(now-lastTime,settings.seconds,true);
        else if(remaining)left=shortCountdown(remaining,settings.seconds);
    }
    const int widgetPrayer=entered>=0?entered:settings.countdown?elapsedIndex:-1;
    const std::wstring name=widgetPrayer>=0?names[settings.arabic][widgetPrayer%6]:title;
    const auto widgetAt=widgetPrayer>=0?timeText(timetable[widgetPrayer]):time;
    const bool urgent=entered>=0||(remaining>0&&remaining<=900);
    const bool repaint=widgetName!=name||widgetTime!=widgetAt||countdown!=left||widgetUrgent!=urgent||widgetSample/60!=now/60;
    summaryName=title;summaryTime=time;
    if(repaint) {
        widgetName=name;widgetTime=widgetAt;countdown=left;widgetUrgent=urgent;widgetSample=now;
        const auto tip = latinDigits(widgetName + L"  " + widgetTime + (countdown.empty() ? L"" : L"  ·  " + countdown));
        SetWindowTextW(widget, tip.c_str());
        wcsncpy_s(tray.szTip, tip.c_str(), _TRUNCATE);
        if (trayReady) Shell_NotifyIconW(NIM_MODIFY, &tray);
        InvalidateRect(widget, nullptr, FALSE);
    }
    if (panel && IsWindowVisible(panel)) {
        const auto key = std::to_wstring(shownDay) + L"/" + std::to_wstring(nextIndex) + L"/" + std::to_wstring(now/60) + L"/" + std::to_wstring(previousIndex);
        if (key != panelKey) {
            panelKey = key;
            InvalidateRect(panel, nullptr, FALSE);
        }
    }
    int64_t wake = remaining && settings.seconds ? now + 1 : now + 60 - now % 60;
    if(elapsedIndex>=0)wake=std::min(wake,midpoint);
    int early=-1;
    for (int i = 0; i < ARRAYSIZE(timetable); ++i) {
        prayerEvent(i % 6, timetable[i], sampled, now, wake, announced[i]);
        if(i%6!=1 && timetable[i]>now && (early<0 || timetable[i]<timetable[early]))early=i;
    }
    if(!demo || persistentEarlyTest) {
        if(early>=0)syncEarly(early%6,timetable[early],day+(early/6-1)*secondsPerDay,now,wake);
        else syncEarly(0,0,day,now,wake);
    }
    sampled = now;
    ULARGE_INTEGER precise;
    precise.LowPart = clock.dwLowDateTime;
    precise.HighPart = clock.dwHighDateTime;
    const DWORD fractionMs = DWORD((precise.QuadPart / 10000) % 1000);
    SetTimer(host, timeTimer, UINT(1000 * (wake - now) - fractionMs), nullptr);
}

static void blockRect(std::vector<RECT> &blocked, RECT item, RECT bar) {
    RECT overlap;
    if (IntersectRect(&overlap, &item, &bar)) blocked.push_back(overlap);
}

static bool fullScreen(HMONITOR monitor, RECT monitorRect) {
    const HWND foreground = GetForegroundWindow();
    if (!foreground || foreground == panel || foreground == form ||
        !IsWindowVisible(foreground) || IsIconic(foreground) ||
        (IsZoomed(foreground)&&(GetWindowLongPtrW(foreground,GWL_STYLE)&WS_CAPTION)) ||
        (GetWindowLongPtrW(foreground,GWL_EXSTYLE)&(WS_EX_TOOLWINDOW|WS_EX_NOACTIVATE)) ||
        MonitorFromWindow(foreground, MONITOR_DEFAULTTONULL) != monitor) return false;
    DWORD cloaked=0;
    if(SUCCEEDED(DwmGetWindowAttribute(foreground,DWMWA_CLOAKED,&cloaked,sizeof(cloaked)))&&cloaked)return false;
    DWORD application=0,explorer=0;
    GetWindowThreadProcessId(foreground,&application);
    GetWindowThreadProcessId(FindWindowW(L"Shell_TrayWnd",nullptr),&explorer);
    if(application==explorer)return false;
    wchar_t type[80]{};
    GetClassNameW(foreground, type, ARRAYSIZE(type));
    if (!wcscmp(type, L"Shell_TrayWnd") || !wcscmp(type, L"Progman") || !wcscmp(type, L"WorkerW")) return false;
    RECT r;
    if (FAILED(DwmGetWindowAttribute(foreground, DWMWA_EXTENDED_FRAME_BOUNDS, &r, sizeof(r))) &&
        !GetWindowRect(foreground, &r)) return false;
    return r.left <= monitorRect.left && r.top <= monitorRect.top &&
        r.right >= monitorRect.right && r.bottom >= monitorRect.bottom;
}

enum class TaskButtons { Unavailable, Empty, Ready };
static TaskButtons buttonBounds(HWND shell, RECT bar, std::vector<RECT> &blocked) {
    if (!automation) return TaskButtons::Unavailable;
    IUIAutomationElement *root = nullptr;
    IUIAutomationCondition *condition = nullptr;
    IUIAutomationCacheRequest *cache = nullptr;
    IUIAutomationElementArray *buttons = nullptr;
    VARIANT kind{};
    kind.vt = VT_I4;
    kind.lVal = UIA_ButtonControlTypeId;
    bool haveTask = false, haveBounds = false;
    if (SUCCEEDED(automation->ElementFromHandle(shell, &root)) &&
        SUCCEEDED(automation->CreatePropertyCondition(UIA_ControlTypePropertyId, kind, &condition)) &&
        SUCCEEDED(automation->CreateCacheRequest(&cache))) {
        cache->AddProperty(UIA_BoundingRectanglePropertyId);
        cache->AddProperty(UIA_IsOffscreenPropertyId);
        cache->AddProperty(UIA_ClassNamePropertyId);
        cache->put_AutomationElementMode(AutomationElementMode_None);
        if (SUCCEEDED(root->FindAllBuildCache(TreeScope_Descendants, condition, cache, &buttons))) {
            int length = 0;
            buttons->get_Length(&length);
            for (int i = 0; i < length; ++i) {
                IUIAutomationElement *button;
                if (FAILED(buttons->GetElement(i, &button))) continue;
                RECT r{};
                BOOL offscreen = TRUE;
                if (SUCCEEDED(button->get_CachedIsOffscreen(&offscreen)) && !offscreen &&
                    SUCCEEDED(button->get_CachedBoundingRectangle(&r))) {
                    const auto count=blocked.size();
                    blockRect(blocked, r, bar);
                    haveBounds|=blocked.size()!=count;
                    BSTR type = nullptr;
                    if (SUCCEEDED(button->get_CachedClassName(&type)) && type) {
                        if (wcsstr(type, L"TaskListButton")) haveTask = true;
                        SysFreeString(type);
                    }
                }
                button->Release();
            }
            buttons->Release();
        }
        cache->Release();
    }
    if (condition) condition->Release();
    if (root) root->Release();
    return haveTask?TaskButtons::Ready:haveBounds?TaskButtons::Empty:TaskButtons::Unavailable;
}

static constexpr float taskbarTitleSize=12.5f,taskbarDetailSize=12.f,taskbarCurveWidth=26;
static std::wstring widgetLine(const std::wstring &name,const std::wstring &time) {
    return name+L" \u2009\u200e"+time+L"\u200e";
}
static float taskbarTextWidth(const std::wstring &text,float size) {
    auto line=Surface::layout(text,400,32,size,settings.arabic);
    DWRITE_TEXT_METRICS metrics{};
    return line&&SUCCEEDED(line->GetMetrics(&metrics))?metrics.width:0.f;
}
static int widgetWidthDip() {
    static int width=0, switches=-1;
    static int64_t times[18]{},day=0;
    const int flags=settings.arabic|(settings.countdown<<1)|(settings.seconds<<2)|(settings.compact<<3)|(settings.valid()<<4);
    if(width&&flags==switches&&day==scheduleDay&&std::equal(times,times+18,timetable))return width;
    const bool created=!writingFactory;
    if(!initDrawing())return 126;
    switches=flags;day=scheduleDay;
    std::copy_n(timetable,18,times);
    float content=0;
    int64_t largest=0,previous=0;
    for(int i=0;i<18;++i)if(times[i]&&i%6!=1) {
        content=std::max(content,taskbarTextWidth(widgetLine(names[settings.arabic][i%6],timeText(times[i])),taskbarTitleSize));
        if(previous&&i>=6&&i<13)largest=std::max(largest,times[i]-previous);
        previous=times[i];
    }
    const float padding=settings.compact?5.f:7.f;
    if(content>0) {
        if(settings.countdown) {
            const int64_t minute=std::max<int64_t>(1,(largest+59)/60);
            const int64_t start=std::max<int64_t>(1,(minute/60-1)*60);
            for(int64_t value=start;value<=minute;++value) {
                content=std::max(content,taskbarTextWidth(shortCountdown(value*60+(settings.seconds?59:0),settings.seconds),taskbarDetailSize));
                content=std::max(content,taskbarTextWidth(shortCountdown(value*60+(settings.seconds?59:0),settings.seconds,true),taskbarDetailSize));
            }
        }
        content+=taskbarCurveWidth+6;
    }
    content=std::max(content,taskbarTextWidth(settings.valid()?tr(L"Times unavailable",L"الأوقات غير متاحة"):
        tr(L"Set place",L"إعداد الموقع"),taskbarTitleSize));
    width=int(std::ceil(content+2*padding));
    if(created)releaseDrawing();
    return width;
}

static void queueLayout(UINT delay) {
    const auto due=GetTickCount64()+delay;
    if((!layoutDue||due<layoutDue)&&SetTimer(host,layoutTimer,delay,nullptr))layoutDue=due;
}

static bool taskbarAboveWidget(HWND shell) {
    for(HWND higher=GetWindow(widget,GW_HWNDPREV);higher;higher=GetWindow(higher,GW_HWNDPREV))
        if(higher==shell)return true;
    return false;
}

static void repairWidgetOrder(HWND shell) {
    if(!shell || !IsWindowVisible(shell) || !IsWindowVisible(widget) || !taskbarAboveWidget(shell))return;
    RECT bar{};
    MONITORINFO monitor{sizeof(monitor)};
    const auto screen=MonitorFromWindow(shell,MONITOR_DEFAULTTONULL);
    if(!GetWindowRect(shell,&bar) || !EqualRect(&lastTaskbarRect,&bar) ||
        !screen || !GetMonitorInfoW(screen,&monitor) || fullScreen(screen,monitor.rcMonitor))return;
    // Move only just ahead of the taskbar, below any flyout already above it.
    const auto above=GetWindow(shell,GW_HWNDPREV);
    const auto anchor=above&&(GetWindowLongPtrW(above,GWL_EXSTYLE)&WS_EX_TOPMOST)?above:HWND_TOPMOST;
    SetWindowPos(widget,anchor,0,0,0,0,SWP_NOMOVE|SWP_NOSIZE|SWP_NOACTIVATE|SWP_NOOWNERZORDER);
}

static void retryLayout(HWND shell,const RECT &bar) {
    constexpr UINT delays[]={100,200,350,750,1500,3000,5000};
    const unsigned count=layoutFailures;
    layoutFailures=std::min<unsigned>(layoutFailures+1,ARRAYSIZE(delays)-1);
    if(count<3 && shell && shell==lastTaskbar && IsWindowVisible(shell) && EqualRect(&bar,&lastTaskbarRect))
        repairWidgetOrder(shell);
    else ShowWindow(widget,SW_HIDE);
    queueLayout(delays[count]);
}

static void layout() {
    if(previewFailureUntil&&GetTickCount64()>=previewFailureUntil){previewLayoutFailure=0;previewFailureUntil=0;}
    if (reminder.at) updateReminder(reminderNow());
    HWND shell = FindWindowW(L"Shell_TrayWnd", nullptr);
    RECT bar{}, trayBounds{};
    MONITORINFO monitor{sizeof(monitor)};
    const auto screen = shell ? MonitorFromWindow(shell, MONITOR_DEFAULTTONEAREST) : nullptr;
    const HWND notificationArea = shell ? FindWindowExW(shell, nullptr, L"TrayNotifyWnd", nullptr) : nullptr;
    if(!widgetEnabled) {
        KillTimer(host,layoutTimer);layoutDue=0;
        ShowWindow(widget,SW_HIDE);return;
    }
    if (!shell || !screen || !GetMonitorInfoW(screen, &monitor) ||
        !GetWindowRect(shell, &bar) || !IsWindowVisible(shell) || !notificationArea ||
        !GetWindowRect(notificationArea, &trayBounds) || bar.top < monitor.rcMonitor.top ||
        bar.bottom > monitor.rcMonitor.bottom) {
        retryLayout(shell,bar);
        if(panel&&!IsWindowVisible(widget))ShowWindow(panel,SW_HIDE);
        return;
    }
    if(fullScreen(screen,monitor.rcMonitor) || (demo&&previewLayoutFailure==3)) {
        ShowWindow(widget, SW_HIDE);
        if (panel) ShowWindow(panel, SW_HIDE);
        if(!fullscreenRetry){fullscreenRetry=true;queueLayout(300);}
        else if(previewFailureUntil)queueLayout(100);
        return;
    }
    fullscreenRetry=false;
    const auto newDpi = previewDpi ? previewDpi : GetDpiForWindow(shell);
    if (newDpi && newDpi != dpi) {
        dpi = newDpi;

        InvalidateRect(widget, nullptr, FALSE);
        if (panel) InvalidateRect(panel, nullptr, FALSE);
    }
    std::vector<RECT> blocked;
    const auto buttons=demo&&previewLayoutFailure==1?TaskButtons::Unavailable:buttonBounds(shell,bar,blocked);
    if(buttons==TaskButtons::Unavailable ||
        (buttons==TaskButtons::Empty && !(emptyTaskbar&&lastTaskbar==shell) && layoutFailures<3)) {
        retryLayout(shell,bar);
        return;
    }
    blockRect(blocked, trayBounds, bar);
    DWORD explorer = 0;
    GetWindowThreadProcessId(shell, &explorer);
    RECT neighbour{};
    for (HWND child = GetWindow(shell, GW_CHILD); child; child = GetWindow(child, GW_HWNDNEXT)) {
        DWORD owner = 0;
        RECT r{};
        GetWindowThreadProcessId(child, &owner);
        if (owner != explorer && IsWindowVisible(child) && GetWindowRect(child, &r)) {
            blockRect(blocked, r, bar);
            if (r.right - r.left >= scale(45) && r.right - r.left <= scale(300)) neighbour = r;
        }
    }
    const int width = scale(widgetWidthDip());
    const int margin = scale(5);
    const int height = std::min<int>(bar.bottom - bar.top - 2 * margin, scale(settings.compact ? 33 : 38));
    int x = -1;
    const auto fits = [&](int left) {
        if (left < bar.left + margin || left + width > bar.right - margin) return false;
        for (auto r : blocked)
            if (left < r.right + margin && left + width > r.left - margin) return false;
        return true;
    };
    if (neighbour.right && fits(neighbour.right + margin)) x = neighbour.right + margin;
    else if (neighbour.left && fits(neighbour.left - width - margin)) x = neighbour.left - width - margin;
    else {
        int candidate = trayBounds.left - width - margin;
        while (candidate >= bar.left + margin) {
            int left = candidate;
            for (auto r : blocked)
                if (candidate < r.right + margin && candidate + width > r.left - margin)
                    left = std::min<int>(left, r.left - width - margin);
            if (left == candidate) { if (fits(candidate)) x = candidate; break; }
            candidate = left;
        }
    }
    if (x == -1 || height < scale(26) || (demo&&previewLayoutFailure==2)) {
        retryLayout(shell,bar);
        return;
    }
    const int y = bar.top + (bar.bottom - bar.top - height) / 2;
    const RECT desired{x, y, x + width, y + height};
    if(const auto desktop=GetDC(nullptr)){
        // Sample the gap beside the item at its baseline height.
        const auto pixel=GetPixel(desktop,x+width+std::max(1,margin/2),y+height/2);
        ReleaseDC(nullptr,desktop);
        if(pixel!=barSample){barSample=pixel;InvalidateRect(widget,nullptr,FALSE);}
    }
    lastTaskbar=shell;lastTaskbarRect=bar;layoutFailures=0;
    emptyTaskbar=buttons==TaskButtons::Empty;
    KillTimer(host,layoutTimer);layoutDue=0;
    if (!EqualRect(&widgetRect, &desired) || !IsWindowVisible(widget)) {
        widgetRect = desired;
        SetWindowPos(widget,nullptr,x,y,width,height,SWP_NOZORDER|SWP_NOACTIVATE|SWP_SHOWWINDOW);
    }
    repairWidgetOrder(shell);
}

#include "sky-panel.h"

static bool widgetHot=false;
static ULONGLONG widgetHoverAt;
static float widgetHoverFrom;
static float widgetHoverAmount() {
    const float end=widgetHot?1.f:0.f;
    const float progress=std::min(1.f,float(GetTickCount64()-widgetHoverAt)/(widgetHot?100.f:150.f));
    return widgetHoverFrom+(end-widgetHoverFrom)*progress;
}
static void drawTaskbarSun(Surface &s,float left,float top,Ink plate,bool darkPlate) {
    static PanelSky miniature;
    prepareSky(miniature,scheduleDay);
    if(!miniature.ready)return;
    const float units=96.f/dpi;
    const float horizon=(std::floor((top+11)/units)+.5f)*units;
    const auto point=[&](float t){
        float x=t*taskbarCurveWidth;
        const float rise=miniature.dots[1],set=miniature.dots[4];
        if(rise>0&&set>rise&&set<1) {
            constexpr float dusk=4.5f;
            if(t<rise)x=dusk*t/rise;
            else if(t<=set)x=dusk+(taskbarCurveWidth-2*dusk)*(t-rise)/(set-rise);
            else x=taskbarCurveWidth-dusk+dusk*(t-set)/(1-set);
        }
        const float altitude=skyElevation(t,miniature);
        const float y=altitude>=0?-10.5f*altitude/(altitude+18):3.3f*std::tanh(-altitude/18);
        return D2D1::Point2F(left+(settings.arabic?taskbarCurveWidth-x:x),horizon+y);
    };
    const float stroke=units;
    s.stroke(left,horizon,left+taskbarCurveWidth,horizon,
        color(darkPlate?0xE7EFFB:0x243449,.29f),stroke);
    auto last=point(0);
    for(int i=1;i<=18;++i) {
        const auto next=point(float(i)/18);
        const float alpha=(last.y+next.y)*.5f>horizon?.24f:.77f;
        s.stroke(last.x,last.y,next.x,next.y,color(darkPlate?0xE7EFFB:0x243449,alpha),stroke);
        last=next;
    }
    const float fraction=skyFraction(widgetSample,miniature);
    const auto orb=point(fraction);
    if(skyElevation(fraction,miniature)<0) {
        s.dot(orb.x,orb.y,2.55f,color(darkPlate?0xE9F1FF:0x27375B));
        s.dot(orb.x+(settings.arabic?-1.15f:1.15f),orb.y-1.05f,2.1f,plate);
    } else {
        const auto sun=color(darkPlate?0xFFC36E:0x9B530E);
        s.dot(orb.x,orb.y,4,color(0xF8B457,.16f));
        s.dot(orb.x,orb.y,3.05f,color(0xF8B457,.27f));
        s.dot(orb.x,orb.y,2.25f,sun);
    }
}
static void drawWidget(HWND window,HDC target,bool isPanel) {
    if(isPanel){drawSkyPanel(window,target);return;}
    RECT r{};GetClientRect(window,&r);
    {
        Surface s(target,r,float(dpi)/96);
        if(!s.active)return;
        const float w=r.right*96.f/dpi,h=r.bottom*96.f/dpi;
        Ink material=dark?color(0x202020):color(0xF3F3F3);
        if(barSample!=CLR_INVALID) {
            const Ink sampled=color(unsigned(GetRValue(barSample))<<16|unsigned(GetGValue(barSample))<<8|GetBValue(barSample));
            const float light=.2126f*sampled.r+.7152f*sampled.g+.0722f*sampled.b;
            if(!demo||(light<.5f)==dark)material=sampled;
        }
        const auto linear=[](float value){
            return value<=.04045f?value/12.92f:std::pow((value+.055f)/1.055f,2.4f);
        };
        const auto luminance=[&](Ink c){return .2126f*linear(c.r)+.7152f*linear(c.g)+.0722f*linear(c.b);};
        const bool darkPlate=luminance(material)<.179f;
        s.dc->Clear(material);
        const float hover=widgetHoverAmount();
        const bool open=panel&&IsWindowVisible(panel);
        float blend=widgetDown?.20f:open?.13f:hover*.11f;
        auto tint=darkPlate?0xFFFFFF:0x000000;
        if(settings.flash && earlyAccent && !(earlyState & EarlyAcknowledged)) {
            tint=darkPlate?0xD78A29:0xD98F2A;
            blend+=pulseStart?.14f+.24f*(.5f+.5f*std::cos(float(GetTickCount64()-pulseStart)*.005235988f)):.20f;
        }
        const auto overlay=color(tint,blend);
        if(blend>0)s.fill(box(1,1,w-2,h-2),overlay,7);
        const auto plate=mixInk(material,overlay,blend);
        const float background=luminance(plate);
        const auto readable=[&](Ink c){
            const float light=luminance(c);
            return (std::max(light,background)+.05f)/(std::min(light,background)+.05f);
        };
        const auto ink=color(background<.179f?0xFFFFFF:0x000000);
        const auto soft=mixInk(ink,plate,.25f);
        const auto subdued=readable(soft)>=4.5f?soft:ink;
        const auto timeAccent=color(background<.179f?0xFFD38A:0x703C04);
        const bool rtl=settings.arabic;
        if(widgetTime.empty())s.text(widgetName,box(4,0,w-8,h),taskbarTitleSize,ink,rtl,false,false,false,true);
        else {
            const bool second=!countdown.empty();
            const auto lead=widgetLine(widgetName,widgetTime);
            const float textWidth=std::max(taskbarTextWidth(lead,taskbarTitleSize),
                second?taskbarTextWidth(countdown,taskbarDetailSize):0.f);
            const float left=std::max(2.f,(w-textWidth-taskbarCurveWidth-6)/2);
            const float textLeft=rtl?left:left+taskbarCurveWidth+6;
            s.text(lead,box(textLeft,second?1:0,textWidth+1,second?h*.52f:h),taskbarTitleSize,
                !second && earlyAccent && readable(timeAccent)>=4.5f?timeAccent:ink,rtl);
            if(second)s.text(countdown,box(textLeft,h*.49f,textWidth+1,h*.51f),taskbarDetailSize,
                (widgetUrgent||earlyAccent)&&readable(timeAccent)>=4.5f?timeAccent:subdued,rtl);
            drawTaskbarSun(s,rtl?left+textWidth+6:left,(h-18)*.5f,plate,darkPlate);
        }
    }
    if(!form&&(!card||!IsWindowVisible(card))&&(!panel||!IsWindowVisible(panel)))releaseDrawing();
}


static void rounded(HWND window) {
    const DWORD preference = DWMWCP_ROUND;
    DwmSetWindowAttribute(window, DWMWA_WINDOW_CORNER_PREFERENCE, &preference, sizeof(preference));
}

static void showPanel() {
    if (panel && IsWindowVisible(panel)) { ShowWindow(panel, SW_HIDE); return; }
    if (!panel) {
        panel = CreateWindowExW(WS_EX_TOOLWINDOW | WS_EX_TOPMOST, panelClass, tr(L"Prayer times", L"أوقات الصلاة"),
            WS_POPUP | WS_BORDER, 0, 0, 0, 0, nullptr, nullptr, instance, nullptr);
        rounded(panel);
    }
    RECT anchor = widgetRect;
    if (!IsWindowVisible(widget)) {
        NOTIFYICONIDENTIFIER id{sizeof(id), host, tray.uID};
        if (FAILED(Shell_NotifyIconGetRect(&id, &anchor))) {
            POINT point;
            GetCursorPos(&point);
            anchor = {point.x, point.y, point.x, point.y};
        }
    }
    MONITORINFO monitor{sizeof(monitor)};
    GetMonitorInfoW(MonitorFromRect(&anchor, MONITOR_DEFAULTTONEAREST), &monitor);
    const int nominalWidth = scale(panelWidth), nominalHeight = scale(previewNoVerse?590:panelHeight);
    panelShrink = std::min({popupZoom(settings.popupSize), float(monitor.rcWork.right - monitor.rcWork.left - 2) / nominalWidth,
        float(monitor.rcWork.bottom - monitor.rcWork.top - 2) / nominalHeight});
    const int width = int(nominalWidth * panelShrink) + 2, height = int(nominalHeight * panelShrink) + 2;
    int x = int(anchor.left + (anchor.right - anchor.left - width) / 2);
    x = std::max<int>(monitor.rcWork.left, std::min<int>(x, monitor.rcWork.right - width));
    int y = int(anchor.top) - height - scale(4);
    if (y < monitor.rcWork.top) y = std::min<int>(anchor.bottom + scale(4), monitor.rcWork.bottom - height);
    y = std::max<int>(y, monitor.rcWork.top);
    SetWindowPos(panel, HWND_TOPMOST, x, y, width, height, SWP_SHOWWINDOW);
    SetForegroundWindow(panel);
    SetFocus(panel);openPanelMotion();
    InvalidateRect(widget,nullptr,FALSE);
    InvalidateRect(panel, nullptr, FALSE);
}

#include "preferences.h"
#include "accessible-surface.h"

static void trayMenu() {
    POINT mouse;
    GetCursorPos(&mouse);
    HMENU menu = CreatePopupMenu();
    AppendMenuW(menu, MF_STRING, toggleCmd,
        widgetEnabled ? tr(L"Hide widget", L"إخفاء الأداة") : tr(L"Show widget", L"إظهار الأداة"));
    AppendMenuW(menu, MF_STRING | (demo ? MF_GRAYED : 0), settingsCmd, tr(L"Settings", L"الإعدادات"));
    AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(menu, MF_STRING, quitCmd, tr(L"Quit", L"خروج"));
    SetForegroundWindow(host);
    const auto selected = TrackPopupMenu(menu, TPM_RETURNCMD | TPM_RIGHTBUTTON | (settings.arabic ? TPM_LAYOUTRTL : 0),
        mouse.x, mouse.y, 0, host, nullptr);
    DestroyMenu(menu);
    PostMessageW(host, WM_NULL, 0, 0);
    if (selected) SendMessageW(host, WM_COMMAND, selected, 0);
}

static void CALLBACK shellEvent(HWINEVENTHOOK hook, DWORD event, HWND window, LONG object, LONG, DWORD, DWORD) {
    if (!window || !host) return;
    if(hook==reorderHook) {
        if((object==OBJID_WINDOW||object==OBJID_CLIENT) && (window==lastTaskbar||window==GetDesktopWindow()))
            repairWidgetOrder(lastTaskbar);
        return;
    }
    if (hook == foregroundLocationHook) {
        if (object != OBJID_WINDOW || window != GetForegroundWindow()) return;
    } else if (hook != foregroundHook) {
        const auto shell = FindWindowW(L"Shell_TrayWnd", nullptr);
        if (!shell || (window != shell && !IsChild(shell, window))) return;
        if (object != OBJID_WINDOW && object != OBJID_CLIENT) return;
    }
    repairWidgetOrder(lastTaskbar);
    queueLayout(event==EVENT_SYSTEM_FOREGROUND?40:100);
}

static void watchShell() {
    if (shellHook) UnhookWinEvent(shellHook);
    DWORD explorer = 0;
    GetWindowThreadProcessId(FindWindowW(L"Shell_TrayWnd", nullptr), &explorer);
    if (!explorer) { shellHook = nullptr; return; }
    shellHook = SetWinEventHook(EVENT_OBJECT_SHOW, EVENT_OBJECT_LOCATIONCHANGE, nullptr, shellEvent,
        explorer, 0, WINEVENT_OUTOFCONTEXT | WINEVENT_SKIPOWNPROCESS);
}

static LRESULT CALLBACK procedure(HWND window, UINT message, WPARAM w, LPARAM l) {
    if(message==WM_GETOBJECT && LONG(l)==OBJID_CLIENT && (window==form||window==panel||window==widget))
        return surfaceAccessible(window,w);
    if (message == WM_QUERYENDSESSION) return TRUE;
    if (message == WM_ENDSESSION) {
        if (w && host) DestroyWindow(host);
        return 0;
    }
    if (window == widget || window == panel) {
        switch (message) {
            case WM_MOUSEMOVE: case WM_MOUSELEAVE: {
                if(message==WM_MOUSEMOVE) {
                    if(!demo||w!=0x10000){TRACKMOUSEEVENT tracking{sizeof(tracking),TME_LEAVE,window,0};TrackMouseEvent(&tracking);}
                    SetCursor(LoadCursorW(nullptr,window==widget||panelActionAt(l)?IDC_HAND:IDC_ARROW));
                }
                if(window==panel) {
                    if(message==WM_MOUSELEAVE)panelLeave();
                    else {
                        renewPanelSelection();
                        const int hit=panelHit(l);
                        if(hit>=0)SetCursor(LoadCursorW(nullptr,IDC_HAND));
                        if(hit!=panelHover||panelKeyboard>=0){hoverPanel(hit);panelMotion();}
                    }
                }
                const bool hot=message==WM_MOUSEMOVE&&(window==widget||panelActionAt(l));
                if(window==widget&&hot!=widgetHot) {
                    widgetHoverFrom=widgetHoverAmount();widgetHot=hot;widgetHoverAt=GetTickCount64();
                } else if(window==panel&&hot!=panelHot) {
                    panelHoverFrom=panelHoverAmount();panelHot=hot;panelHoverAt=GetTickCount64();
                } else return 0;
                if(animateUI()) SetTimer(window,8,15,nullptr);
                else {widgetHoverAt=panelHoverAt=0;InvalidateRect(window,nullptr,FALSE);}
                return 0;
            }
            case WM_LBUTTONDOWN:
                if(window==widget){widgetDown=true;SetCapture(widget);InvalidateRect(widget,nullptr,FALSE);}
                if(window==panel && panelGearFocus){panelGearFocus=false;InvalidateRect(window,nullptr,FALSE);}
                if(window==panel&&panelActionAt(l)){
                    panelDown=true;SetCapture(window);InvalidateRect(window,nullptr,FALSE);
                }
                return 0;
            case WM_TIMER:
                if(window==widget && w==pulseTimer) {
                    if(GetTickCount64()-pulseStart>=12000) stopPulse();
                    else InvalidateRect(widget,nullptr,FALSE);
                    return 0;
                }
                if(window==panel&&w==9){
                    InvalidateRect(panel,nullptr,FALSE);
                    if(ease(panelEnter,500)==1&&ease(panelChanged,510)==1&&ease(dotChanged,155)==1)KillTimer(panel,9);
                    return 0;
                }
                if(window==panel&&w==10){
                    KillTimer(panel,10);
                    const auto now=GetTickCount64();
                    if(now<panelIdle)SetTimer(panel,10,UINT(panelIdle-now),nullptr);
                    else {selectPanel(-1);hoverPanel(-1);panelMotion();}
                    return 0;
                }
                if(w==8) {
                    InvalidateRect(window,nullptr,FALSE);
                    if(GetTickCount64()-(window==panel?panelHoverAt:widgetHoverAt)>=150)KillTimer(window,8);
                    return 0;
                }
                break;
            case WM_ERASEBKGND: return 1;
            case WM_PAINT: {
                PAINTSTRUCT ps;
                drawWidget(window, BeginPaint(window, &ps), window == panel);
                EndPaint(window, &ps);
                return 0;
            }
            case WM_PRINTCLIENT: drawWidget(window, (HDC)w, window == panel); return 0;
            case WM_MOUSEACTIVATE: if (window == widget) return MA_NOACTIVATE; break;
            case WM_CAPTURECHANGED:
                if(window==widget){widgetDown=false;InvalidateRect(widget,nullptr,FALSE);}
                if(window==panel){panelDown=false;InvalidateRect(window,nullptr,FALSE);}
                return 0;
            case WM_LBUTTONUP: {
                const bool activate=panelDown&&panelActionAt(l);
                if(window==panel&&panelDown){
                    panelDown=false;ReleaseCapture();InvalidateRect(window,nullptr,FALSE);
                }
                if (window == widget) {
                    if(prayerAudio())stopSound();
                    if(earlyAccent)stopPulse(true);
                    if(widgetDown){widgetDown=false;ReleaseCapture();}
                    InvalidateRect(widget,nullptr,FALSE);
                    if (!settings.valid() && !demo) showSettings();
                    else showPanel();
                } else if (activate) showSettings();
                else if(!panelActionAt(l)){const auto hit=panelHit(l);selectPanel(hit==panelPick?-1:hit);panelMotion();}
                return 0;
            }
            case WM_RBUTTONUP: if (window == widget) trayMenu(); return 0;
            case WM_ACTIVATE: if (window == panel && LOWORD(w) == WA_INACTIVE) ShowWindow(panel, SW_HIDE); break;
            case WM_CLOSE:
                if (window == panel) ShowWindow(panel, SW_HIDE);
                else if (host) DestroyWindow(host);
                return 0;
            case WM_DESTROY:
                if (window == widget && host) DestroyWindow(host);
                return 0;
            case WM_SHOWWINDOW:
                if(window==panel&&!w){KillTimer(panel,8);KillTimer(panel,9);KillTimer(panel,10);InvalidateRect(widget,nullptr,FALSE);}
                break;
            case WM_KILLFOCUS:
                if(window==panel && panelGearFocus)InvalidateRect(panel,nullptr,FALSE);
                break;
            case WM_APP+22:
                if(window==panel&&w<6){selectPanel(panelPick==int(w)?-1:int(w));panelMotion();}
                return 0;
            case WM_KEYDOWN:
                if(window==panel) {
                    if(w==VK_ESCAPE){
                        if(panelGearFocus){panelGearFocus=false;panelMotion();}
                        else if(panelPick>=0){selectPanel(-1);hoverPanel(-1);panelMotion();}
                        else ShowWindow(panel,SW_HIDE);
                        return 0;
                    }
                    if(w==VK_TAB){
                        panelGearFocus=!panelGearFocus;
                        hoverPanel(-1);
                        if(panelGearFocus)NotifyWinEvent(EVENT_OBJECT_FOCUS,panel,OBJID_CLIENT,1);
                        panelMotion();
                        return 0;
                    }
                    if(panelGearFocus && (w==VK_RETURN||w==VK_SPACE)){showSettings();return 0;}
                    if(w==VK_RETURN){
                        const int id=panelKeyboard>=0?panelKeyboard:nextIndex>=0?nextIndex%6:0;
                        selectPanel(panelPick==id?-1:id);panelMotion();return 0;
                    }
                    if(w==VK_UP||w==VK_DOWN||w==VK_LEFT||w==VK_RIGHT) {
                        panelGearFocus=false;
                        const int delta=(w==VK_UP||(w==VK_LEFT&&!settings.arabic)||(w==VK_RIGHT&&settings.arabic))?-1:1;
                        const int base=panelKeyboard>=0?panelKeyboard:panelPick>=0?panelPick:nextIndex>=0?nextIndex%6:0;
                        hoverPanel((base+delta+6)%6,true);panelMotion();return 0;
                    }
                }
                break;
        }
    } else if (window == form) {
        LRESULT result;
        if (prefMessage(message,w,l,result)) return result;
    } else if (window == host) {
        if (message == taskbarCreated) {
            trayReady = false;
            addTray();
            watchShell();
            lastTaskbar=nullptr;
            queueLayout(120);
            return 0;
        }
        switch (message) {
            case updateMessage: {
                std::unique_ptr<UpdateResult> result(reinterpret_cast<UpdateResult *>(l));
                CloseHandle(updateThread);updateThread=nullptr;
                if(result->install) {
                    if(result->ok&&audioProcess)stopSound();
                    if(result->ok&&startCandidate(*result)) {
                        CloseHandle(result->file);DestroyWindow(host);return 0;
                    }
                    discardUpdate(*result);
                    updateStatus=tr(L"Update could not start.",L"تعذّر بدء التحديث.");
                    if(demo)SetPropW(host,L"UpdateFailed",reinterpret_cast<HANDLE>(result->ok?2:1));
                } else if(result->ok&&newer(result->release.is,ownVersion())>0) {
                    offered=result->release;updateStatus.clear();
                    if(demo)SetPropW(host,L"UpdateOffered",reinterpret_cast<HANDLE>(1));
                } else if(!result->quiet)updateStatus=result->ok?tr(L"Awqat is up to date.",L"أوقات الصلاة محدّث."):
                    tr(L"Could not check GitHub.",L"تعذّر التحقق من GitHub.");
                repaintPreferences();
                if(panel)InvalidateRect(panel,nullptr,FALSE);
                return 0;
            }
            case audioEvent:
                audioResult(w,l);
                return 0;
            case audioReady:
                audioControlReady(w,reinterpret_cast<HWND>(l));
                return 0;
            case voiceEvent:
                completeVoiceRequest(reinterpret_cast<VoiceRequest *>(l));
                return 0;
            case voiceProgressEvent:
                updateVoiceProgress(size_t(w),DWORD(l));
                return 0;
            case WM_APP+31:
                if(demo&&testUpdater()&&reminderTest) {
                    if(w==0) {settings.adhan=true;settings.voice.clear();settings.adhanVolume=1;}
                    else if(w==1) {
                        wchar_t path[32768]{};
                        const auto length=GetEnvironmentVariableW(L"AWQAT_TEST_WAV",path,ARRAYSIZE(path));
                        if(length&&length<ARRAYSIZE(path)&&localAudioPath(path)) {
                            settings.voice=L"file";settings.wave=path;settings.adhan=true;
                        }
                    } else if(w==2&&l>=0&&l<=100) {
                        settings.adhanVolume=int(l);return setAudioVolume(int(l));
                    } else if(w==3)previewNoDevice=l!=0;
                    else if(w==4&&l>=0&&l<6) {
                        testNow=reminderNow();notifyPrayer(int(l),testNow,testNow);
                    }
                }
                return 0;
            case WM_APP+21:
                if(demo&&testUpdater()) {
                    if(w<2) requestUpdate(w!=0);
                    else if(w<=3 && l>0 && l<=MAXDWORD) {
                        const auto key=L"Software\\AwqatBlood\\UpdateTests\\"+std::to_wstring(l);
                        return startup(true,w==3,key.c_str());
                    }
                }
                return 0;
            case WM_APP+23:
                if(demo&&w<4) {
                    const double lat[]={36.75,51.51,-33.87,69.65},lon[]={3.04,-.13,151.21,18.96};
                    const LPCWSTR places[]={L"Algiers",L"London",L"Sydney",L"Tromsø"};
                    const LPCWSTR arabic[]={L"الجزائر",L"لندن",L"سيدني",L"ترومسو"};
                    const LPCWSTR zones[]={L"W. Central Africa Standard Time",L"GMT Standard Time",L"AUS Eastern Standard Time",L"W. Europe Standard Time"};
                    settings.lat=lat[w];settings.lon=lon[w];settings.zone=zones[w];settings.place=tr(places[w],arabic[w]);
                    settings.notify=false;settings.adhan=false;refreshZone();
                    settings.adjustments[1]=settings.adjustments[4]=(l&0x10000)?7:0;
                    SYSTEMTIME date{};date.wYear=2027;date.wMonth=(l&0xff)==6?6:1;date.wDay=21;
                    date.wHour=(l&0x20000)?WORD((l>>24)&0x1f):w==2?3:12;
                    date.wMinute=WORD((l>>8)&0x3f);
                    demoClock=seconds(date);scheduleDay=sampled=0;tick();
                    if(panel)InvalidateRect(panel,nullptr,FALSE);
                }
                return 0;
            case WM_APP + 12:
                if(demo && w<=5) { previewSky=int(w); if(panel) InvalidateRect(panel,nullptr,FALSE); }
                return 0;
            case WM_APP + 11:
                if (demo && (w == 96 || w == 120 || w == 144 || w == 192)) {
                    previewDpi = UINT(w);
                    layout();
                    if (form && previewSettings) {
                        const int page=prefPage;
                        DestroyWindow(form);
                        showSettings();
                        setPage(page);
                    }
                }
                return 0;
            case WM_APP+27:
                if(demo&&testUpdater()&&w<=3 && l>=0&&l<=2000) {
                    previewLayoutFailure=unsigned(w);
                    previewFailureUntil=l?GetTickCount64()+l:0;
                    layout();
                }
                return 0;
            case WM_APP + 10:
                if(persistentEarlyTest && w==4) {
                    demoClock=l;
                    if(previewClockStart)previewClockStart=GetTickCount64();
                    tick();return 0;
                }
                if(persistentEarlyTest && w==5 && l>=0 && l<=120) {
                    settings.ahead=int(l);scheduleDay=0;tick();return 0;
                }
                if(persistentEarlyTest && w==6) {
                    settings.zone=l?L"W. Europe Standard Time":L"GMT Standard Time";
                    refreshZone();scheduleDay=0;tick();return 0;
                }
                if(persistentEarlyTest && w==7) {
                    settings.flash=l!=0;tick();return 0;
                }
                if (reminderTest && w == 3) {
                    previewPresentation = l != 0;
                    updateReminder(reminderNow());
                }
                if (reminderTest && w <= 2) {
                    SYSTEMTIME fridayDate{};
                    fridayDate.wYear = 2027; fridayDate.wMonth = 1; fridayDate.wDay = 1; fridayDate.wHour = 12;
                    const int64_t at = seconds(fridayDate);
                    if (w == 2) { testNow += l; updateReminder(testNow); }
                    else {
                        previewHadith = l >= 10 && l < 10 + ARRAYSIZE(hadiths) ? int(l - 10) : -1;
                        const int prayer = l == 2 || previewHadith == 4 ? 2 : previewHadith == 3 ? 5 : 3;
                        testNow = at - (w == 0 ? leadMinutes(prayer, at) * 60 : 0);
                        int64_t wake = testNow + 60;
                        if(w==0)syncEarly(prayer,at,civilDay(at),testNow,wake);
                        else notifyPrayer(prayer,at,testNow);
                    }
                }
                return 0;
            case trayEvent:
                if (l == WM_RBUTTONUP || l == WM_CONTEXTMENU) trayMenu();
                else if (l == WM_LBUTTONUP || l == WM_KEYUP) {
                    if (settings.valid()) showPanel(); else showSettings();
                }
                return 0;
            case WM_COMMAND:
                switch (LOWORD(w)) {
                    case toggleCmd: widgetEnabled = !widgetEnabled; layout(); return 0;
                    case settingsCmd: showSettings(); return 0;
                    case 103: showPanel(); return 0;
                    case quitCmd: DestroyWindow(host); return 0;
                }
                break;
            case WM_TIMER:
                if (w == updateTimer) dailyCheck();
                else if (w == reminderTimer) updateReminder(reminderNow());
                else if (w == audioTimer && audioPreview && audioControl)
                    PostMessageW(audioControl,workerProgress,0,0);
                else if (w == layoutTimer) {
                    KillTimer(host, layoutTimer);
                    layoutDue=0;
                    layout();
                } else if (w == timeTimer) {
                    const auto minute=sampled/60;
                    tick();
                    if (sampled/60!=minute) layout();
                    if (!trayReady) addTray();
                }
                return 0;
            case WM_SETTINGCHANGE:
                if(!animateUI() && pulseStart)stopPulse();
                refreshZone();scheduleDay=0;tick();
                [[fallthrough]];
            case WM_DISPLAYCHANGE: case WM_DPICHANGED: case WM_THEMECHANGED:
                refreshTheme();
                refreshZone();
                queueLayout(100);
                return 0;
            case WM_TIMECHANGE: case WM_POWERBROADCAST:
                refreshZone();
                scheduleDay = 0;
                tick();
                return TRUE;
            case WM_DESTROY:
                stopSound();
                Shell_NotifyIconW(NIM_DELETE, &tray);
                host = nullptr;
                PostQuitMessage(0);
                return 0;
        }
    }
    return DefWindowProcW(window, message, w, l);
}

static HICON createIcon() {
    return static_cast<HICON>(LoadImageW(instance,MAKEINTRESOURCEW(201),IMAGE_ICON,
        GetSystemMetrics(SM_CXSMICON),GetSystemMetrics(SM_CYSMICON),0));
}
static int runWidget(LPCWSTR preview) {
    demo = preview != nullptr;
    reminderTest = demo && wcsstr(preview, L"-test");
    const auto mutexName=demo?L"Local\\AwqatBlood.Preview":L"Local\\AwqatBlood.Widget";
    const bool takeover=incomingOld!=nullptr;
    HANDLE mutex=takeover?nullptr:CreateMutexW(nullptr,FALSE,mutexName);
    if(!takeover&&(!mutex||GetLastError()==ERROR_ALREADY_EXISTS)){
        if(mutex)CloseHandle(mutex);
        return mutex?0:2;
    }
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    const HRESULT com = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    CoCreateInstance(CLSID_CUIAutomation, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&automation));
    wchar_t local[32768];
    const DWORD length = GetEnvironmentVariableW(L"LOCALAPPDATA", local, ARRAYSIZE(local));
    if (!length || length >= ARRAYSIZE(local)) { CloseHandle(mutex); return 2; }
    const auto folder = std::wstring(local) + L"\\AwqatBlood";
    if (!demo) CreateDirectoryW(folder.c_str(), nullptr);
    configPath = folder + L"\\settings.ini";
    if(reminderTest && testUpdater()) {
        wchar_t time[32]{};
        const auto length=GetEnvironmentVariableW(L"AWQAT_TEST_CLOCK",time,ARRAYSIZE(time));
        if(length && length<ARRAYSIZE(time)) {
            demoClock=_wcstoi64(time,nullptr,10);
            persistentEarlyTest=demoClock>0;
            if(persistentEarlyTest && GetEnvironmentVariableW(L"AWQAT_TEST_CLOCK_RUN",nullptr,0))
                previewClockStart=GetTickCount64();
        }
    }
    if(demo&&testUpdater()&&GetEnvironmentVariableW(L"AWQAT_TEST_PROFILE",nullptr,0))
        placementTest=true;
    if (demo) {
        settings.lat = 51.5074; settings.lon = -0.1278;
        settings.method = 1;
        settings.arabic = !wcsncmp(preview, L"ar", 2);
        settings.place = tr(L"London", L"لندن");
        settings.theme = wcsstr(preview, L"light") ? 1 : 2;
        settings.zone = L"GMT Standard Time";
        settings.notify = reminderTest;
        previewSettings = wcsstr(preview,L"-prefs") || wcsstr(preview,L"-setup");
        previewNoVerse = wcsstr(preview,L"-no-verse") != nullptr;
        settings.popupSize=wcsstr(preview,L"-small")?0:wcsstr(preview,L"-large")?2:1;
        if (wcsstr(preview,L"-setup")) {
            settings.place.clear();
            settings.zone.clear();
            settings.lat = settings.lon = NAN;
            settings.method = -1;
        }
        if (reminderTest) {
            wchar_t wave[MAX_PATH]{};
            if (GetEnvironmentVariableW(L"AWQAT_TEST_WAV", wave, ARRAYSIZE(wave)) < ARRAYSIZE(wave) && *wave && localAudioPath(wave)) {
                settings.adhan = true;
                settings.wave = wave;
                settings.voice = L"file";
                settings.adhanVolume = 2;
            }
        }
    } else settings = readSettings();
    if (!refreshZone()) { settings.zone.clear(); refreshZone(); }
    instance = GetModuleHandleW(nullptr);
    icon = createIcon();
    WNDCLASSW reminderClass{};
    reminderClass.lpfnWndProc = reminderProcedure;
    reminderClass.hInstance = instance;
    reminderClass.lpszClassName = cardClass;
    reminderClass.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    RegisterClassW(&reminderClass);
    for (auto type : {hostClass, widgetClass, panelClass, settingsClass}) {
        WNDCLASSEXW wc{sizeof(wc)};
        wc.lpfnWndProc = procedure;
        wc.hInstance = instance;
        wc.hCursor = LoadCursorW(nullptr, type == widgetClass ? IDC_HAND : IDC_ARROW);
        wc.hIcon = LoadIconW(instance,MAKEINTRESOURCEW(201));wc.hIconSm = icon;
        wc.hbrBackground = type == settingsClass ? GetSysColorBrush(COLOR_BTNFACE) : nullptr;
        wc.lpszClassName = type;
        if (!RegisterClassExW(&wc)) { CloseHandle(mutex); return 2; }
    }
    taskbarCreated = RegisterWindowMessageW(L"TaskbarCreated");
    host = CreateWindowExW(WS_EX_TOOLWINDOW, hostClass, L"Awqat", WS_POPUP, 0, 0, 0, 0,
        nullptr, nullptr, instance, nullptr);
    widget = CreateWindowExW(WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE | WS_EX_TOPMOST, widgetClass, L"Awqat",
        WS_POPUP, 0, 0, 0, 0, nullptr, nullptr, instance, nullptr);
    if (!host || !widget) { CloseHandle(mutex); return 2; }
    const DWORD corner=DWMWCP_DONOTROUND;
    DwmSetWindowAttribute(widget,DWMWA_WINDOW_CORNER_PREFERENCE,&corner,sizeof(corner));
    if(takeover) {
        if(testUpdater()&&GetEnvironmentVariableW(L"AWQAT_TEST_FAIL_START",nullptr,0))return 16;
        const auto previousPlacement=previousSettingsPlacement(GetProcessId(incomingOld));
        if(!finishTake())return 2;
        mutex=CreateMutexW(nullptr,FALSE,mutexName);
        if(!mutex||GetLastError()==ERROR_ALREADY_EXISTS)return 2;
        writeSettingsPlacement(previousPlacement);
        if(incomingState.signature) {
            reminder=incomingState.active;
            sampled=incomingState.lastTick;
            std::copy(std::begin(incomingState.events),std::end(incomingState.events),announced);
            if(demo&&testUpdater()) {
                demoClock=incomingState.clock;
                testNow=incomingState.fixtureClock;
                previewClockStart=incomingState.fixtureClockStart;
            }
        }
        if(testUpdater())SetPropW(host,L"UpdateReady",reinterpret_cast<HANDLE>(1));
    }

    tray.cbSize = sizeof(tray);
    tray.hWnd = host;
    tray.uID = 1;
    tray.uFlags = NIF_MESSAGE | NIF_ICON | NIF_TIP;
    tray.uCallbackMessage = trayEvent;
    tray.hIcon = icon;
    wcscpy_s(tray.szTip, L"Awqat");
    addTray();
    watchShell();
    foregroundHook = SetWinEventHook(EVENT_SYSTEM_FOREGROUND, EVENT_SYSTEM_FOREGROUND, nullptr, shellEvent,
        0, 0, WINEVENT_OUTOFCONTEXT | WINEVENT_SKIPOWNPROCESS);
    foregroundLocationHook = SetWinEventHook(EVENT_OBJECT_LOCATIONCHANGE, EVENT_OBJECT_LOCATIONCHANGE, nullptr,
        shellEvent, 0, 0, WINEVENT_OUTOFCONTEXT | WINEVENT_SKIPOWNPROCESS);
    reorderHook = SetWinEventHook(EVENT_OBJECT_REORDER,EVENT_OBJECT_REORDER,nullptr,shellEvent,
        0,0,WINEVENT_OUTOFCONTEXT|WINEVENT_SKIPOWNPROCESS);
    refreshTheme();
    tick();
    layout();
    if(reminder.early && earlyAccent && incomingState.pulse && GetTickCount64()-incomingState.pulse<12000 &&
        settings.flash && animateUI() && !presentation() && (earlyState&EarlyAcknowledged)==0) {
        pulseStart=incomingState.pulse;
        if(!SetTimer(widget,pulseTimer,30,nullptr))pulseStart=0;
    }
    if (!settings.valid() || previewSettings) showSettings();
    checkingDaily=!demo&&GetPrivateProfileIntW(L"Updates",L"Daily",0,updateChoice().c_str());
    SetTimer(host,updateTimer,60000,nullptr);
    dailyCheck();
    MSG message;
    while (GetMessageW(&message, nullptr, 0, 0) > 0) {
        {
            TranslateMessage(&message);
            DispatchMessageW(&message);
        }
    }
    stopSound();
    if (shellHook) UnhookWinEvent(shellHook);
    if (reorderHook) UnhookWinEvent(reorderHook);
    if (foregroundHook) UnhookWinEvent(foregroundHook);
    if (foregroundLocationHook) UnhookWinEvent(foregroundLocationHook);
    if (form) DestroyWindow(form);
    if (panel) DestroyWindow(panel);
    if (card) DestroyWindow(card);
    DestroyWindow(widget);
    releaseDrawing();
    if (icon) DestroyIcon(icon);
    if (automation) automation->Release();
    if (SUCCEEDED(com)) CoUninitialize();
    CloseHandle(mutex);
    return 0;
}

extern "C" int awqat_run() {
    GetDynamicTimeZoneInformation(&zone);
    int argc = 0;
    auto argv = CommandLineToArgvW(GetCommandLineW(), &argc);
    if (!argv) return 2;
    int status;
    if(argc==6&&!wcscmp(argv[1],L"--play-adhan")) {
        const auto receiver=reinterpret_cast<HWND>(wcstoull(argv[2],nullptr,10));
        status=runAudioWorker(receiver,wcstoull(argv[3],nullptr,10),_wtoi(argv[4]),argv[5]);
    } else if(argc==3&&!wcscmp(argv[1],L"--check-package")) {
        wchar_t version[24];
        status=wcscmp(versionText(ownVersion(),version),argv[2])||testUpdater()||
            !FindResourceW(nullptr,MAKEINTRESOURCEW(201),RT_GROUP_ICON)?1:0;
        for(int id=101;id<=110;++id) {
            DWORD size=0;
            if(!embedded(id,size)||!size)status=1;
        }
        DWORD adhanSize=0;
        const auto adhan=static_cast<const BYTE *>(embedded(121,adhanSize));
        if(!adhan||!audioChecksum(voices[0],adhan,adhanSize))status=1;
    } else if (argc == 2 && !wcscmp(argv[1],L"--check-digits")) {
        std::wstring mixed;
        for(wchar_t base:{L'0',wchar_t(0x660),wchar_t(0x6f0)})
            for(int i=0;i<10;++i)mixed+=wchar_t(base+i);
        status=latinDigits(mixed)==L"012345678901234567890123456789" &&
            latinDigits(L"النساء \u200E4:103\u200E")==L"النساء \u200E4:103\u200E" ? 0:1;
    } else if(argc==2&&!wcscmp(argv[1],L"--check-duration")) {
        const int minutes[]={0,1,2,3,11,60,82,120,180,182};
        const LPCWSTR arabic[]={L"بعد 0 دقيقة",L"بعد دقيقة",L"بعد دقيقتين",L"بعد 3 دقائق",L"بعد 11 دقيقة",
            L"بعد ساعة",L"بعد ساعة و22 دقيقة",L"بعد ساعتين",L"بعد 3 ساعات",L"بعد 3 ساعات ودقيقتين"};
        const LPCWSTR english[]={L"In 0 minutes",L"In 1 minute",L"In 2 minutes",L"In 3 minutes",L"In 11 minutes",
            L"In 1 hour",L"In 1 hour and 22 minutes",L"In 2 hours",L"In 3 hours",L"In 3 hours and 2 minutes"};
        status=0;
        for(int i=0;i<ARRAYSIZE(minutes);++i)
            if(durationText(minutes[i],true)!=arabic[i]||durationText(minutes[i],false)!=english[i])status=1;
        settings.arabic=true;
        if(shortCountdown(59*60,false)!=L"بعد 59 د"||shortCountdown(130*60,false)!=L"بعد 2 س 10 د")status=1;
        settings.arabic=false;
        if(shortCountdown(59*60,false)!=L"In 59m"||shortCountdown(130*60,false)!=L"In 2h 10m")status=1;
        const int64_t sample[]={100,150,301,0,0,0,701};
        const auto before=prayerInterval(199,sample,ARRAYSIZE(sample));
        const auto acrossMidnight=prayerInterval(500,sample,ARRAYSIZE(sample));
        if(before.previous!=0||before.next!=2||prayerMidpoint(100,301)!=201||
           acrossMidnight.previous!=2||acrossMidnight.next!=6||
           timeAgo(32*60,false)!=L"32 minutes ago"||timeAgo(32*60,true)!=L"منذ 32 دقيقة"||
           shortCountdown(119,false,true)!=L"1m elapsed")status=1;
    } else if (argc == 4 && (!wcscmp(argv[1], L"--calculate") || !wcscmp(argv[1], L"--compare-local")))
        status = calculateFile(argv[2], argv[3], !wcscmp(argv[1], L"--compare-local"));
    else if (argc == 5 && !wcscmp(argv[1], L"--calculate-zone")) {
        settings.zone = argv[4];
        status = refreshZone() ? calculateFile(argv[2], argv[3], false, true) : 2;
    }
    else if (argc == 3 && !wcscmp(argv[1], L"--preview")) status = runWidget(argv[2]);
    else if((argc==5||argc==6)&&!wcscmp(argv[1],L"--take-update"))
        status=beginTake(argv+2,argc==6)?runWidget(testUpdater()?L"en-dark-test":nullptr):2;
    else if (argc == 1) status = runWidget(nullptr);
    else status = 2;
    LocalFree(argv);
    return status;
}
