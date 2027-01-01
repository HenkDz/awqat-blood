#include "adhan-voices.h"
#include <bcrypt.h>

#include "adhan-worker.h"
static constexpr UINT_PTR audioTimer=4;
static HANDLE audioProcess,audioWait,audioJob;
static HWND audioControl;
static float audioProgress;
static ULONG_PTR audioGeneration;
static bool audioPreview, audioFallback, previewNoDevice;
static std::wstring audioStatus, audioSelection;
static struct AudioExit {HWND window;ULONG_PTR generation;} audioExit;

static bool prayerAudio() {return audioProcess && !audioPreview;}

static void refreshAudio() {
    if(form)repaintPreferences();
    if(card)InvalidateRect(card,nullptr,FALSE);
}

static void stopSound() {
    const bool wasPlaying=audioProcess!=nullptr;
    ++audioGeneration;
    KillTimer(host,audioTimer);
    if(audioProcess) {
        if(audioWait)UnregisterWaitEx(audioWait,INVALID_HANDLE_VALUE);
        if(audioControl) {
            PostMessageW(audioControl,WM_CLOSE,0,0);
            WaitForSingleObject(audioProcess,120);
        }
        CloseHandle(audioJob);
        CloseHandle(audioProcess);
    }
    audioProcess=audioWait=audioJob=nullptr;
    audioControl=nullptr;audioProgress=0;
    audioPreview=audioFallback=false;
    audioSelection.clear();
    if(demo&&host)RemovePropW(host,L"AudioChildPid");
    if(wasPlaying&&demo&&host)SetPropW(host,L"AudioStopped",reinterpret_cast<HANDLE>(1));
    refreshAudio();
}

static void CALLBACK audioExited(void *data,BOOLEAN) {
    const auto &exit=*static_cast<AudioExit *>(data);
    PostMessageW(exit.window,audioEvent,exit.generation,E_FAIL);
}

static std::wstring voicePath(const AdhanVoice &voice) {
    return configPath+L".adhan-"+voice.id+L".mp3";
}
static constexpr DWORD voiceLimit=4*1024*1024;
static bool audioChecksum(const AdhanVoice &voice,const BYTE *data,DWORD size) {
    BYTE digest[32]{};
    if(!voice.sha||!size||size>voiceLimit||
        BCryptHash(BCRYPT_SHA256_ALG_HANDLE,nullptr,0,const_cast<BYTE *>(data),size,digest,sizeof(digest))<0)return false;
    wchar_t actual[65]{};
    for(int i=0;i<32;++i)swprintf_s(actual+2*i,3,L"%02x",digest[i]);
    return wcscmp(actual,voice.sha)==0;
}
static std::wstring cachedVoice(const AdhanVoice &voice) {
    const auto path=voicePath(voice);
    const HANDLE file=CreateFileW(path.c_str(),GENERIC_READ,FILE_SHARE_READ,nullptr,OPEN_EXISTING,
        FILE_FLAG_OPEN_REPARSE_POINT,nullptr);
    if(file==INVALID_HANDLE_VALUE)return {};
    const DWORD size=GetFileSize(file,nullptr);
    std::vector<BYTE> data(size<=voiceLimit?size:0);
    DWORD read=0;
    const bool ok=!data.empty()&&ReadFile(file,data.data(),size,&read,nullptr)&&read==size&&audioChecksum(voice,data.data(),size);
    CloseHandle(file);
    return ok?path:std::wstring{};
}
static const AdhanVoice *findVoice(const std::wstring &id,bool fajr) {
    if(!fajr&&id.empty())return &voices[0];
    for(const auto &voice:voices)if(voice.fajr==fajr&&voice.id==id)return &voice;
    return nullptr;
}
static bool writeAudio(const std::wstring &path,const void *bytes,DWORD size) {
    const auto temporary=path+L"."+std::to_wstring(GetCurrentProcessId())+L".part";
    HANDLE file=CreateFileW(temporary.c_str(),GENERIC_WRITE,0,nullptr,CREATE_NEW,FILE_ATTRIBUTE_NORMAL,nullptr);
    if(file==INVALID_HANDLE_VALUE)return false;
    DWORD written=0;
    const bool ok=WriteFile(file,bytes,size,&written,nullptr)&&written==size&&FlushFileBuffers(file);
    CloseHandle(file);
    if(ok&&MoveFileExW(temporary.c_str(),path.c_str(),MOVEFILE_REPLACE_EXISTING|MOVEFILE_WRITE_THROUGH))return true;
    DeleteFileW(temporary.c_str());
    return false;
}

static std::wstring embeddedAdhan() {
    if(const auto ready=cachedVoice(voices[0]);!ready.empty())return ready;
    const auto path=voicePath(voices[0]);
    DWORD size=0;
    const auto data=embedded(121,size);
    if(!data||!size)return {};
    return writeAudio(path,data,size)?path:std::wstring{};
}

static bool startSound(const std::wstring &path,bool preview,const std::wstring &selection,bool fallback=false) {
    if(preview&&prayerAudio())return false;
    stopSound();
    if(path.empty()||!localAudioPath(path)||previewNoDevice)return false;
    const auto application=processImage(GetCurrentProcess());
    const auto job=CreateJobObjectW(nullptr,nullptr);
    JOBOBJECT_EXTENDED_LIMIT_INFORMATION limits{};
    limits.BasicLimitInformation.LimitFlags=JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE;
    STARTUPINFOW startup{sizeof(startup)};
    PROCESS_INFORMATION process{};
    auto command=L"Awqat.exe --play-adhan "+std::to_wstring(reinterpret_cast<ULONG_PTR>(host))+L" "+
        std::to_wstring(audioGeneration)+L" "+std::to_wstring(settings.adhanVolume)+L" \""+path+L"\"";
    if(!job||application.empty()||!SetInformationJobObject(job,JobObjectExtendedLimitInformation,&limits,sizeof(limits))||
        !CreateProcessW(application.c_str(),command.data(),nullptr,nullptr,FALSE,CREATE_SUSPENDED,nullptr,nullptr,&startup,&process)) {
        if(job)CloseHandle(job);
        return false;
    }
    audioExit={host,audioGeneration};
    if(!AssignProcessToJobObject(job,process.hProcess)||
        !RegisterWaitForSingleObject(&audioWait,process.hProcess,audioExited,&audioExit,INFINITE,WT_EXECUTEONLYONCE)) {
        TerminateProcess(process.hProcess,2);
        CloseHandle(process.hThread);CloseHandle(process.hProcess);CloseHandle(job);
        return false;
    }
    audioProcess=process.hProcess;audioJob=job;
    audioPreview=preview;
    audioFallback=fallback;
    audioSelection=selection;
    audioStatus.clear();
    if(preview)SetTimer(host,audioTimer,160,nullptr);
    if(demo)SetPropW(host,L"AudioChildPid",reinterpret_cast<HANDLE>(ULONG_PTR(process.dwProcessId)));
    const auto resumed=ResumeThread(process.hThread)!=DWORD(-1);
    CloseHandle(process.hThread);
    if(!resumed){stopSound();return false;}
    refreshAudio();
    return true;
}

static LRESULT setAudioVolume(int value) {
    DWORD_PTR applied=0;
    return audioControl&&SendMessageTimeoutW(audioControl,workerVolume,value,0,
        SMTO_ABORTIFHUNG|SMTO_BLOCK,80,&applied)?LRESULT(applied):-1;
}
static float sampleProgress() {return audioPreview?audioProgress:0;}
static void audioControlReady(ULONG_PTR generation,HWND window) {
    if(generation!=audioGeneration||!audioProcess)return;
    DWORD pid=0;
    if(GetWindowThreadProcessId(window,&pid)&&pid==GetProcessId(audioProcess)) {
        audioControl=window;
        setAudioVolume(settings.adhanVolume);
    }
}

static void audioResult(ULONG_PTR generation,LPARAM event) {
    if(generation!=audioGeneration||!audioProcess)return;
    if(event>=audioProgressBase&&event<=audioProgressBase+1000) {
        audioProgress=float(event-audioProgressBase)/1000;
        if(form)repaintPreferences();
    } else if(event==2) {
        if(demo)SetPropW(host,L"AudioStarted",reinterpret_cast<HANDLE>(1));
    } else {
        const bool fallback=FAILED(HRESULT(event))&&audioFallback;
        stopSound();
        if(fallback && startSound(embeddedAdhan(),false,voices[0].id))return;
        if(FAILED(HRESULT(event)))audioStatus=tr(L"Windows could not play this audio.",L"تعذّر على ويندوز تشغيل هذا الصوت.");
        if(demo)SetPropW(host,event==0?L"AudioEnded":L"AudioFailed",reinterpret_cast<HANDLE>(1));
        refreshAudio();
    }
}

static bool playPrayerAdhan(int prayer) {
    const bool fajr=prayer==0;
    const auto &choice=fajr?settings.fajrVoice:settings.voice;
    if(prayer==1||!settings.adhan)return false;
    if(choice==L"file") {
        const auto &file=fajr?settings.fajrWave:settings.wave;
        if(startSound(file,false,L"file",!fajr))return true;
    } else if(const auto voice=findVoice(choice,fajr)) {
        if(startSound(voice->asset?cachedVoice(*voice):embeddedAdhan(),false,voice->id,voice->asset&&!fajr))return true;
        if(!voice->asset)return false;
    }
    return !fajr&&startSound(embeddedAdhan(),false,voices[0].id);
}
