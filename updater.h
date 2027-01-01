#include <winhttp.h>
#include "release.h"

static constexpr UINT updateMessage=WM_APP+20, updateTimer=20;
static constexpr LPCWSTR updatePage=L"https://github.com/HenkDz/awqat-blood/releases/latest";
static Release offered{};
static std::wstring updateStatus;
static HANDLE updateThread;
static bool checkingDaily;
static HANDLE incomingOld,incomingFile,incomingReady;
static std::wstring incomingTarget;
struct UpdateHandoff {
    DWORD signature;
    Reminder active;
    int64_t lastTick, events[18];
    ULONGLONG pulse, fixtureClockStart;
    int64_t clock, fixtureClock;
};
static constexpr DWORD handoffSignature=0x41575131;
static UpdateHandoff incomingState{};
static bool testUpdater() { DWORD size;return embedded(120,size)!=nullptr; }

static std::wstring updateChoice() {return configPath+L".update";}
static bool dailyUpdates() {return checkingDaily;}
static void setDaily(bool value) {
    if(!demo && WritePrivateProfileStringW(L"Updates",L"Daily",value?L"1":L"0",updateChoice().c_str()))
        checkingDaily=value;
}
static bool fetchRelease(std::wstring address,size_t limit,std::vector<BYTE> &bytes,bool api,
    void (*progress)(size_t,DWORD)=nullptr) {
    const bool testing=testUpdater();
    wchar_t portText[10]{};
    const auto port=testing&&GetEnvironmentVariableW(L"AWQAT_TEST_PORT",portText,ARRAYSIZE(portText))?_wtoi(portText):0;
    const auto session=WinHttpOpen(L"Awqat",port?WINHTTP_ACCESS_TYPE_NO_PROXY:WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY,nullptr,nullptr,0);
    if(!session)return false;
    WinHttpSetTimeouts(session,4000,4000,5000,5000);
    bool ok=false;
    const auto deadline=GetTickCount64()+90000;
    for(int hop=0;hop<4;++hop) {
        if(address.compare(0,8,L"https://"))break;
        const auto slash=address.find(L'/',8);
        if(slash==address.npos)break;
        const auto domain=address.substr(8,slash-8);
        if(!hop?(domain!=(api?L"api.github.com":L"github.com")):
            (api||(domain!=L"release-assets.githubusercontent.com"&&domain!=L"objects.githubusercontent.com")))break;
        const auto path=address.substr(slash);
        if(path.find_first_of(L"\\#\r\n \t")!=path.npos)break;
        auto connect=WinHttpConnect(session,port?L"127.0.0.1":domain.c_str(),port?INTERNET_PORT(port):INTERNET_DEFAULT_HTTPS_PORT,0);
        auto request=connect?WinHttpOpenRequest(connect,L"GET",path.c_str(),nullptr,nullptr,nullptr,port?0:WINHTTP_FLAG_SECURE):nullptr;
        DWORD disable=WINHTTP_DISABLE_COOKIES|WINHTTP_DISABLE_REDIRECTS|WINHTTP_DISABLE_AUTHENTICATION,status=0,len=sizeof(status);
        bool moved=false;
        if(request&&WinHttpSetOption(request,WINHTTP_OPTION_DISABLE_FEATURE,&disable,sizeof(disable))&&
            WinHttpSendRequest(request,api?L"Accept: application/vnd.github+json\r\nX-GitHub-Api-Version: 2022-11-28":nullptr,DWORD(-1),nullptr,0,0,0)&&
            WinHttpReceiveResponse(request,nullptr)&&WinHttpQueryHeaders(request,WINHTTP_QUERY_STATUS_CODE|WINHTTP_QUERY_FLAG_NUMBER,nullptr,&status,&len,nullptr)) {
            if(status==301||status==302||status==303||status==307||status==308) {
                wchar_t next[4096];len=sizeof(next);
                if(WinHttpQueryHeaders(request,WINHTTP_QUERY_LOCATION,nullptr,next,&len,nullptr)){address=next;moved=true;}
            } else if(status==200) {
                BYTE block[16384];DWORD got=0;
                DWORD length=0;
                if(progress) {
                    DWORD size=sizeof(length);
                    if(!WinHttpQueryHeaders(request,WINHTTP_QUERY_CONTENT_LENGTH|WINHTTP_QUERY_FLAG_NUMBER,
                        nullptr,&length,&size,nullptr))length=0;
                }
                while(GetTickCount64()<deadline&&WinHttpReadData(request,block,sizeof(block),&got)) {
                    if(!got){ok=true;break;}
                    if(bytes.size()+got>limit)break;
                    bytes.insert(bytes.end(),block,block+got);
                    if(progress)progress(bytes.size(),length);
                }
            }
        }
        if(request)WinHttpCloseHandle(request);
        if(connect)WinHttpCloseHandle(connect);
        if(!moved)break;
    }
    WinHttpCloseHandle(session);
    return ok;
}
struct UpdateResult {
    Release release{};
    std::wstring path;
    HANDLE file=nullptr;
    bool quiet=false, ok=false, install=false;
};
static void discardUpdate(UpdateResult &result) {
    if(result.file)CloseHandle(result.file);
    if(!result.path.empty())DeleteFileW(result.path.c_str());
}
static DWORD WINAPI updateWork(void *arg) {
    std::unique_ptr<UpdateResult> result(static_cast<UpdateResult *>(arg));
    std::vector<BYTE> data;
    if(!result->install) {
        result->ok=fetchRelease(L"https://api.github.com/repos/HenkDz/awqat-blood/releases/latest",ANSWER_MOST,data,true)&&
            readAnswer(reinterpret_cast<const char *>(data.data()),data.size(),&result->release)==READ_OK;
    } else {
        wchar_t version[24];versionText(result->release.is,version);
        const auto url=std::wstring(L"https://github.com/HenkDz/awqat-blood/releases/download/v")+version+L"/Awqat.exe";
        BYTE sum[32],actual[32],key[8];
        if(fetchRelease(url+L".sha256",128,data,false)&&readSum(reinterpret_cast<const char *>(data.data()),data.size(),sum)&&
            !memcmp(sum,result->release.digest,32)) {
            data.clear();
            if(fetchRelease(url,result->release.size,data,false)&&data.size()==result->release.size&&
                BCryptGenRandom(nullptr,key,sizeof(key),BCRYPT_USE_SYSTEM_PREFERRED_RNG)>=0) {
                const auto target=processImage(GetCurrentProcess());
                wchar_t name[64];swprintf_s(name,L"Awqat-update-%02x%02x%02x%02x%02x%02x%02x%02x.exe",key[0],key[1],key[2],key[3],key[4],key[5],key[6],key[7]);
                if(!target.empty()) {
                    const auto path=target.substr(0,target.find_last_of(L'\\')+1)+name;
                    const auto writer=CreateFileW(path.c_str(),GENERIC_WRITE,0,nullptr,CREATE_NEW,FILE_ATTRIBUTE_NORMAL,nullptr);
                    if(writer!=INVALID_HANDLE_VALUE) {
                        result->path=path;
                        DWORD done=0;
                        const bool written=WriteFile(writer,data.data(),DWORD(data.size()),&done,nullptr)&&done==data.size()&&FlushFileBuffers(writer);
                        CloseHandle(writer);
                        if(written) {
                            SECURITY_ATTRIBUTES inheritance{sizeof(inheritance),nullptr,TRUE};
                            const auto file=CreateFileW(path.c_str(),GENERIC_READ|DELETE,FILE_SHARE_READ,&inheritance,OPEN_EXISTING,FILE_FLAG_OPEN_REPARSE_POINT,nullptr);
                            if(file!=INVALID_HANDLE_VALUE) {
                                result->file=file;
                                result->ok=hashFile(file,data.size(),actual)&&!memcmp(actual,sum,32)&&!notAwqat(file,path.c_str(),result->release.is);
                            }
                        }
                    }
                }
            }
        }
    }
    if(PostMessageW(host,updateMessage,0,reinterpret_cast<LPARAM>(result.get())))result.release();
    else discardUpdate(*result);
    return 0;
}
static bool startCandidate(const UpdateResult &result) {
    SECURITY_ATTRIBUTES inheritance{sizeof(inheritance),nullptr,TRUE};
    HANDLE ready=CreateEventW(&inheritance,TRUE,FALSE,nullptr),old=nullptr;
    const HANDLE handoff=CreateFileMappingW(INVALID_HANDLE_VALUE,&inheritance,PAGE_READWRITE,0,sizeof(UpdateHandoff),nullptr);
    const auto state=handoff?static_cast<UpdateHandoff *>(MapViewOfFile(handoff,FILE_MAP_WRITE,0,0,sizeof(UpdateHandoff))):nullptr;
    if(state) {
        *state={handoffSignature,reminder,sampled,{},pulseStart,previewClockStart,demoClock,testNow};
        std::copy(std::begin(announced),std::end(announced),state->events);
        UnmapViewOfFile(state);
    }
    DuplicateHandle(GetCurrentProcess(),GetCurrentProcess(),GetCurrentProcess(),&old,SYNCHRONIZE|PROCESS_QUERY_LIMITED_INFORMATION,TRUE,0);
    SIZE_T bytes=0;
    InitializeProcThreadAttributeList(nullptr,1,0,&bytes);
    std::vector<BYTE> buffer(bytes);
    auto list=reinterpret_cast<LPPROC_THREAD_ATTRIBUTE_LIST>(buffer.data());
    bool success=false;
    if(ready&&old&&state&&InitializeProcThreadAttributeList(list,1,0,&bytes)) {
        HANDLE inherit[]={old,result.file,ready,handoff};
        STARTUPINFOEXW startup{};startup.StartupInfo.cb=sizeof(startup);startup.lpAttributeList=list;
        PROCESS_INFORMATION child{};
        wchar_t command[160];
        swprintf_s(command,L"Awqat.exe --take-update %llx %llx %llx %llx",(Q)old,(Q)result.file,(Q)ready,(Q)handoff);
        if(UpdateProcThreadAttribute(list,0,PROC_THREAD_ATTRIBUTE_HANDLE_LIST,inherit,sizeof(inherit),nullptr,nullptr)&&
            CreateProcessW(result.path.c_str(),command,nullptr,nullptr,TRUE,EXTENDED_STARTUPINFO_PRESENT,nullptr,nullptr,&startup.StartupInfo,&child)) {
            HANDLE wait[]={ready,child.hProcess};
            success=WaitForMultipleObjects(2,wait,FALSE,10000)==WAIT_OBJECT_0;
            if(!success){TerminateProcess(child.hProcess,16);WaitForSingleObject(child.hProcess,3000);}
            CloseHandle(child.hThread);CloseHandle(child.hProcess);
        }
        DeleteProcThreadAttributeList(list);
    }
    if(old)CloseHandle(old);
    if(ready)CloseHandle(ready);
    if(handoff)CloseHandle(handoff);
    return success;
}
static bool beginTake(wchar_t **args,bool hasHandoff) {
    HANDLE *handles[]={&incomingOld,&incomingFile,&incomingReady};
    for(int i=0;i<3;++i) {
        wchar_t *end=nullptr;
        *handles[i]=reinterpret_cast<HANDLE>(wcstoull(args[i],&end,16));
        if(!*handles[i]||*end||!SetHandleInformation(*handles[i],HANDLE_FLAG_INHERIT,0))return false;
    }
    incomingTarget=processImage(incomingOld);
    const auto own=processImage(GetCurrentProcess());
    const auto split=own.find_last_of(L'\\');
    if(split==own.npos||incomingTarget.size()<=split||_wcsnicmp(own.c_str(),incomingTarget.c_str(),split+1)||
        own.compare(split+1,13,L"Awqat-update-")||!_wcsicmp(own.c_str(),incomingTarget.c_str()))return false;
    const auto parent=LoadLibraryExW(incomingTarget.c_str(),nullptr,LOAD_LIBRARY_AS_IMAGE_RESOURCE|LOAD_LIBRARY_AS_DATAFILE_EXCLUSIVE);
    if(!parent)return false;
    const bool upgrade=FindResourceW(parent,MAKEINTRESOURCEW(104),MAKEINTRESOURCEW(10))&&newer(ownVersion(),ownVersion(parent))>0;
    FreeLibrary(parent);
    if(!upgrade)return false;
    HANDLE current=CreateFileW(own.c_str(),FILE_READ_ATTRIBUTES,FILE_SHARE_READ|FILE_SHARE_WRITE|FILE_SHARE_DELETE,nullptr,OPEN_EXISTING,FILE_FLAG_OPEN_REPARSE_POINT,nullptr);
    FILE_ID_INFO a{},b{};
    const bool same=current!=INVALID_HANDLE_VALUE&&GetFileInformationByHandleEx(current,FileIdInfo,&a,sizeof(a))&&
        GetFileInformationByHandleEx(incomingFile,FileIdInfo,&b,sizeof(b))&&!memcmp(&a,&b,sizeof(a));
    if(current!=INVALID_HANDLE_VALUE)CloseHandle(current);
    if(!same)return false;
    if(hasHandoff) {
        wchar_t *end=nullptr;
        const auto mapping=reinterpret_cast<HANDLE>(wcstoull(args[3],&end,16));
        if(!mapping||*end||!SetHandleInformation(mapping,HANDLE_FLAG_INHERIT,0))return false;
        const auto state=static_cast<const UpdateHandoff *>(MapViewOfFile(mapping,FILE_MAP_READ,0,0,sizeof(UpdateHandoff)));
        if(state) {
            if(state->signature==handoffSignature)incomingState=*state;
            UnmapViewOfFile(state);
        }
        CloseHandle(mapping);
        if(!incomingState.signature)return false;
    }
    return true;
}
static bool finishTake() {
    if(!initDrawing() || !localFonts)return false;
    if(!SetEvent(incomingReady)||WaitForSingleObject(incomingOld,15000)!=WAIT_OBJECT_0)return false;
    const auto bytes=DWORD(sizeof(FILE_RENAME_INFO)+(incomingTarget.size()+1)*sizeof(wchar_t));
    std::vector<BYTE> storage(bytes);
    auto rename=reinterpret_cast<FILE_RENAME_INFO *>(storage.data());
    rename->ReplaceIfExists=TRUE;
    rename->FileNameLength=DWORD(incomingTarget.size()*sizeof(wchar_t));
    memcpy(rename->FileName,incomingTarget.data(),rename->FileNameLength);
    const bool ok=SetFileInformationByHandle(incomingFile,FileRenameInfo,rename,bytes)!=FALSE;
    CloseHandle(incomingFile);CloseHandle(incomingOld);CloseHandle(incomingReady);
    incomingFile=incomingOld=incomingReady=nullptr;
    if(!ok) {
        STARTUPINFOW start{sizeof(start)};PROCESS_INFORMATION process{};
        if(CreateProcessW(incomingTarget.c_str(),nullptr,nullptr,nullptr,FALSE,0,nullptr,nullptr,&start,&process)){
            CloseHandle(process.hThread);CloseHandle(process.hProcess);
        }
    }
    return ok;
}
static void requestUpdate(bool install,bool quiet=false) {
    if(updateThread||(demo&&!testUpdater()))return;
    if(install&&!offered.size) {
        updateStatus=tr(L"Check for an update first.",L"تحقّق من وجود تحديث أولًا.");return;
    }
    auto request=std::make_unique<UpdateResult>();
    request->install=install;request->quiet=quiet;request->release=offered;
    updateThread=CreateThread(nullptr,0,updateWork,request.get(),0,nullptr);
    if(updateThread) {
        request.release();
        if(install&&audioProcess)stopSound();
        if(!quiet)updateStatus=install?tr(L"Downloading…",L"جارٍ التنزيل…"):tr(L"Checking…",L"جارٍ التحقق…");
    }
}
static void dailyCheck() {
    if(!checkingDaily||updateThread||demo)return;
    FILETIME ft;GetSystemTimeAsFileTime(&ft);
    const auto now=seconds(ft);
    wchar_t stamp[40]{};
    const auto path=updateChoice();
    GetPrivateProfileStringW(L"Updates",L"Last",L"0",stamp,ARRAYSIZE(stamp),path.c_str());
    const auto previous=_wcstoi64(stamp,nullptr,10);
    if(previous<=now&&now-previous<86400)return;
    if(WritePrivateProfileStringW(L"Updates",L"Last",std::to_wstring(now).c_str(),path.c_str()))
        requestUpdate(false,true);
}
static std::wstring updateLine() {
    if(!offered.size||reminder.at)return {};
    wchar_t version[24];versionText(offered.is,version);
    return std::wstring(tr(L"Update available: ",L"يتوفر تحديث: "))+version;
}
