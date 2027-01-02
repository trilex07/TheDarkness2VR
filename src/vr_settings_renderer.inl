// A separate compositor quad: no edits to native menu geometry, eye caches,
// shaders or device state. API ownership follows hello_xr's acquire/wait/release
// contract. The hit-test surface is exactly the pose/size/rect submitted below.
struct VrSettingsRenderer {
    XrSession session=XR_NULL_HANDLE;
    XrSwapchain chain=XR_NULL_HANDLE;
    std::vector<XrSwapchainImageD3D11KHR> images;
    uint32_t index=0,maxLayers=0;
    bool acquired=false,waited=false,publishable=false;
    bool pending=false;
    uint64_t revision=0;
    std::vector<uint64_t> imageRevision;
    int drawnMode=-1,drawnX=-1,drawnY=-1;
    int drawnToggleKey=-1;
    uint64_t drawnPreferences=0;bool drawnEntry=false;
    const char* drawnTracking=nullptr;
    bool drawnPointer=false;
    HDC dc=nullptr;
    HBITMAP bitmap=nullptr;
    HFONT font=nullptr,smallFont=nullptr;
    HGDIOBJ oldBitmap=nullptr,oldFont=nullptr;
    void* pixels=nullptr;
    void Reset() {
        if(chain && XR_FAILED(xrDestroySwapchain(chain)))return;
        chain=XR_NULL_HANDLE;session=XR_NULL_HANDLE;images.clear();maxLayers=0;
        acquired=waited=publishable=pending=false;
        revision=0;imageRevision.clear();drawnMode=-1;
        if(dc && oldFont && oldFont!=HGDI_ERROR)SelectObject(dc,oldFont);
        if(dc && oldBitmap && oldBitmap!=HGDI_ERROR)SelectObject(dc,oldBitmap);
        if(font)DeleteObject(font);
        if(smallFont)DeleteObject(smallFont);
        if(bitmap)DeleteObject(bitmap);
        if(dc)DeleteDC(dc);
        dc=nullptr;bitmap=nullptr;font=smallFont=nullptr;oldBitmap=oldFont=nullptr;pixels=nullptr;
    }
    bool Ensure() {
        if(session!=g_xrSession)Reset();
        if(chain && session==g_xrSession && dc && pixels)return true;
        if(chain)return false;
        XrSystemProperties system{XR_TYPE_SYSTEM_PROPERTIES};
        if(xrGetSystemProperties(g_xrInstance,g_xrSystem,&system)!=XR_SUCCESS ||
           system.graphicsProperties.maxLayerCount<2)return false;
        maxLayers=system.graphicsProperties.maxLayerCount;
        uint32_t count=0;
        if(xrEnumerateSwapchainFormats(g_xrSession,0,&count,nullptr)!=XR_SUCCESS || !count || count>1024)return false;
        std::vector<int64_t> formats(count);
        if(xrEnumerateSwapchainFormats(g_xrSession,count,&count,formats.data())!=XR_SUCCESS)return false;
        int64_t format=0;
        for(auto candidate:{DXGI_FORMAT_B8G8R8A8_UNORM_SRGB,DXGI_FORMAT_B8G8R8A8_UNORM})
            if(!format && std::find(formats.begin(),formats.end(),int64_t(candidate))!=formats.end())format=candidate;
        if(!format)return false;
        XrSwapchainCreateInfo ci{XR_TYPE_SWAPCHAIN_CREATE_INFO};
        ci.usageFlags=XR_SWAPCHAIN_USAGE_TRANSFER_DST_BIT | XR_SWAPCHAIN_USAGE_COLOR_ATTACHMENT_BIT;
        ci.format=format;ci.width=d2vr_settings::Width;ci.height=d2vr_settings::Height;
        ci.sampleCount=ci.faceCount=ci.arraySize=ci.mipCount=1;
        if(xrCreateSwapchain(g_xrSession,&ci,&chain)!=XR_SUCCESS){chain=XR_NULL_HANDLE;return false;}
        session=g_xrSession;
        if(xrEnumerateSwapchainImages(chain,0,&count,nullptr)!=XR_SUCCESS || !count || count>64){Reset();return false;}
        images.assign(count,{XR_TYPE_SWAPCHAIN_IMAGE_D3D11_KHR});
        if(xrEnumerateSwapchainImages(chain,count,&count,
           reinterpret_cast<XrSwapchainImageBaseHeader*>(images.data()))!=XR_SUCCESS){Reset();return false;}
        imageRevision.assign(images.size(),0);
        dc=CreateCompatibleDC(nullptr);
        BITMAPINFO info{};info.bmiHeader.biSize=sizeof(BITMAPINFOHEADER);
        info.bmiHeader.biWidth=d2vr_settings::Width;info.bmiHeader.biHeight=-d2vr_settings::Height;
        info.bmiHeader.biPlanes=1;info.bmiHeader.biBitCount=32;info.bmiHeader.biCompression=BI_RGB;
        if(dc)bitmap=CreateDIBSection(dc,&info,DIB_RGB_COLORS,&pixels,nullptr,0);
        font=CreateFontW(-23,0,0,0,FW_NORMAL,FALSE,FALSE,FALSE,DEFAULT_CHARSET,
            OUT_DEFAULT_PRECIS,CLIP_DEFAULT_PRECIS,ANTIALIASED_QUALITY,DEFAULT_PITCH,L"Segoe UI");
        smallFont=CreateFontW(-15,0,0,0,FW_NORMAL,FALSE,FALSE,FALSE,DEFAULT_CHARSET,
            OUT_DEFAULT_PRECIS,CLIP_DEFAULT_PRECIS,ANTIALIASED_QUALITY,DEFAULT_PITCH,L"Segoe UI");
        if(!dc || !bitmap || !pixels || !font || !smallFont){Reset();return false;}
        oldBitmap=SelectObject(dc,bitmap);oldFont=SelectObject(dc,font);
        if(!oldBitmap || oldBitmap==HGDI_ERROR || !oldFont || oldFont==HGDI_ERROR){Reset();return false;}
        SetBkMode(dc,TRANSPARENT);return true;
    }
    bool Fill(d2vr_settings::Rect r,COLORREF color) {
        RECT box{r.x,r.y,r.x+r.w,r.y+r.h};auto brush=CreateSolidBrush(color);
        if(!brush)return false;
        const bool ok=FillRect(dc,&box,brush)!=0;DeleteObject(brush);return ok;
    }
    bool Text(int x,int y,const wchar_t* text) {
        SetTextColor(dc,RGB(240,245,250));return TextOutW(dc,x,y,text,int(wcslen(text)))!=0;
    }
    bool SmallText(int x,int y,const wchar_t* text) {
        const auto old=SelectObject(dc,smallFont);
        if(!old || old==HGDI_ERROR)return false;
        const bool ok=Text(x,y,text);SelectObject(dc,old);return ok;
    }
    static const wchar_t* ThrowHint(const d2vr_settings::Preferences& o) {
        const auto tr=[&](const wchar_t* pl,const wchar_t* en){return o.polishText?pl:en;};
        if(!o.throwShortcutsConfigured)
            return tr(L"Rzut klikni\u0119ciem i przyciskiem niedost\u0119pny w tym profilu lub wersji.",L"Tap and button throws are off in this build or profile.");
        if(o.tentacleButtonThrow)
            return tr(L"Rzut przyciskiem: celuj kontrolerem wolnej r\u0119ki.",L"Button throw: aim with the off-hand controller.");
        if(o.tentacleTapThrow) {
            if(o.gazeForThrow && o.gazeForGrab && !o.tentacleControllerGuide)
                return tr(L"Rzut po klikni\u0119ciu: wzrok, bez sygna\u0142u kontroler.",L"Tap throw: gaze when available, otherwise controller.");
            return tr(L"Rzut po klikni\u0119ciu: celuj kontrolerem.",L"Tap throw: aim with the controller.");
        }
        if(o.throwStyle==txvr::interaction::ThrowMode::Motion)
            return tr(L"Rzut przedmiotem: liczy si\u0119 kierunek zamachu.",L"Object throw: swing in the intended direction.");
        if(o.gazeForThrow)
            return o.headFallback?
                tr(L"Rzut: wzrok, bez sygna\u0142u kierunek g\u0142owy.",L"Throw: gaze when available, otherwise head direction."):
                tr(L"Rzut: wzrok, bez sygna\u0142u kontroler.",L"Throw: gaze when available, otherwise controller.");
        return o.headFallback?
            tr(L"Rzut: celuj ruchem g\u0142owy.",L"Throw: aim with your head."):
            tr(L"Rzut: celuj kontrolerem.",L"Throw: aim with the controller.");
    }
    bool Draw() {
        using namespace d2vr_settings;
        const auto& options=g_vrSettings.Options();
        auto tr=[&](const wchar_t* pl,const wchar_t* en){return options.polishText?pl:en;};
        const auto& pointer=g_vrSettings.Pointer();
        const int px=pointer.visible?std::clamp(pointer.hit.x,0,Width-1):-1;
        const int py=pointer.visible?std::clamp(pointer.hit.y,0,Height-1):-1;
        const bool entry=g_vrSettings.Entry();
        if(revision && drawnTracking==txeye::status() && drawnPreferences==options.revision && drawnEntry==entry &&
           drawnPointer==pointer.visible && drawnX==px && drawnY==py)return true;
        if(!Fill({0,0,Width,Height},RGB(19,12,25)))return false;
        // Torn ink along the outer edges, clear of the text and pointer.
        for(int i=0;i<Width;i+=8){
            int h=2+((i/8*17)%6);
            Fill({i,0,8,h},RGB(167,27,54));
            Fill({Width-i-8,Height-h,8,h},RGB(89,36,103));
        }
        auto button=[&](Rect r,const wchar_t* name,bool selected=false) {
            const bool hover=pointer.visible && r.Contains(px,py);
            if(!Fill(r,hover?RGB(140,24,55):selected?RGB(85,36,100):RGB(45,28,50)))return false;
            Fill({r.x,r.y,hover?6:3,r.h},hover?RGB(255,215,141):selected?RGB(218,141,255):RGB(156,35,59));
            SIZE size{};
            if(!GetTextExtentPoint32W(dc,name,int(wcslen(name)),&size))return false;
            if(size.cx>r.w-16)return SmallText(r.x+8,r.y+(r.h-16)/2,name);
            return Text(r.x+12,r.y+(r.h-24)/2,name);
        };
        if(entry) {
            if(!Text(210,24,L"VR settings"))return false;
        } else if(options.asking && options.offer) {
            const auto layout=*options.offer;
            if(!Text(24,18,tr(L"Profil Trilex VR",L"Trilex VR profile")) ||
               !Text(24,76,tr(L"U\u017cy\u0107 sterowania z tego komputera?",L"Use the controls saved on this PC?")) ||
               !Text(24,132,layout.left?tr(L"R\u0119ka dominuj\u0105ca: lewa",L"Dominant hand: left"):tr(L"R\u0119ka dominuj\u0105ca: prawa",L"Dominant hand: right")) ||
               !Text(24,171,layout.swap?tr(L"Ga\u0142ki: zamienione",L"Sticks: swapped"):tr(L"Ga\u0142ki: standardowe",L"Sticks: standard")) ||
               !button(UseControls,tr(L"Tak, wczytaj",L"Yes, use profile")) ||
               !button(KeepControls,tr(L"Nie, zostaw obecne",L"No, keep current")) ||
               !SmallText(24,310,options.offerFailed?
                   tr(L"B\u0142\u0105d zapisu INI. Spr\u00f3buj ponownie.",L"Could not save the INI. Try again."):
                   tr(L"Pu\u015b\u0107 przyciski i ga\u0142ki, aby zmieni\u0107 sterowanie.",L"Release buttons and sticks to apply the change.")))return false;
        } else if(options.page==12) {
            using Share=Preferences::Share;
            const auto state=options.share;
            const auto message=options.failed?tr(L"Sprawd\u017a kalibracj\u0119 i zapis pliku.",L"Check your calibration and file permissions."):
                state==Share::Controls?tr(L"Zapisano sterowanie na tym komputerze.",L"Controls saved on this PC."):
                state==Share::Loaded?tr(L"Wczytano sterowanie.",L"Controls loaded."):
                state==Share::NoControls?tr(L"Brak poprawnego profilu sterowania.",L"No valid control profile found.") :
                state==Share::Missing?tr(L"Brak aktualnych danych wzroku.",L"No fresh gaze data."):
                state==Share::Unknown?tr(L"Nie rozpoznano modelu gogli.",L"Headset model not recognized."):
                state==Share::Saved?tr(L"Skopiowano. Uruchom ponownie pozosta\u0142e gry.",L"Copied. Restart the other games."):
                state==Share::Reset?tr(L"Wyzerowano wsp\u00f3ln\u0105 korekt\u0119.",L"Shared correction cleared."):
                tr(L"Kopiuj przywraca profil z zapisanej kalibracji tej gry.",L"Copy restores the profile from this game's saved calibration.");
            if(!Text(24,18,tr(L"Profil Trilex VR",L"Trilex VR profile")) ||
               !button(FitBack,tr(L"Powr\u00f3t",L"Back")) ||
               !SmallText(24,81,tr(L"Kalibracja automatycznie zapisuje korekt\u0119 wzroku.",L"Calibration automatically saves your eye tracking correction.")) ||
               !SmallText(24,103,tr(L"Sterowanie zapisz osobno przyciskiem poni\u017cej.",L"Save your control layout separately with the button below.")) ||
               !button(ShareControlsRect,tr(L"Zapisz sterowanie",L"Save controls")) ||
               !button(LoadControlsRect,tr(L"Wczytaj sterowanie",L"Load controls")) ||
               !button(ShareSave,tr(L"Kopiuj korekt\u0119",L"Copy correction")) ||
               !button(ShareClear,tr(L"Zeruj korekt\u0119 wzroku",L"Clear shared gaze")) ||
               !SmallText(24,277,message) ||
               !SmallText(24,318,tr(L"Zapis lokalny. Inne gry zapytaj\u0105 przed importem.",L"Saved on this PC. Other games ask before importing.")))return false;
        } else if(options.page==11) {
            using namespace txvr;
            const auto active=options.profiles.active;
            const bool modified=options.profiles.modified(options);
            if(!Text(24,18,tr(L"Profile rozgrywki",L"Gameplay profiles")) ||
               !button(FitBack,tr(L"Powr\u00f3t",L"Back")) ||
               (modified && !button(ProfileResetRect,tr(L"Reset profilu",L"Reset profile"))))return false;
            const wchar_t* names[]={tr(L"W\u0142asny",L"Custom"),tr(L"Zr\u0119czno\u015bciowy",L"Arcade"),
                tr(L"Hybrydowy",L"Hybrid"),tr(L"Symulacja",L"Simulation")};
            for(unsigned i=0;i<4;++i)if(!button(TabRect(i),names[i],unsigned(active)==i))return false;
            const wchar_t* reloads[]={tr(L"Prze\u0142adowanie: przycisk",L"Reload: Button"),
                tr(L"Prze\u0142adowanie: uproszczone",L"Reload: Assisted"),tr(L"Prze\u0142adowanie: r\u0119czne",L"Reload: Manual")};
            const wchar_t* belts[]={tr(L"Kabury: wy\u0142.",L"Holsters: Off"),tr(L"Kabury: na stoj\u0105co",L"Holsters: Standing"),
                tr(L"Kabury: na siedz\u0105co",L"Holsters: Seated")};
            const wchar_t* throws[]={tr(L"Rzut: domy\u015blny",L"Throw: Default"),tr(L"Rzut: celowanie",L"Throw: Aim"),
                tr(L"Rzut: ruch r\u0119ki",L"Throw: Swing")};
            const wchar_t* watch[]={tr(L"Zegarek: wy\u0142.",L"Wrist HUD: Off"),tr(L"Zegarek: lewy",L"Wrist HUD: Left"),
                tr(L"Zegarek: prawy",L"Wrist HUD: Right")};
            const wchar_t* fields[]={reloads[unsigned(options.physicalReload)],belts[unsigned(options.holsters)],
                options.reachGrab?tr(L"Chwyt: gest",L"Grab: Reach"):tr(L"Chwyt: przycisk",L"Grab: Button"),
                throws[unsigned(options.throwStyle)],options.fingerCurl?tr(L"Palce: kontrolery",L"Fingers: Controllers"):
                tr(L"Palce: gra",L"Fingers: Game"),watch[unsigned(options.wrist)]};
            for(unsigned i=0;i<6;++i)if(!button(ProfileField(i),fields[i]))return false;
            if(!SmallText(24,300,options.failed?tr(L"B\u0142\u0105d zapisu. Zachowano poprzednie opcje.",L"Save failed. Previous settings kept."):
                tr(L"Ka\u017cdy profil zapami\u0119tuje zmiany osobno.",L"Each profile remembers its own changes.")) ||
               !SmallText(24,325,tr(L"R\u0119ka i grafika s\u0105 wsp\u00f3lne dla profili gry.",L"Hand and video settings apply to all presets.")) ||
               !button(ProfileShareRect,tr(L"Inne mody",L"Other mods")))return false;
        } else if(options.page==10) {
            using Side=txvr::wrist::Side;
            if(!Text(24,18,tr(L"HUD na nadgarstku",L"Wrist HUD")) ||
               !button(FitBack,tr(L"Powr\u00f3t",L"Back")) ||
               !button(WristToggle,options.wrist==Side::Left?tr(L"Lewy nadgarstek",L"Left wrist"):
                    options.wrist==Side::Right?tr(L"Prawy nadgarstek",L"Right wrist"):tr(L"Wy\u0142\u0105czony",L"Off"),options.wrist!=Side::Off) ||
               !SmallText(24,142,tr(L"Unie\u015b d\u0142o\u0144 i obr\u00f3\u0107 jej grzbiet",L"Raise your hand and turn the back")) ||
               !SmallText(24,163,tr(L"w stron\u0119 twarzy. Sp\u00f3jrz na zegarek.",L"of your wrist toward your face.")) ||
               !SmallText(24,202,tr(L"Krzy\u017c: punkty zdrowia",L"Cross: health points")) ||
               !SmallText(24,226,tr(L"Jeden nab\u00f3j: bro\u0144 g\u0142\u00f3wna",L"One bullet: primary weapon")) ||
               !SmallText(24,250,tr(L"Dwa naboje: druga bro\u0144",L"Two bullets: secondary weapon")) ||
               !SmallText(24,274,tr(L"Magazynek / zapas amunicji",L"Magazine / reserve")) ||
               !SmallText(24,317,options.failed?tr(L"B\u0142\u0105d zapisu",L"Could not save settings"):
                    tr(L"Podgl\u0105d z przyk\u0142adowymi danymi",L"Preview with sample values")))return false;
        } else if(options.page==9) {
            using Style=txvr::interaction::ThrowMode;
            const auto style=options.throwStyle;
            if(!Text(24,18,tr(L"Rzucanie przedmiotami",L"Throwing objects")) || !button(FitBack,tr(L"Powr\u00f3t",L"Back")) ||
               !button(HolsterToggle,style==Style::Motion?tr(L"Kierunek: ruch r\u0119ki",L"Direction: Swing"):
                   style==Style::Aim?tr(L"Kierunek: celowanie",L"Direction: Aim"):tr(L"Kierunek: domy\u015blny",L"Direction: Default"),style!=Style::Game) ||
               !button(ReachToggle,options.reachGrab?tr(L"Chwyt: wyci\u0105gnij r\u0119k\u0119",L"Grab: Reach"):
                   tr(L"Chwyt: przycisk",L"Grab: Grip button"),options.reachGrab) ||
               !SmallText(24,174,options.reachGrab?
                   tr(L"Przytrzymaj chwyt i wysu\u0144 d\u0142o\u0144 o 12 cm do przodu w ci\u0105gu sekundy.",L"Hold grip and reach 12 cm forward within one second."):
                   tr(L"Naci\u015bnij chwyt, aby z\u0142apa\u0107 przedmiot mack\u0105.",L"Press grip to grab an object with the tentacle.")) ||
               !SmallText(24,198,tr(L"Pu\u015b\u0107 chwyt. Aby rzuci\u0107, wci\u015bnij ponownie, wykonaj zamach i pu\u015b\u0107.",L"Let go. To throw, grip again, swing and release.")) ||
               !SmallText(24,228,tr(L"Domy\u015blny: obecne wspomaganie. Celowanie: kierunek przy puszczeniu.",L"Default uses your current assist. Aim uses your aim at release.")) ||
               !SmallText(24,252,tr(L"Ruch r\u0119ki: rzut zgodnie z kierunkiem zamachu.",L"Swing follows the direction of your hand movement.")) ||
               !SmallText(24,276,tr(L"Celowanie i ruch r\u0119ki wy\u0142\u0105czaj\u0105 przyci\u0105ganie do celu.",L"Aim and Swing disable automatic target selection.")) ||
               !SmallText(24,316,options.failed?tr(L"B\u0142\u0105d zapisu",L"Could not save settings"):
                   tr(L"Kierunek dotyczy tylko rzutu przedmiotem z zamachu.",L"Direction applies only to objects thrown with a swing.")))return false;
        } else if(options.page==8) {
            using Mode=txvr::reload::Mode;
            const auto mode=options.physicalReload;
            if(!Text(24,18,tr(L"Prze\u0142adowanie",L"Physical reload")) || !button(FitBack,tr(L"Powr\u00f3t",L"Back")) ||
               !button(HolsterToggle,mode==Mode::Manual?tr(L"Tryb: r\u0119czny",L"Mode: Manual"):
                   mode==Mode::Assisted?tr(L"Tryb: uproszczony",L"Mode: Assisted"):tr(L"Tryb: wy\u0142\u0105czone",L"Mode: Off"),mode!=Mode::Off) ||
               !SmallText(24,128,tr(L"U\u017cyj wolnej r\u0119ki. Pu\u015b\u0107 spusty i przyciski chwytu.",L"Use your free hand. Release both triggers and grips.")) ||
               !SmallText(24,154,tr(L"1. R\u0119czny: dotknij do\u0142u magazynka i poci\u0105gnij w d\u00f3\u0142 o 10 cm.",L"1. Manual: touch the magazine base and pull down 10 cm.")) ||
               !SmallText(24,180,tr(L"2. Zatrzymaj d\u0142o\u0144 przy pasie po swojej stronie. Wsu\u0144 magazynek od do\u0142u.",L"2. Pause at your belt on the free side. Insert from below.")) ||
               !SmallText(24,206,tr(L"3. R\u0119czny, pusta bro\u0144: cofnij zamek lub cz\u00f3\u0142enko o 9 cm.",L"3. Manual, empty gun: pull the slide or pump back 9 cm.")) ||
               !SmallText(24,232,tr(L"Strzelba z magazynkiem rurowym: pomi\u0144 krok 1.",L"Tube-fed shotgun: skip step 1.")) ||
               !SmallText(24,258,tr(L"Tryb uproszczony: tylko krok 2. Przycisk nadal dzia\u0142a.",L"Assisted mode uses step 2 only. The reload button still works.")) ||
               !SmallText(24,313,options.failed?tr(L"B\u0142\u0105d zapisu",L"Could not save settings"):
                   tr(L"Wymaga aktywnego ko\u0142a broni i jednej broni w d\u0142oni.",L"Requires the weapon wheel and a single equipped firearm.")))return false;
        } else if(options.page==7) {
            using Mode=txvr::holsters::Mode;
            const auto layout=options.holsters;
            if(!Text(24,18,tr(L"Kabury",L"Holsters")) || !button(FitBack,tr(L"Powr\u00f3t",L"Back")) ||
               !button(HolsterToggle,layout==Mode::Standing?tr(L"Tryb: na stoj\u0105co",L"Mode: Standing"):
                   layout==Mode::Seated?tr(L"Tryb: na siedz\u0105co",L"Mode: Seated"):tr(L"Tryb: wy\u0142\u0105czone",L"Mode: Off"),layout!=Mode::Off) ||
               !Text(24,128,tr(L"Si\u0119gnij g\u0142\u00f3wn\u0105 r\u0119k\u0105 bez wciskania przycisk\u00f3w.",L"Reach with your primary hand. No buttons needed.")) ||
               !Text(24,161,tr(L"Odczekaj 0,2 s i wysu\u0144 r\u0119k\u0119 w prz\u00f3d o 18 cm.",L"Pause for 0.2 s, then pull forward 18 cm.")) ||
               !SmallText(24,211,tr(L"Biodro po stronie broni: pistolet 1. Drugie biodro: pistolet 2.",L"Primary hip: pistol 1. Opposite hip: pistol 2.")) ||
               !SmallText(24,239,tr(L"Bark po stronie broni: d\u0142uga bro\u0144. Drugi bark: dwa pistolety.",L"Primary shoulder: long gun. Opposite shoulder: dual pistols.")) ||
               !SmallText(24,268,tr(L"Na siedz\u0105co kabury przy biodrach s\u0105 wy\u017cej i bli\u017cej przodu.",L"Seated mode moves both hip slots higher and forward.")) ||
               !SmallText(24,316,options.failed?tr(L"B\u0142\u0105d zapisu",L"Could not save settings"):
                   tr(L"Dzia\u0142a z aktywnym ko\u0142em broni.",L"Requires the weapon wheel to be enabled.")))return false;
        } else if(options.page==6) {
            if(!button(FitRole,options.fitRole?tr(L"R\u0119ka: g\u0142\u00f3wna  /  zmie\u0144",L"Hand: primary  /  switch"):
                    tr(L"R\u0119ka: druga  /  zmie\u0144",L"Hand: secondary  /  switch"),true) ||
               !button(FitReset,tr(L"Zeruj obie",L"Reset both")) ||
               !button(FitBack,tr(L"Powr\u00f3t",L"Back")))return false;
            const auto& t=options.fit.role[options.fitRole];
            const int values[]={t.right,t.up,t.forward,t.pitch,t.yaw,options.fit.support};
            const wchar_t* labels[]={tr(L"W prawo",L"Right"),tr(L"W g\u00f3r\u0119",L"Up"),tr(L"Do przodu",L"Forward"),
                tr(L"Lufa w g\u00f3r\u0119",L"Muzzle up"),tr(L"Lufa w prawo",L"Muzzle right"),
                tr(L"Wp\u0142yw drugiej r\u0119ki",L"Support hand influence")};
            for(unsigned row=0;row<6;++row) {
                const auto left=FitStep(row,false);
                wchar_t text[88];
                swprintf_s(text,row==5?L"%s: %d%%":row<3?L"%s: %+d cm":L"%s: %+d\u00b0",labels[row],values[row]);
                if(!button(left,L"    -") || !button(FitStep(row,true),L"    +") || !Text(135,left.y+5,text))return false;
            }
            if(!button(FingerToggle,options.fingerCurl?tr(L"Palce: kontrolery",L"Fingers: Controllers"):
                    tr(L"Palce: gra",L"Fingers: Game"),options.fingerCurl) ||
               !SmallText(276,318,options.failed?tr(L"B\u0142\u0105d zapisu",L"Could not save settings"):
                    tr(L"Wolna d\u0142o\u0144: spust zgina palec wskazuj\u0105cy.",L"Free hand: trigger curls the index finger.")) ||
               !SmallText(276,337,tr(L"Chwyt zgina trzy pozosta\u0142e palce.",L"Grip curls the other three fingers.")))return false;
        } else if(options.page==5) {
            wchar_t message[120]{};
            swprintf_s(message,tr(L"%u/5  Patrz na punkt i kliknij go kontrolerem.",L"%u/5  Look at the dot and click it with your controller."),options.calibration.count+1);
            const auto r=PointRect(options.calibration.count);
            if(!Text(24,12,message) || !button(CancelRect,tr(L"Anuluj",L"Cancel")) ||
               !Fill(r,RGB(80,30,87)) || !Fill({r.x+22,r.y+22,10,10},RGB(255,235,96)))return false;
            if(options.feedback==Preferences::Feedback::Retry &&
                !SmallText(24,322,tr(L"Brak stabilnego odczytu. Kliknij ponownie.",L"No stable reading. Try this point again.")))return false;
        } else {
            if(!button(AimRect,tr(L"Celownik",L"Aim / Gaze"),options.page==4))return false;
            if(!button(VestRect,trilex_vest::label(),trilex_vest::get()!=0)||
               !(options.page==4?button(WristEntry,tr(L"Nadgarstek",L"Wrist HUD")):button(WristEntry,tr(L"Profile VR",L"VR profiles"))))return false;
            const wchar_t* tabs[]={tr(L"Obraz",L"Video"),tr(L"J\u0119zyk",L"Language"),
                tr(L"Sterowanie",L"Controls"),tr(L"Optymalizacja",L"Optimization")};
            for(unsigned i=0;i<4;++i)if(!button(TabRect(i),tabs[i],options.page==i))return false;
            wchar_t label[160]{};
            if(options.page==0) {
                if(!button(OptSettingRect(0),options.nis?tr(L"NIS: W\u0141.",L"NIS: ON"):tr(L"NIS: WY\u0141.",L"NIS: OFF")))return false;
                swprintf_s(label,tr(L"-   Ostro\u015b\u0107 NIS: %u%%                         +",L"-   NIS sharpness: %u%%                         +"),options.nisPercent);
                if(!button(OptSettingRect(1),label))return false;
                swprintf_s(label,tr(L"Rozdzielczo\u015b\u0107: %u%%",L"Resolution: %u%%"),options.supersample);
                const int knob=252+int(options.supersample-50)*348/150;
                if(!button(OptSettingRect(2),label) || !Fill({252,207,348,4},RGB(112,132,147)) ||
                   !Fill({252,207,knob-252+1,4},RGB(248,95,128)) ||
                   !Fill({knob-4,197,8,24},RGB(244,251,255)))return false;
                if(options.screenHeight)swprintf_s(label,tr(L"Wysoko\u015b\u0107 ekranu: %+d cm",L"Screen height: %+d cm"),options.screenHeight);
                else swprintf_s(label,tr(L"Wysoko\u015b\u0107 ekranu: oczy",L"Screen height: eye level"));
                if(!button(ScreenRect(false),label))return false;
                swprintf_s(label,tr(L"Odleg\u0142o\u015b\u0107: %u.%u m",L"Screen distance: %u.%u m"),options.screenDistance/100,options.screenDistance/10%10);
                if(!button(ScreenRect(true),label))return false;
            } else if(options.page==1) {
                if(!button(SettingRect(0),options.polishVoice?tr(L"[x] Polski dubbing",L"[x] Polish voice"):tr(L"[ ] Polski dubbing",L"[ ] Polish voice")) ||
                   !button(SettingRect(1),options.polishText?tr(L"[x] Polski tekst gry i menu VR",L"[x] Polish game text and VR menu"):tr(L"[ ] Polski tekst gry i menu VR",L"[ ] Polish game text and VR menu")) ||
                   !Text(28,222,tr(L"J\u0119zyk i rozdzielczo\u015b\u0107: po restarcie gry.",L"Game language / resolution: restart game.")))return false;
            } else if(options.page==2) {
                // Names follow the saved choice: which controller now has the
                // off-hand grip, the weapon grip and each stick.
                const bool lh=options.leftHanded,ss=options.swapSticks;
                const auto keys=[&](bool right){return txvr::hints::legend(options.pads[right],right,options.polishText);};
                const wchar_t *offGrip=keys(lh).grip,*gunGrip=keys(!lh).grip,*moveClick=keys(ss).click;
                wchar_t faces[64]{};
                if(options.pads[0]==txvr::hints::Family::Generic || options.pads[1]==txvr::hints::Family::Generic)
                    wcscpy_s(faces,tr(L"przyciski",L"face buttons"));
                else swprintf_s(faces,L"%s / %s",txvr::hints::facePair(options.pads[!lh],!lh,options.polishText),
                    txvr::hints::facePair(options.pads[lh],lh,options.polishText));
                const auto text=[&](const wchar_t* format,const wchar_t* a,const wchar_t* b) {
                    swprintf_s(label,format,a,b);return label;
                };
                if(!button(HalfRect(ControlRect(0),true),ss?tr(L"[x] Zamie\u0144 ga\u0142ki",L"[x] Swap sticks"):tr(L"[ ] Zamie\u0144 ga\u0142ki",L"[ ] Swap sticks")) ||
                   !button(HalfRect(ControlRect(1),true),lh?tr(L"[x] Tryb lewor\u0119czny",L"[x] Left-handed mode"):tr(L"[ ] Tryb lewor\u0119czny",L"[ ] Left-handed mode")))return false;
                if(!button(HalfRect(ControlRect(0),false),options.headRelativeMovement?tr(L"[x] Ruch wzgl\u0119dem g\u0142owy",L"[x] Head-relative movement"):tr(L"[ ] Ruch wzgl\u0119dem g\u0142owy",L"[ ] Head-relative movement")) ||
                   !button(HalfRect(ControlRect(1),false),options.weaponLaser==2?tr(L"Celowanie: Punkt",L"Aim indicator: Dot"):options.weaponLaser==1?tr(L"Celowanie: Laser",L"Aim indicator: Laser"):tr(L"Celowanie: Wy\u0142.",L"Aim indicator: Off")) ||
                   !button(ControlRect(2),options.cinemaMode==2?tr(L"Tryb: Kino (zapisany)",L"Mode: Cinema (saved)"):
                       options.cinemaMode==1?tr(L"Tryb: VR (zapisany)",L"Mode: VR (saved)"):
                       tr(L"Tryb: Automatyczny",L"Mode: Automatic")) ||
                   !button(ControlRect(3),options.tentacleControllerGuide?
                       lh?tr(L"[x] Celowanie mack\u0105 praw\u0105 r\u0119k\u0105",L"[x] Right-hand tentacle aiming guide"):
                       tr(L"[x] Celowanie mack\u0105 lew\u0105 r\u0119k\u0105",L"[x] Left-hand tentacle aiming guide"):
                       lh?tr(L"[ ] Celowanie mack\u0105 praw\u0105 r\u0119k\u0105",L"[ ] Right-hand tentacle aiming guide"):
                       tr(L"[ ] Celowanie mack\u0105 lew\u0105 r\u0119k\u0105",L"[ ] Left-hand tentacle aiming guide")) ||
                   !button(ControlRect(4),text(options.tentacleButtonThrow?
                       tr(L"[x] Rzut mack\u0105: %s + %s",L"[x] Tentacle throw: %s + %s"):
                       tr(L"[ ] Rzut mack\u0105: %s + %s",L"[ ] Tentacle throw: %s + %s"),offGrip,moveClick)))return false;
                if(!SmallText(28,275,text(options.throwShortcutsConfigured && options.tentacleTapThrow?
                       tr(L"%s: chwyt, drugi klik: rzut. %s + machni\u0119cie: ci\u0119cie.",L"%s: grab, tap again: throw. %s + swing: slash."):
                       tr(L"%s: chwyt i rzut. %s + machni\u0119cie: ci\u0119cie.",L"%s: grab and throw. %s + swing: slash."),offGrip,gunGrip)) ||
                   !SmallText(28,291,text(tr(L"%s + %s ga\u0142ka: krzy\u017cak (wyb\u00f3r egzekucji).",L"%s + %s stick: D-pad (execution choice)."),offGrip,ss?tr(L"lewa",L"left"):tr(L"prawa",L"right"))) ||
                   !SmallText(28,307,text(tr(L"%s + %s: ustaw w [Input] ComboR1*.",L"%s + %s: set in [Input] ComboR1*."),gunGrip,faces)) ||
                   !SmallText(28,323,ThrowHint(options)))return false;
            } else if(options.page==4) {
                const wchar_t* colors[]={tr(L"Czerwony",L"Red"),tr(L"Zielony",L"Green"),tr(L"Niebieski",L"Blue"),tr(L"\u017b\u00f3\u0142ty",L"Yellow")};
                swprintf_s(label,tr(L"Rozmiar kropki: %d%%",L"Dot size: %d%%"),int(options.dot.scale()*100+.5f));
                if(!button(OptSettingRect(0),label))return false;
                swprintf_s(label,tr(L"Jasno\u015b\u0107: %u / 3",L"Brightness: %u / 3"),options.dot.brightness+1);
                if(!button(OptSettingRect(1),label))return false;
                swprintf_s(label,tr(L"Kolor: %s",L"Color: %s"),colors[options.dot.color%4]);
                if(!button(OptSettingRect(2),label) ||
                   !button(GazeButton(0),tr(L"Kalibruj wzrok",L"Calibrate gaze")) ||
                   !button(GazeButton(1),tr(L"Inne mody",L"Other mods")) ||
                   !button(GazeButton(2),tr(L"Zeruj korekt\u0119",L"Reset gaze trim")))return false;
                using F=Preferences::Feedback;
                const auto msg=options.feedback==F::Missing?tr(L"Brak danych wzroku",L"No fresh gaze data"):
                    options.feedback==F::Restart?tr(L"Niesp\u00f3jne wyniki. Powt\u00f3rz test.",L"Inconsistent readings. Try again."):
                    options.feedback==F::Saved?tr(L"Zapisano korekt\u0119",L"Gaze trim saved"):
                    options.feedback==F::Reset?tr(L"Wyzerowano korekt\u0119",L"Gaze trim reset"):
                    tr(L"Wybierz punkt w Sterowaniu.",L"Select Dot in Controls to see it in game.");
                if(!button(ThrowEntry,tr(L"Rzuty",L"Throws")) || !button(ReloadEntry,tr(L"Prze\u0142aduj",L"Reload")) ||
                   !button(HolsterEntry,tr(L"Kabury",L"Holsters")) ||
                   !SmallText(24,341,msg) || !button(FitEntry,tr(L"D\u0142onie",L"Hands")))return false;
            } else {
                const auto tc=d2vr_txfg::LoadLive();
                const Rect r0=OptSettingRect(0),r1=OptSettingRect(1),r2=OptSettingRect(2);
                auto splitL=[](const Rect& r){return Rect{r.x,r.y,r.w/2-4,r.h};};
                auto splitR=[](const Rect& r){return Rect{r.x+r.w/2+4,r.y,r.w/2-4,r.h};};
                const wchar_t* fgLabel=tc.frameGenMode==d2vr_txfg::FgAuto?tr(L"TXRFG: Auto (do 90 Hz)",L"TXRFG: Auto (native-first)"):
                    tc.frameGenMode==d2vr_txfg::FgFixed?tr(L"TXRFG: Fixed (2x)",L"TXRFG: Fixed (2x)"):
                    tr(L"TXRFG: WY\u0141.",L"TXRFG: OFF");
                if(!button(splitL(r0),fgLabel,tc.frameGenMode!=d2vr_txfg::FgOff) ||
                   !button(splitR(r0),tc.crossGpuAuto?tr(L"M12 Auto: W\u0141.",L"M12 Auto: ON"):tr(L"M12 Auto: WY\u0141.",L"M12 Auto: OFF"),tc.crossGpuAuto))return false;
                if(!button(splitL(r1),options.dlssEnabled?tr(L"DLAA: W\u0141.",L"DLAA: ON"):tr(L"DLAA: WY\u0141.",L"DLAA: OFF"),options.dlssEnabled) ||
                   !button(splitR(r1),options.dlssHighPreset?tr(L"Preset DLAA: High (K)",L"DLAA Preset: High (K)"):tr(L"Preset DLAA: Low (F)",L"DLAA Preset: Low (F)"),options.dlssHighPreset))return false;
                if(!button(splitL(r2),options.dlssJitter?tr(L"Jitter DLAA: W\u0141.",L"DLAA Jitter: ON"):tr(L"Jitter DLAA: WY\u0141.",L"DLAA Jitter: OFF"),options.dlssJitter) ||
                   !button(splitR(r2),tr(L"Przywr\u00f3\u0107 domy\u015blne",L"Restore defaults")))return false;
                const bool act=d2vr_txfg::active.load(std::memory_order_relaxed);
                const int dSt=DlssEyeStateValue();
                const wchar_t* dText=dSt==2?L"DLAA: OK":dSt==1?tr(L"DLAA: \u0142adowanie...",L"DLAA: warming..."):
                    dSt==3?tr(L"DLAA: b\u0142\u0105d",L"DLAA: error"):tr(L"DLAA: WY\u0141.",L"DLAA: OFF");
                if(act) swprintf_s(label,L"FG: %.0f+%.0f FPS  %.1f ms | %s",
                    d2vr_txfg::nativeFpsTenths.load()/10.0,d2vr_txfg::synthFpsTenths.load()/10.0,
                    d2vr_txfg::gpuMsHundredths.load()/100.0,dText);
                else swprintf_s(label,L"FG: %s | %s",
                    tc.frameGenMode==d2vr_txfg::FgAuto?tr(L"Auto (czeka)",L"Auto (idle)"):
                    tc.frameGenMode==d2vr_txfg::FgFixed?L"Fixed":tr(L"WY\u0141.",L"OFF"),dText);
                if(!Text(24,240,label))return false;
                if(*txeye::status() && !SmallText(28,263,txeye::wide()))return false;
            }
            // The Controls page keeps its hints at y=275..339, so its status line
            // is a small one below them; the other pages are unchanged.
            const auto status=options.page==0 && !options.failed && !options.pending?
                tr(L"50-200%  |  Po restarcie gry",L"50-200%  |  Restart to apply"):options.failed?tr(L"B\u0142\u0105d zapisu ustawie\u0144",L"Could not save/apply settings"):
                options.pending?tr(L"Zapisano. Uruchom gr\u0119 ponownie.",L"Saved. Restart the game."):L"INSERT: VR settings";
            const auto pageStatus=options.page==4 && !options.failed && !options.pending?
                (*txeye::status()?txeye::wide():tr(L"Brak danych wzroku",L"No fresh gaze data")):status;
            if(!(options.page==2?SmallText(28,339,!options.failed&&!options.pending&&*txeye::status()?txeye::wide():status):options.page==4?SmallText(24,324,pageStatus):Text(24,280,status)) ||
               !button(CloseRect,tr(L"Zamknij",L"Close")))return false;
        }
        if(pointer.visible && !Fill({std::max(0,px-3),std::max(0,py-3),
           std::min(7,Width-std::max(0,px-3)),std::min(7,Height-std::max(0,py-3))},RGB(80,240,255)))return false;
        if(!GdiFlush())return false;
        if(!entry && options.page==10) {
            static const auto preview=[](){
                std::vector<uint32_t> data(256*256);
                txvr::wrist::paint(data.data(),{85,{{18,72,24},{2,36,12}}});
                return data;
            }();
            auto texels=static_cast<uint32_t*>(pixels);
            for(int y=0;y<256;++y)for(int x=0;x<256;++x) {
                const auto color=preview[y*256+x];
                if(color && !(pointer.visible && std::abs(360+x-px)<=3 && std::abs(75+y-py)<=3))
                    texels[(75+y)*Width+360+x]=color;
            }
        }
        // Magnified preview uses the same palette and relative diameter as the compositor dot.
        if(!entry && options.page==4) {
            auto texels=static_cast<uint32_t*>(pixels);
            const int diameter=int(24*options.dot.scale()+.5f);
            for(int y=0;y<diameter;++y)for(int x=0;x<diameter;++x) {
                const auto color=options.dot.pixel(x*16/diameter,y*16/diameter);
                if(color)texels[(171+y-diameter/2)*Width+562+x-diameter/2]=color;
            }
        }
        drawnTracking=txeye::status();drawnPreferences=options.revision;drawnEntry=entry;
        drawnPointer=pointer.visible;drawnX=px;drawnY=py;++revision;return true;
    }
    bool Laser(const XrCompositionLayerQuad& panel,uint64_t frame,const XrPosef& head,
               XrCompositionLayerQuad& beam) const {
        const auto& s=g_vrSettings.Surface();const auto& p=g_vrSettings.Pointer();
        if(maxLayers<3 || !g_vrSettings.Visible() || !g_vrSettings.Presented() ||
           !p.visible || s.frame!=frame || panel.subImage.swapchain!=chain ||
           panel.space!=s.space || acquired)return false;
        XrPosef pose{};XrExtent2Df size{};
        if(!d2vr_settings::Laser(s,g_vrSettings.Aim(),head,pose,size))return false;
        beam=panel;beam.pose=pose;beam.size=size;
        // The cursor centre is solid cyan in the already released image. Reuse
        // that texel; OpenXR permits multiple references to one released image.
        beam.subImage.imageRect={{std::clamp(p.hit.x,0,d2vr_settings::Width-1),
            std::clamp(p.hit.y,0,d2vr_settings::Height-1)},{1,1}};
        return true;
    }
    bool Render(XrCompositionLayerQuad& quad,bool solidBeam=false) {
        pending=false;
        if(!XrContext11() || !Ensure() || !Draw())return false;
        if(solidBeam) {
            auto texels=static_cast<uint32_t*>(pixels);texels[0]=0xFFFF4030;
            // A separate round swatch; the legacy beam still samples texel0.
            for(int y=0;y<16;++y)for(int x=0;x<16;++x) {
                texels[y*d2vr_settings::Width+32+x]=g_vrSettings.Options().dot.pixel(x,y);
            }
        }
        if(!acquired) {
            XrSwapchainImageAcquireInfo ai{XR_TYPE_SWAPCHAIN_IMAGE_ACQUIRE_INFO};
            const auto result=xrAcquireSwapchainImage(chain,&ai,&index);
            if(XR_FAILED(result))return false;
            acquired=true;waited=false;publishable=result==XR_SUCCESS;
        }
        if(!waited) {
            XrSwapchainImageWaitInfo wi{XR_TYPE_SWAPCHAIN_IMAGE_WAIT_INFO};wi.timeout=0;
            const auto result=xrWaitSwapchainImage(chain,&wi);
            if(result==XR_TIMEOUT_EXPIRED){pending=true;return false;}
            if(XR_FAILED(result))return false;
            waited=true;publishable=publishable && result==XR_SUCCESS;
        }
        const bool valid=publishable && index<images.size() && images[index].texture;
        if(valid && imageRevision[index]!=revision) {
            Ctx11Lock xrLock(XrMultithread11());
            XrContext11()->UpdateSubresource(images[index].texture,0,nullptr,pixels,d2vr_settings::Width*4,0);
            XrContext11()->Flush();
            imageRevision[index]=revision;
        }
        XrSwapchainImageReleaseInfo ri{XR_TYPE_SWAPCHAIN_IMAGE_RELEASE_INFO};
        const auto result=xrReleaseSwapchainImage(chain,&ri);
        if(XR_SUCCEEDED(result))acquired=waited=publishable=false;
        if(!valid || result!=XR_SUCCESS)return false;
        const auto& s=g_vrSettings.Surface();
        quad={XR_TYPE_COMPOSITION_LAYER_QUAD};quad.space=s.space;quad.pose=s.pose;
        quad.eyeVisibility=XR_EYE_VISIBILITY_BOTH;quad.size={s.width,s.height};
        quad.subImage.swapchain=chain;
        quad.subImage.imageRect={{0,0},{d2vr_settings::Width,g_vrSettings.Entry()?80:d2vr_settings::Height}};
        return true;
    }
};
static VrSettingsRenderer g_vrSettingsRenderer;
static VrSettingsRenderer g_weaponLaserRenderer;
static void ReleaseVrSettingsRenderer(){g_vrSettingsRenderer.Reset();g_weaponLaserRenderer.Reset();}
enum class VrSettingsRender {Ready,Pending,Failed};
static VrSettingsRender RenderVrSettings(XrCompositionLayerQuad& quad) {
    const bool ok=g_vrSettingsRenderer.Render(quad);
    if(g_vrSettingsRenderer.pending)return VrSettingsRender::Pending;
    if(!ok)Log("[VRSettings] panel unavailable; surface/input capture cancelled; stereo layer retained");
    return ok?VrSettingsRender::Ready:VrSettingsRender::Failed;
}
