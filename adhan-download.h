struct VoiceRequest {
    int index;
    bool preview;
    std::vector<BYTE> bytes;
};
static HANDLE voiceThread;
static constexpr UINT voiceEvent=WM_APP+29;
static constexpr UINT voiceProgressEvent=WM_APP+30;
static int downloadingVoice=-1, voicePercent=-1;
static size_t voiceReceived;

static void updateVoiceProgress(size_t received,DWORD total) {
    if(downloadingVoice<0)return;
    const int percent=total?std::min(100,int(received*100/total)):-1;
    if(percent!=voicePercent || (percent<0&&received/1024!=voiceReceived/1024))repaintPreferences();
    voicePercent=percent;
    voiceReceived=received;
}

static DWORD WINAPI downloadVoice(void *parameter) {
    std::unique_ptr<VoiceRequest> request(static_cast<VoiceRequest *>(parameter));
    const auto &voice=voices[request->index];
    const auto url=std::wstring(L"https://github.com/HenkDz/awqat-blood/releases/download/adhan-voices-v1/")+voice.asset;
    if(!fetchRelease(url,voiceLimit,request->bytes,false,[](size_t received,DWORD total){
        PostMessageW(host,voiceProgressEvent,WPARAM(received),LPARAM(total));
    })||
        !audioChecksum(voice,request->bytes.data(),DWORD(request->bytes.size())))request->bytes.clear();
    if(PostMessageW(host,voiceEvent,0,reinterpret_cast<LPARAM>(request.get())))request.release();
    return 0;
}

static void requestVoice(int index,bool preview) {
    if(voiceThread)return;
    auto request=std::make_unique<VoiceRequest>();
    request->index=index;
    request->preview=preview;
    voiceThread=CreateThread(nullptr,0,downloadVoice,request.get(),0,nullptr);
    if(voiceThread) {
        request.release();
        downloadingVoice=index;voicePercent=-1;voiceReceived=0;
        audioStatus.clear();
    } else audioStatus=tr(L"Could not start the download. Try again.",L"تعذّر بدء التنزيل. حاول مجددًا.");
}
