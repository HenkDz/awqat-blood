// Media Foundation keeps decoder caches until process exit. The same executable
// runs the player on demand so the taskbar process can return to its idle footprint.
static constexpr UINT audioEvent=WM_APP+28, audioReady=WM_APP+32;
static constexpr UINT workerVolume=WM_APP+1, workerProgress=WM_APP+2;
static constexpr LPARAM audioProgressBase=1000;
static HWND workerParent;
static ULONG_PTR workerGeneration;
static int workerLevel;
static ComPtr<IMFPMediaPlayer> workerPlayer;

class AudioCallback final:public IMFPMediaPlayerCallback {
    volatile LONG refs=1;
    HWND receiver;
public:
    explicit AudioCallback(HWND window):receiver(window){}
    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID iid,void **out) override {
        if(!out)return E_POINTER;
        *out=nullptr;
        if(iid!=IID_IUnknown&&iid!=__uuidof(IMFPMediaPlayerCallback))return E_NOINTERFACE;
        *out=static_cast<IMFPMediaPlayerCallback *>(this);
        AddRef();return S_OK;
    }
    ULONG STDMETHODCALLTYPE AddRef() override {return InterlockedIncrement(&refs);}
    ULONG STDMETHODCALLTYPE Release() override {
        const auto left=InterlockedDecrement(&refs);
        if(!left)delete this;
        return left;
    }
    void STDMETHODCALLTYPE OnMediaPlayerEvent(MFP_EVENT_HEADER *event) override {
        if(FAILED(event->hrEvent))PostMessageW(receiver,audioEvent,0,event->hrEvent);
        else if(event->eEventType==MFP_EVENT_TYPE_MEDIAITEM_SET)PostMessageW(receiver,audioEvent,0,1);
        else if(event->eEventType==MFP_EVENT_TYPE_PLAYBACK_ENDED)PostMessageW(receiver,audioEvent,0,0);
        else if(event->eEventType==MFP_EVENT_TYPE_PLAY)PostMessageW(receiver,audioEvent,0,2);
    }
};

static void reportAudio(LPARAM event) {PostMessageW(workerParent,audioEvent,workerGeneration,event);}

static LRESULT CALLBACK audioWorkerProcedure(HWND window,UINT message,WPARAM w,LPARAM l) {
    switch(message) {
        case audioEvent:
            if(l==1) {
                auto result=workerPlayer->SetVolume(workerLevel/100.f);
                if(SUCCEEDED(result))result=workerPlayer->Play();
                if(FAILED(result)){reportAudio(result);DestroyWindow(window);}
            } else if(l==2)reportAudio(l);
            else {reportAudio(l);DestroyWindow(window);}
            return 0;
        case workerVolume: {
            if(w>100)return -1;
            workerLevel=int(w);
            if(workerPlayer) {
                float live=0;
                if(FAILED(workerPlayer->SetVolume(workerLevel/100.f))||
                    FAILED(workerPlayer->GetVolume(&live)))return -1;
                return LRESULT(std::round(live*100));
            }
            return workerLevel;
        }
        case workerProgress: {
            PROPVARIANT position{},duration{};
            if(workerPlayer&&SUCCEEDED(workerPlayer->GetPosition(GUID_NULL,&position))&&
                SUCCEEDED(workerPlayer->GetDuration(GUID_NULL,&duration))&&position.vt==VT_UI8&&
                duration.vt==VT_UI8&&duration.uhVal.QuadPart)
                reportAudio(audioProgressBase+LPARAM(std::clamp(
                    double(position.uhVal.QuadPart)*1000/duration.uhVal.QuadPart,0.,1000.)));
            PropVariantClear(&position);
            PropVariantClear(&duration);
            return 0;
        }
        case WM_DESTROY:PostQuitMessage(0);return 0;
    }
    return DefWindowProcW(window,message,w,l);
}

static int runAudioWorker(HWND parent,ULONG_PTR generation,int volume,LPCWSTR path) {
    if(!IsWindow(parent)||!localAudioPath(path)||!*path||volume<0||volume>100)return 2;
    workerParent=parent; workerGeneration=generation; workerLevel=volume;
    const auto initialized=CoInitializeEx(nullptr,COINIT_APARTMENTTHREADED);
    if(FAILED(initialized)) {reportAudio(initialized);return 2;}
    int status=2;
    {
        const auto module=LoadLibraryExW(L"mfplay.dll",nullptr,LOAD_LIBRARY_SEARCH_SYSTEM32);
        const auto create=module?reinterpret_cast<decltype(&MFPCreateMediaPlayer)>(
            GetProcAddress(module,"MFPCreateMediaPlayer")):nullptr;
        ComPtr<IMMDeviceEnumerator> devices;
        ComPtr<IMMDevice> output;
        if(!create||FAILED(CoCreateInstance(__uuidof(MMDeviceEnumerator),nullptr,CLSCTX_INPROC_SERVER,IID_PPV_ARGS(&devices)))||
            FAILED(devices->GetDefaultAudioEndpoint(eRender,eMultimedia,&output)))reportAudio(HRESULT_FROM_WIN32(ERROR_NOT_READY));
        else {
            WNDCLASSW cls{};
            cls.hInstance=GetModuleHandleW(nullptr);
            cls.lpfnWndProc=audioWorkerProcedure;
            cls.lpszClassName=L"AwqatBlood.Audio";
            const auto receiver=RegisterClassW(&cls)?CreateWindowExW(0,cls.lpszClassName,L"",0,
                0,0,0,0,HWND_MESSAGE,nullptr,cls.hInstance,nullptr):nullptr;
            if(receiver) {
                ComPtr<IMFPMediaPlayerCallback> callback;
                callback.Attach(new AudioCallback(receiver));
                const auto hr=create(path,FALSE,MFP_OPTION_FREE_THREADED_CALLBACK,callback.Get(),nullptr,&workerPlayer);
                if(FAILED(hr)){reportAudio(hr);DestroyWindow(receiver);}
                else {
                    PostMessageW(parent,audioReady,generation,reinterpret_cast<LPARAM>(receiver));
                    MSG message{};
                    while(GetMessageW(&message,nullptr,0,0)>0)DispatchMessageW(&message);
                    status=0;
                }
            } else reportAudio(E_FAIL);
        }
    }
    if(workerPlayer) {workerPlayer->Shutdown();workerPlayer.Reset();}
    CoUninitialize();
    return status;
}
