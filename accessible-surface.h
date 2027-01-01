struct AccessiblePart {
    int id,role,state;
    Box rect;
    std::wstring name,value;
};
class AccessibleSurface final : public IAccessible {
    ULONG refs=1;
    HWND window;
    std::vector<AccessiblePart> items;
    float factor;
    const AccessiblePart *get(VARIANT child) const {
        return child.vt==VT_I4&&child.lVal>0&&child.lVal<=items.size()?&items[child.lVal-1]:nullptr;
    }
    static HRESULT integer(VARIANT *result,LONG value) {VariantInit(result);result->vt=VT_I4;result->lVal=value;return S_OK;}
    static HRESULT str(BSTR *out,const std::wstring &value) {*out=SysAllocString(latinDigits(value).c_str());return *out?S_OK:E_OUTOFMEMORY;}
public:
    explicit AccessibleSurface(HWND target):window(target),factor(float(dpi)/96) {
        const int focus=GetFocus()==form||GetFocus()==prefEdit?prefFocus:0;
        if(target==form) {
            factor=prefScale;
            for(const auto &h:hits) {
                int role=ROLE_SYSTEM_PUSHBUTTON,state=h.disabled?STATE_SYSTEM_UNAVAILABLE:STATE_SYSTEM_FOCUSABLE;
                std::wstring value;
                switch(h.kind) {
                    case Part::Switch:role=ROLE_SYSTEM_CHECKBUTTON;if(readSwitch(h.id))state|=STATE_SYSTEM_CHECKED;break;
                    case Part::Field:role=ROLE_SYSTEM_TEXT;value=currentField(h.id);break;
                    case Part::Choice:role=ROLE_SYSTEM_COMBOBOX;state|=h.id==prefPopup?STATE_SYSTEM_EXPANDED:STATE_SYSTEM_COLLAPSED;break;
                    case Part::Number:role=ROLE_SYSTEM_SPINBUTTON;value=numberLabel(h.id);break;
                    case Part::Slider:role=ROLE_SYSTEM_SLIDER;value=std::to_wstring(shownVolume())+L"%";break;
                    case Part::Page:role=ROLE_SYSTEM_PAGETAB;if(h.id==Nav+prefPage)state|=STATE_SYSTEM_SELECTED;break;
                    case Part::Row:role=ROLE_SYSTEM_LISTITEM;if(pickedVoice(h.id))state|=STATE_SYSTEM_SELECTABLE|STATE_SYSTEM_SELECTED;break;
                    default:break;
                }
                if(h.id==BrowseSound && pickedVoice(h.id))state|=STATE_SYSTEM_SELECTED;
                if(h.id==focus)state|=STATE_SYSTEM_FOCUSED;
                items.push_back({h.id,role,state,h.rect,h.name,value});
            }
        } else if(target==card) {
            factor*=cardZoom;
            if(reminder.early)items.push_back({0,ROLE_SYSTEM_STATICTEXT,STATE_SYSTEM_READONLY,box(18,10,324,91),
                std::wstring(prayerTitle(reminder.prayer,reminder.at))+L" "+timeText(reminder.at),earlyCountdown(reminderNow())});
            for(int id:{going,later,stopAdhan})if((id!=later||cardHasLater()) &&
                (id!=stopAdhan||(!reminder.early&&prayerAudio())))
                items.push_back({id,ROLE_SYSTEM_PUSHBUTTON,0,cardButton(id),cardButtonText(id),{}});
        } else {
            if(target==panel)factor*=panelShrink;
            RECT r{};GetClientRect(window,&r);
            items.push_back({1,ROLE_SYSTEM_PUSHBUTTON,STATE_SYSTEM_FOCUSABLE|(target==panel&&panelGearFocus?STATE_SYSTEM_FOCUSED:0),target==panel?panelAction():box(0,0,r.right/factor,r.bottom/factor),
                target==panel?tr(L"Settings",L"الإعدادات"):widgetName,std::wstring(target==widget?widgetTime+L" "+countdown:L"")});
            if(target==panel) {
                prepareSky();
                for(int i=0;i<6;++i) {
                    const int state=STATE_SYSTEM_SELECTABLE|STATE_SYSTEM_FOCUSABLE|
                        (panelPick==i?STATE_SYSTEM_SELECTED:0)|(panelKeyboard==i?STATE_SYSTEM_FOCUSED:0);
                    items.push_back({i+2,ROLE_SYSTEM_LISTITEM,state,box(12,284+40.f*i,336,40),
                        std::wstring(names[settings.arabic][i])+L" "+timeText(skyPlot.times[i]),timeText(skyPlot.times[i])});
                }
            }
        }
    }
    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID iid,void **out) override {
        *out=nullptr;
        if(iid==IID_IUnknown||iid==IID_IDispatch||iid==IID_IAccessible){*out=static_cast<IAccessible *>(this);AddRef();return S_OK;}
        return E_NOINTERFACE;
    }
    ULONG STDMETHODCALLTYPE AddRef() override{return InterlockedIncrement(&refs);}
    ULONG STDMETHODCALLTYPE Release() override{const auto n=InterlockedDecrement(&refs);if(!n)delete this;return n;}
    HRESULT STDMETHODCALLTYPE GetTypeInfoCount(UINT *out) override{*out=0;return S_OK;}
    HRESULT STDMETHODCALLTYPE GetTypeInfo(UINT,LCID,ITypeInfo **) override{return E_NOTIMPL;}
    HRESULT STDMETHODCALLTYPE GetIDsOfNames(REFIID,LPOLESTR *,UINT,LCID,DISPID *) override{return DISP_E_UNKNOWNNAME;}
    HRESULT STDMETHODCALLTYPE Invoke(DISPID,REFIID,LCID,WORD,DISPPARAMS *,VARIANT *,EXCEPINFO *,UINT *) override{return DISP_E_MEMBERNOTFOUND;}
    HRESULT STDMETHODCALLTYPE get_accParent(IDispatch **out) override{*out=nullptr;return S_FALSE;}
    HRESULT STDMETHODCALLTYPE get_accChildCount(long *out) override{*out=long(items.size());return S_OK;}
    HRESULT STDMETHODCALLTYPE get_accChild(VARIANT,IDispatch **out) override{*out=nullptr;return S_FALSE;}
    HRESULT STDMETHODCALLTYPE get_accName(VARIANT v,BSTR *out) override{
        if(const auto h=get(v))return str(out,h->name);
        wchar_t name[128]{};GetWindowTextW(window,name,ARRAYSIZE(name));return str(out,name);
    }
    HRESULT STDMETHODCALLTYPE get_accValue(VARIANT v,BSTR *out) override{const auto h=get(v);return str(out,h?h->value:L"");}
    HRESULT STDMETHODCALLTYPE get_accDescription(VARIANT,BSTR *out) override{*out=nullptr;return S_FALSE;}
    HRESULT STDMETHODCALLTYPE get_accRole(VARIANT v,VARIANT *out) override{const auto h=get(v);return integer(out,h?h->role:ROLE_SYSTEM_PANE);}
    HRESULT STDMETHODCALLTYPE get_accState(VARIANT v,VARIANT *out) override{const auto h=get(v);return integer(out,h?h->state:0);}
    HRESULT STDMETHODCALLTYPE get_accHelp(VARIANT,BSTR *out) override{*out=nullptr;return S_FALSE;}
    HRESULT STDMETHODCALLTYPE get_accHelpTopic(BSTR *out,VARIANT,long *topic) override{*out=nullptr;*topic=0;return S_FALSE;}
    HRESULT STDMETHODCALLTYPE get_accKeyboardShortcut(VARIANT,BSTR *out) override{*out=nullptr;return S_FALSE;}
    HRESULT STDMETHODCALLTYPE get_accFocus(VARIANT *out) override{
        for(size_t i=0;i<items.size();++i)if(items[i].state&STATE_SYSTEM_FOCUSED)return integer(out,LONG(i+1));
        VariantInit(out);return S_FALSE;
    }
    HRESULT STDMETHODCALLTYPE get_accSelection(VARIANT *out) override{
        if(window==panel&&panelPick>=0)return integer(out,panelPick+2);
        VariantInit(out);return S_FALSE;
    }
    HRESULT STDMETHODCALLTYPE get_accDefaultAction(VARIANT v,BSTR *out) override{
        if(get(v))return str(out,tr(L"Activate",L"تفعيل"));*out=nullptr;return S_FALSE;
    }
    HRESULT STDMETHODCALLTYPE accSelect(long flags,VARIANT v) override{
        const auto h=get(v);if(!h||window!=form||!(flags&SELFLAG_TAKEFOCUS))return E_INVALIDARG;
        return PostMessageW(window,WM_APP+13,h->id,1)?S_OK:E_FAIL;
    }
    HRESULT STDMETHODCALLTYPE accLocation(long *x,long *y,long *width,long *height,VARIANT v) override {
        RECT r{};
        if(const auto h=get(v)) {
            POINT origin{LONG(h->rect.left*factor),LONG(h->rect.top*factor)};
            if(!ClientToScreen(window,&origin))return E_FAIL;
            *x=origin.x;*y=origin.y;*width=LONG((h->rect.right-h->rect.left)*factor);*height=LONG((h->rect.bottom-h->rect.top)*factor);
        } else {
            if(!GetWindowRect(window,&r))return E_FAIL;
            *x=r.left;*y=r.top;*width=r.right-r.left;*height=r.bottom-r.top;
        }
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE accNavigate(long dir,VARIANT from,VARIANT *out) override {
        VariantInit(out);
        const auto next=dir==NAVDIR_FIRSTCHILD?1:dir==NAVDIR_LASTCHILD?LONG(items.size()):
            from.vt==VT_I4&&dir==NAVDIR_NEXT?from.lVal+1:from.vt==VT_I4&&dir==NAVDIR_PREVIOUS?from.lVal-1:0;
        return next>0&&next<=items.size()?integer(out,next):S_FALSE;
    }
    HRESULT STDMETHODCALLTYPE accHitTest(long x,long y,VARIANT *out) override {
        POINT p{x,y};ScreenToClient(window,&p);
        for(size_t i=items.size();i>0;--i)if(inside(items[i-1].rect,p.x/factor,p.y/factor))return integer(out,LONG(i));
        return integer(out,CHILDID_SELF);
    }
    HRESULT STDMETHODCALLTYPE accDoDefaultAction(VARIANT v) override {
        const auto h=get(v);if(!h||h->state&STATE_SYSTEM_UNAVAILABLE)return E_INVALIDARG;
        const bool sent=window==form?PostMessageW(window,WM_APP+13,h->id,0):window==card?
            PostMessageW(window,WM_COMMAND,h->id,0):window==panel&&h->id>=2?
            PostMessageW(window,WM_APP+22,h->id-2,0):PostMessageW(host,WM_COMMAND,window==panel?settingsCmd:103,0);
        return sent?S_OK:E_FAIL;
    }
    HRESULT STDMETHODCALLTYPE put_accName(VARIANT,BSTR) override{return E_NOTIMPL;}
    HRESULT STDMETHODCALLTYPE put_accValue(VARIANT,BSTR) override{return E_NOTIMPL;}
};
static LRESULT surfaceAccessible(HWND hwnd,WPARAM w) {
    auto object=new AccessibleSurface(hwnd);
    const auto result=LresultFromObject(IID_IAccessible,w,object);
    object->Release();
    return result;
}
