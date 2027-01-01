static bool fajrChooser;
static int volumeDrag=-1;

static const std::wstring &adhanChoice(bool fajr) {return fajr?settings.fajrVoice:settings.voice;}
static const std::wstring &adhanFile(bool fajr) {return fajr?settings.fajrWave:settings.wave;}
static int shownVolume() {return volumeDrag<0?settings.adhanVolume:volumeDrag;}
static LPCWSTR adhanName(const AdhanVoice &voice) {return tr(voice.name,voice.arabic);}
static LPCWSTR selectedAdhan(bool fajr) {
    const auto &choice=adhanChoice(fajr);
    if(choice==L"file")return tr(L"Own file",L"ملف من جهازك");
    if(const auto voice=findVoice(choice,fajr))return adhanName(*voice);
    return fajr?tr(L"Card only",L"البطاقة فقط"):adhanName(voices[0]);
}
static bool saveAdhanChoice(const Settings &value) {
    if(!demo && value.valid() && !saveSettings(value)) {
        audioStatus=tr(L"Could not save this choice.",L"تعذّر حفظ هذا الاختيار.");
        return false;
    }
    settings=value;
    audioStatus.clear();
    return true;
}
static void selectVoice(const AdhanVoice &voice) {
    auto value=settings;
    (voice.fajr?value.fajrVoice:value.voice)=voice.id;
    saveAdhanChoice(value);
}
static void sampleVoice(const std::wstring &path,const std::wstring &id) {
    if(audioPreview&&audioSelection==id)stopSound();
    else if(prayerAudio())audioStatus=tr(L"The prayer Adhan is playing.",L"أذان الصلاة قيد التشغيل.");
    else if(!startSound(path,true,id))audioStatus=tr(L"Cannot open this audio on Windows.",L"تعذّر فتح هذا الصوت على ويندوز.");
}
static void completeVoiceRequest(VoiceRequest *raw) {
    std::unique_ptr<VoiceRequest> result(raw);
    CloseHandle(voiceThread);voiceThread=nullptr;
    downloadingVoice=-1;
    const auto &voice=voices[result->index];
    const auto path=voicePath(voice);
    if(result->bytes.empty()||!writeAudio(path,result->bytes.data(),DWORD(result->bytes.size())))
        audioStatus=tr(L"Could not download this recording. Try again.",L"تعذّر تنزيل التسجيل. حاول مجددًا.");
    else if(!result->preview)selectVoice(voice);
    else if(form&&prefPage==4&&fajrChooser==voice.fajr&&IsWindowVisible(form))sampleVoice(path,voice.id);
    else audioStatus.clear();
    repaintPreferences();
}
static void setAdhanVolume(int volume) {
    auto value=settings;
    value.adhanVolume=std::clamp(volume,0,100);
    if(saveAdhanChoice(value))setAudioVolume(value.adhanVolume);
    else setAudioVolume(settings.adhanVolume);
    repaintPreferences();
}
static void adjustAdhanVolume(bool right) {setAdhanVolume(settings.adhanVolume+(right!=settings.arabic?5:-5));}
static void updateAdhanVolume(Box bounds,float x,bool save) {
    const float min=bounds.left+12, max=bounds.right-12;
    const auto factor=std::clamp((x-min)/std::max(1.f,max-min),0.f,1.f);
    const int volume=int(std::round((settings.arabic?1-factor:factor)*100));
    if(save) {volumeDrag=-1;setAdhanVolume(volume);}
    else {volumeDrag=volume;setAudioVolume(volume);repaintPreferences();}
}
static std::wstring clipLength(int seconds) {
    return L"\u200E"+std::to_wstring(seconds/60)+L":"+(seconds%60<10?L"0":L"")+std::to_wstring(seconds%60)+L"\u200E";
}

static bool pickedVoice(int id) {
    if(id>=VoicePick&&id<VoicePick+ARRAYSIZE(voices))
        return findVoice(adhanChoice(fajrChooser),fajrChooser)==&voices[id-VoicePick];
    if(id==QuietFajr)return !findVoice(adhanChoice(true),true)&&adhanChoice(true)!=L"file";
    if(id==BrowseSound)return adhanChoice(fajrChooser)==L"file";
    return false;
}

static void paintAdhanPreferences(Surface &s,float x,float &y,float w) {
    const bool rtl=settings.arabic;
    const float segment=(w-8)*.5f;
    placePart(s,DailyVoices,Part::Button,mirrored(x,y,segment,34),
        tr(L"Daily prayers",L"الصلوات اليومية"),tr(L"Daily prayers",L"الصلوات اليومية"),false,false,!fajrChooser);
    placePart(s,FajrVoices,Part::Button,mirrored(x+segment+8,y,segment,34),
        tr(L"Fajr",L"الفجر"),tr(L"Fajr",L"الفجر"),false,false,fajrChooser);
    y+=43;
    const auto count=std::count_if(std::begin(voices),std::end(voices),[](const auto &voice){return voice.fajr==fajrChooser;});
    s.fill(mirrored(x,y,w,47.f*(count+fajrChooser)),group(),10);
    const auto selected=[&](float yy) {
        const auto r=mirrored(x+11,yy+22,11,9);
        s.stroke(r.left,r.top+3,r.left+4,r.bottom,amber(),1.6f);
        s.stroke(r.left+4,r.bottom,r.right,r.top,amber(),1.6f);
    };
    for(int i=0;i<ARRAYSIZE(voices);++i) {
        const auto &voice=voices[i];
        if(voice.fajr!=fajrChooser)continue;
        const auto row=mirrored(x+2,y+1,w-4,45);
        placePart(s,VoicePick+i,Part::Row,row,adhanName(voice),L"",false,voiceThread!=nullptr);
        if(pickedVoice(VoicePick+i))selected(y);
        s.text(adhanName(voice),mirrored(x+31,y+3,w-151,22),15,contentInk(),rtl,true);
        const auto detail=std::wstring(tr(voice.place,voice.placeAr))+L" · "+clipLength(voice.duration);
        s.text(detail,mirrored(x+31,y+24,w-151,18),12,quietInk(),rtl);
        const bool playing=audioPreview&&audioSelection==voice.id;
        const bool loading=downloadingVoice==i;
        const auto name=loading?(voicePercent>=0?L"\u200E"+std::to_wstring(voicePercent)+L"%\u200E":
            voiceReceived?std::to_wstring(voiceReceived/1024)+tr(L" KB",L" ك.ب"):tr(L"Loading…",L"جارٍ التنزيل…")):
            std::wstring(playing?tr(L"Stop",L"إيقاف"):tr(L"Play",L"استماع"));
        const auto action=std::wstring(name)+L" "+adhanName(voice);
        placePart(s,VoiceSample+i,Part::Button,mirrored(x+w-107,y+6,95,35),action,name,false,voiceThread||prayerAudio());
        if(playing)s.fill(mirrored(x+w-99,y+38,79*sampleProgress(),2),amber(),1);
        if(loading) {
            s.fill(mirrored(x+w-99,y+38,79,2),quietInk(),1);
            if(voicePercent>0)s.fill(mirrored(x+w-99,y+38,79*voicePercent/100.f,2),amber(),1);
        }
        y+=47;
        if(i<ARRAYSIZE(voices)-1)s.fill(mirrored(x+12,y-1,w-24,1),controlInk());
    }
    if(fajrChooser) {
        const auto label=tr(L"Card only",L"البطاقة فقط");
        placePart(s,QuietFajr,Part::Row,mirrored(x+2,y+1,w-4,45),label,L"");
        if(pickedVoice(QuietFajr))selected(y);
        s.text(label,mirrored(x+31,y+2,w-55,22),15,contentInk(),rtl,true);
        s.text(tr(L"No sound when a Fajr recording is unavailable.",L"لا يُشغّل صوت إذا لم يتوفر تسجيل للفجر."),
            mirrored(x+31,y+24,w-55,19),12,quietInk(),rtl);
        y+=47;
        if(settings.adhan&&pickedVoice(QuietFajr)) {
            s.text(tr(L"Choose a Fajr Adhan to hear it.",L"اختر أذان الفجر ليُسمع"),
                mirrored(x+16,y+3,w-32,27),14,contentInk(),rtl);
            y+=31;
        }
    }
    y+=8;
    s.fill(mirrored(x,y,w,46),group(),9);
    const auto label=tr(L"File from this device",L"ملف من جهازك");
    const bool haveFile=!adhanFile(fajrChooser).empty();
    if(pickedVoice(BrowseSound))selected(y);
    const float textWidth=w-(haveFile?254:150);
    s.text(label,mirrored(x+31,y+2,textWidth,22),15,contentInk(),rtl,true);
    s.text(haveFile?PathFindFileNameW(adhanFile(fajrChooser).c_str()):L"MP3 · WAV · M4A · OGG",
        mirrored(x+31,y+23,textWidth,20),12,quietInk(),rtl);
    placePart(s,BrowseSound,Part::Button,mirrored(x+w-(haveFile?210:107),y+6,95,35),label,tr(L"Browse",L"اختيار"));
    if(haveFile) {
        const auto fileAction=audioPreview&&audioSelection==L"file"?tr(L"Stop",L"إيقاف"):tr(L"Play",L"استماع");
        placePart(s,FileSample,Part::Button,mirrored(x+w-107,y+6,95,35),fileAction,fileAction,false,prayerAudio());
        if(audioPreview&&audioSelection==L"file")s.fill(mirrored(x+w-99,y+38,79*sampleProgress(),2),amber(),1);
    }
    y+=49;
    const auto volume=std::to_wstring(shownVolume())+L"%";
    s.text(tr(L"Volume",L"مستوى الصوت"),mirrored(x+8,y,std::min(120.f,w*.28f),38),15,contentInk(),rtl,true);
    placePart(s,VolumeSlider,Part::Slider,mirrored(x+w*.28f,y,w*.58f,38),
        tr(L"Adhan volume",L"مستوى صوت الأذان"),L"");
    s.text(volume,mirrored(x+w*.86f,y,w*.14f-3,38),14,quietInk(),false,false,false,false,true);
    y+=41;
    if(!audioStatus.empty()) {
        s.text(audioStatus,mirrored(x+8,y,w-16,40),14,quietInk(),rtl,false,true);
        y+=40;
    }
}

static bool activateAdhan(const Hit &h,float x) {
    const int id=h.id;
    if(id==OpenAdhan){setPage(4);return true;}
    if(id==DailyVoices||id==FajrVoices) {
        if(audioPreview)stopSound();
        fajrChooser=id==FajrVoices;prefScroll=0;
    } else if(id==QuietFajr) {
        auto value=settings;value.fajrVoice.clear();saveAdhanChoice(value);
    } else if(id==BrowseSound) {
        wchar_t path[32768]{};
        OPENFILENAMEW dialog{sizeof(dialog)};dialog.hwndOwner=form;
        dialog.lpstrFilter=L"Audio (*.mp3;*.wav;*.m4a;*.ogg)\0*.mp3;*.wav;*.m4a;*.ogg\0\0";
        dialog.lpstrFile=path;dialog.nMaxFile=ARRAYSIZE(path);
        dialog.Flags=OFN_FILEMUSTEXIST|OFN_NOCHANGEDIR|OFN_DONTADDTORECENT;
        if(GetOpenFileNameW(&dialog)) {
            if(localAudioPath(path)) {
                auto value=settings;
                (fajrChooser?value.fajrWave:value.wave)=path;
                (fajrChooser?value.fajrVoice:value.voice)=L"file";
                if(audioPreview)stopSound();
                saveAdhanChoice(value);
            } else audioStatus=tr(L"Choose audio on a local drive.",L"اختر ملفًا صوتيًا من قرص محلي.");
        }
    } else if(id==FileSample)sampleVoice(adhanFile(fajrChooser),L"file");
    else if(id==VolumeSlider) {
        if(x>=0)updateAdhanVolume(h.rect,x,true);
        else return true;
    } else if((id>=VoicePick&&id<VoicePick+ARRAYSIZE(voices)) || (id>=VoiceSample&&id<VoiceSample+ARRAYSIZE(voices))) {
        const bool sample=id>=VoiceSample;
        const int index=id-(sample?VoiceSample:VoicePick);
        const auto &voice=voices[index];
        if(!voice.asset) {
            if(sample)sampleVoice(embeddedAdhan(),voice.id);
            else selectVoice(voice);
        } else {
            const auto path=cachedVoice(voice);
            if(path.empty())requestVoice(index,sample);
            else if(sample)sampleVoice(path,voice.id);
            else selectVoice(voice);
        }
    } else return false;
    repaintPreferences();
    return true;
}
