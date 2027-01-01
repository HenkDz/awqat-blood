struct Method {
    const wchar_t *id, *en, *ar;
    double fajr, isha, interval;
    int noon = 0;
};

static constexpr Method methods[] = {
    {L"ALGERIA", L"Algerian Ministry", L"وزارة الشؤون الدينية الجزائرية", 18, 17, 0},
    {L"MWL", L"Muslim World League", L"رابطة العالم الإسلامي", 18, 17, 0, 1},
    {L"ISNA", L"ISNA (North America)", L"أمريكا الشمالية", 15, 15, 0, 1},
    {L"EGYPT", L"Egyptian General Authority", L"الهيئة المصرية العامة للمساحة", 19.5, 17.5, 0, 1},
    {L"KARACHI", L"University of Islamic Sciences, Karachi", L"جامعة العلوم الإسلامية بكراتشي", 18, 18, 0, 1},
    {L"MAKKAH", L"Umm al-Qura", L"أم القرى", 18.5, 0, 90},
    {L"KUWAIT", L"Kuwait", L"الكويت", 18, 17.5, 0},
};

struct Settings {
    std::wstring place, wave, zone, voice, fajrWave, fajrVoice;
    double lat = NAN, lon = NAN;
    int method = -1, rule = 0, ahead = 10, fridayAhead = 30, adjustments[6]{}, hijri = 0, theme = 0;
    bool mosque = true, hadith = true, flash = true;
    bool arabic = false, hanafi = false, notify = true, adhan = false;
    bool countdown = true, seconds = false, compact = false;
    int popupSize = 1, reminderSize = 1;
    int adhanVolume = 65;
    bool valid() const {
        return !place.empty() && lat >= -90 && lat <= 90 && lon >= -180 && lon <= 180 &&
            method >= 0 && method < ARRAYSIZE(methods);
    }
};

using Fields = std::map<std::wstring, std::wstring>;
static Settings settings;
static std::wstring configPath;

static int number(const std::wstring &s, int fallback, int min, int max) {
    wchar_t *end;
    const long value = wcstol(s.c_str(), &end, 10);
    return end != s.c_str() && !*end && value >= min && value <= max ? (int)value : fallback;
}

static double coordinate(const std::wstring &s) {
    wchar_t *end;
    double value = wcstod(s.c_str(), &end);
    return end != s.c_str() && !*end && std::isfinite(value) ? value : NAN;
}

static bool localAudioPath(const std::wstring &path) {
    if(path.empty())return true;
    if(path.size()<4 || path[1]!=L':' || path[2]!=L'\\' || path.find(L':',2)!=path.npos || path.find(L'"')!=path.npos ||
        GetDriveTypeW(path.substr(0,3).c_str())!=DRIVE_FIXED)return false;
    const auto extension=PathFindExtensionW(path.c_str());
    for(const auto allowed:{L".mp3",L".wav",L".m4a",L".ogg"})
        if(!_wcsicmp(extension,allowed))return true;
    return false;
}

static const wchar_t *adjustmentKeys[] = {L"Fajr", L"Shuruq", L"Dhuhr", L"Asr", L"Maghrib", L"Isha"};
static float popupZoom(int size) {
    constexpr float zoom[]={.86f,1.f,1.16f};
    return zoom[size];
}

static Settings fromFields(Fields fields, bool original) {
    Settings value;
    value.place = fields[original ? L"City" : L"Place"];
    value.lat = coordinate(fields[L"Latitude"]);
    value.lon = coordinate(fields[L"Longitude"]);
    if (original && value.lat == 0 && value.lon == 0) value.lat = value.lon = NAN;
    auto method = fields[original ? L"MethodString" : L"Method"];
    if (method.empty() && original) method = fields[L"Method2"];
    for (int i = 0; i < ARRAYSIZE(methods); ++i)
        if (!_wcsicmp(method.c_str(), methods[i].id)) value.method = i;
    value.arabic = fields[L"DisplayLanguage"] == L"ar";
    value.hanafi = !_wcsicmp(fields[L"School"].c_str(), L"Hanafi");
    value.ahead = number(fields[L"NotificationDistance"], 10, 0, 120);
    value.fridayAhead = number(fields[L"FridayReminder"], 30, 0, 120);
    value.mosque = _wcsicmp(fields[L"MosqueEncouragement"].c_str(), L"False") != 0;
    value.hadith = _wcsicmp(fields[L"ReminderHadith"].c_str(), L"False") != 0;
    value.flash = _wcsicmp(fields[L"ReminderFlash"].c_str(), L"False") != 0;
    value.notify = _wcsicmp(fields[L"Notify"].c_str(), L"False") != 0;
    value.countdown = _wcsicmp(fields[L"ShowCountdown"].c_str(), L"False") != 0;
    value.seconds = !_wcsicmp(fields[L"ShowSeconds"].c_str(), L"True");
    value.compact = !_wcsicmp(fields[L"UseCompactMode"].c_str(), L"True");
    value.popupSize = number(fields[L"PopupSize"],1,0,2);
    value.reminderSize = number(fields[L"ReminderSize"],1,0,2);
    value.rule = number(fields[L"HighLatitude"], 0, 0, 2);
    value.hijri = number(fields[L"HijriAdjustment"], 0, -3, 3);
    value.theme = fields[L"Theme"] == L"Dark" ? 2 : fields[L"Theme"] == L"Light" ? 1 : 0;
    value.zone = fields[L"TimeZone"];
    value.wave = fields[L"AdhanSoundFile"];
    if (!localAudioPath(value.wave)) value.wave.clear();
    value.voice=fields[L"AdhanVoice"];
    if(value.voice.empty()&&!value.wave.empty())value.voice=L"file";
    value.fajrVoice=fields[L"FajrAdhanVoice"];
    value.fajrWave=fields[L"FajrAdhanFile"];
    if(!localAudioPath(value.fajrWave))value.fajrWave.clear();
    value.adhanVolume=number(fields[L"AdhanVolume"],65,0,100);
    auto sound = fields[L"AdhanSound"];
    value.adhan = !sound.empty() && sound != L"None";
    for (int i = 0; i < 6; ++i)
        value.adjustments[i] = number(fields[L"Config_" + std::wstring(adjustmentKeys[i]) + L"_Adjustment"], 0, -60, 60);
    return value;
}

static std::wstring originalConfig() {
    wchar_t local[32768];
    if (!GetEnvironmentVariableW(L"LOCALAPPDATA", local, ARRAYSIZE(local))) return {};
    return std::wstring(local) +
        L"\\Packages\\Khiro.AwqatSalaatWinUI_343nwpyy1ep3t\\LocalCache\\Local\\Khiro"
        L"\\AwqatSalaat.WinUI_StrongName_uf1jzcvxhww2bzmdzeu0inhenflnkzp4\\4.0.0.0\\user.config";
}

static Fields readOriginal() {
    Fields fields;
    IStream *file = nullptr;
    IXmlReader *xml = nullptr;
    if (FAILED(SHCreateStreamOnFileEx(originalConfig().c_str(), STGM_READ | STGM_SHARE_DENY_NONE,
        FILE_ATTRIBUTE_NORMAL, FALSE, nullptr, &file))) return fields;
    if (SUCCEEDED(CreateXmlReader(__uuidof(IXmlReader), (void **)&xml, nullptr))) {
        xml->SetProperty(XmlReaderProperty_DtdProcessing, DtdProcessing_Prohibit);
        xml->SetInput(file);
        XmlNodeType type;
        std::wstring setting;
        bool inSettings = false, inValue = false;
        while (xml->Read(&type) == S_OK) {
            if (type == XmlNodeType_Element || type == XmlNodeType_EndElement) {
                const wchar_t *element;
                if (FAILED(xml->GetLocalName(&element, nullptr))) continue;
                const bool opening = type == XmlNodeType_Element;
                if (!wcscmp(element, L"AwqatSalaat.Properties.Settings")) inSettings = opening;
                if (!inSettings) continue;
                if (!wcscmp(element, L"setting")) {
                    setting.clear();
                    if (opening && xml->MoveToAttributeByName(L"name", nullptr) == S_OK) {
                        const wchar_t *name;
                        if (SUCCEEDED(xml->GetValue(&name, nullptr))) setting = name;
                        xml->MoveToElement();
                    }
                } else if (!wcscmp(element, L"value")) inValue = opening && !xml->IsEmptyElement();
            } else if (inValue && !setting.empty() && (type == XmlNodeType_Text || type == XmlNodeType_CDATA)) {
                const wchar_t *value;
                if (SUCCEEDED(xml->GetValue(&value, nullptr))) fields[setting] = value;
            }
        }
        xml->Release();
    }
    file->Release();
    return fields;
}

static Settings readSettings() {
    if (GetFileAttributesW(configPath.c_str()) == INVALID_FILE_ATTRIBUTES) return fromFields(readOriginal(), true);
    wchar_t buffer[16384];
    const DWORD length = GetPrivateProfileSectionW(L"Awqat", buffer, ARRAYSIZE(buffer), configPath.c_str());
    Fields fields;
    if (length >= ARRAYSIZE(buffer) - 2) return {};
    for (const wchar_t *row = buffer; *row; row += wcslen(row) + 1) {
        if (const auto separator = wcschr(row, L'=')) fields[std::wstring(row, separator)] = separator + 1;
    }
    return fromFields(fields, false);
}

static bool saveSettings(const Settings &value) {
    std::wstring content = L"\ufeff[Awqat]\r\n";
    const auto put = [&](const wchar_t *key, const std::wstring &text) {
        content += std::wstring(key) + L"=" + text + L"\r\n";
    };
    const auto flag = [&](const wchar_t *key, bool enabled) { put(key, enabled ? L"True" : L"False"); };
    wchar_t coordinates[64];
    put(L"Place", value.place);
    swprintf_s(coordinates, L"%.10f", value.lat);
    put(L"Latitude", coordinates);
    swprintf_s(coordinates, L"%.10f", value.lon);
    put(L"Longitude", coordinates);
    put(L"TimeZone", value.zone);
    put(L"Method", methods[value.method].id);
    put(L"School", value.hanafi ? L"Hanafi" : L"Standard");
    put(L"DisplayLanguage", value.arabic ? L"ar" : L"en");
    put(L"NotificationDistance", std::to_wstring(value.ahead));
    put(L"ReminderFlash", value.flash ? L"True" : L"False");
    put(L"FridayReminder", std::to_wstring(value.fridayAhead));
    flag(L"MosqueEncouragement", value.mosque);
    flag(L"ReminderHadith", value.hadith);
    put(L"HighLatitude", std::to_wstring(value.rule));
    put(L"HijriAdjustment", std::to_wstring(value.hijri));
    put(L"Theme", value.theme == 2 ? L"Dark" : value.theme == 1 ? L"Light" : L"Auto");
    flag(L"Notify", value.notify);
    flag(L"ShowCountdown", value.countdown);
    flag(L"ShowSeconds", value.seconds);
    flag(L"UseCompactMode", value.compact);
    put(L"PopupSize", std::to_wstring(value.popupSize));
    put(L"ReminderSize", std::to_wstring(value.reminderSize));
    put(L"AdhanSound", value.adhan ? L"File" : L"None");
    put(L"AdhanSoundFile", value.wave);
    put(L"AdhanVoice",value.voice);
    put(L"FajrAdhanVoice",value.fajrVoice);
    put(L"FajrAdhanFile",value.fajrWave);
    put(L"AdhanVolume",std::to_wstring(value.adhanVolume));
    for (int i = 0; i < 6; ++i)
        put((L"Config_" + std::wstring(adjustmentKeys[i]) + L"_Adjustment").c_str(), std::to_wstring(value.adjustments[i]));
    wchar_t placement[128]{};
    if(GetPrivateProfileStringW(L"Window",L"Placement",L"",placement,ARRAYSIZE(placement),configPath.c_str()))
        content+=L"\r\n[Window]\r\nPlacement="+std::wstring(placement)+L"\r\n";
    const auto temporary = configPath + L".tmp";
    HANDLE file = CreateFileW(temporary.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (file == INVALID_HANDLE_VALUE) return false;
    DWORD written = 0, bytes = DWORD(content.size() * sizeof(wchar_t));
    const bool okay = WriteFile(file, content.data(), bytes, &written, nullptr) && written == bytes && FlushFileBuffers(file);
    CloseHandle(file);
    if (okay && MoveFileExW(temporary.c_str(), configPath.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH))
        return true;
    DeleteFileW(temporary.c_str());
    return false;
}

static constexpr wchar_t runKey[] = L"Software\\Microsoft\\Windows\\CurrentVersion\\Run";
// The loader keeps the staging name after an in-app update renames the image.
static std::wstring processImage(HANDLE process) {
    std::wstring path(32768, L'\0');
    DWORD size = DWORD(path.size());
    if (!QueryFullProcessImageNameW(process, 0, path.data(), &size)) return {};
    path.resize(size);
    return path;
}

static bool startup(bool change = false, bool enabled = false, LPCWSTR keyPath = runKey) {
    HKEY key;
    if (RegOpenKeyExW(HKEY_CURRENT_USER, keyPath, 0, change ? KEY_SET_VALUE : KEY_QUERY_VALUE, &key) != ERROR_SUCCESS)
        return false;
    LONG status;
    if (!change) status = RegQueryValueExW(key, L"AwqatBlood", nullptr, nullptr, nullptr, nullptr);
    else if (!enabled) {
        status = RegDeleteValueW(key, L"AwqatBlood");
        if (status == ERROR_FILE_NOT_FOUND) status = ERROR_SUCCESS;
    } else {
        const auto path = processImage(GetCurrentProcess());
        if (!path.empty()) {
            const auto command = L"\"" + path + L"\"";
            status = RegSetValueExW(key, L"AwqatBlood", 0, REG_SZ, (const BYTE *)command.c_str(),
                DWORD((command.size() + 1) * sizeof(wchar_t)));
        } else status = ERROR_INSUFFICIENT_BUFFER;
    }
    RegCloseKey(key);
    return status == ERROR_SUCCESS;
}
