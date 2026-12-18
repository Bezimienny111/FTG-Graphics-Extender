NativeTextBatch sidebarLabels;
NativeTextBatch topLabels;
NativeTextBatch popupLabels;
NativeTextBatch contextLabels;
BYTE* contextLabelWindow = nullptr;
NativeTextBatch tooltipLabels;
NativeTextBatch* nativeLabels = nullptr;

struct SidebarBitmapLabel {
    BYTE* font = nullptr;
    std::string text;
    DWORD returnAddress = 0;
    RECT bounds{};
    RECT clip{};
    RECT visibleFallback{};
    unsigned color = 0;
    BYTE shadow = 0;
    std::vector<WORD> before;
    std::vector<WORD> after;
    bool hidden = false;
};

struct SidebarBitmapText {
    BYTE* bitmap = nullptr;
    size_t size = 0;
    std::array<SidebarBitmapLabel, 64> labels;

    void Reset() {
        bitmap = nullptr;
        size = 0;
    }
};

SidebarBitmapText budgetText;
SidebarBitmapText provinceText;
SidebarBitmapText tradeText;
SidebarBitmapText settlerText;
SidebarBitmapText landText;
SidebarBitmapText navalText;
SidebarBitmapText countryText;
SidebarBitmapText mainText;
SidebarBitmapText briefingText;
SidebarBitmapText surrenderText;
SidebarBitmapText diplomacyHeadingText;
SidebarBitmapText religionText;
SidebarBitmapText policiesText;
SidebarBitmapText missionaryPromptText;
SidebarBitmapText sidebarTitles;
SidebarBitmapText topBarText;
std::map<BYTE*, SidebarBitmapText> buttonCaptions;
struct ReportBitmapText {
    const BYTE* window;
    DWORD vtable;
    SidebarBitmapText captions;
};
std::map<BYTE*, ReportBitmapText> reportCaptions;

struct SidebarBitmapCapture;
SidebarBitmapCapture* bakingSidebarText = nullptr;

struct SidebarBitmapCapture {
    SidebarBitmapCapture(SidebarBitmapText& text, BYTE* panelObject, BYTE* direct, bool help = false,
                         DWORD bitmapOffset = profile.imageBitmapOffset)
        : text(text), panelObject(panelObject), direct(direct), help(help), bitmapOffset(bitmapOffset),
          previous(bakingSidebarText) {
        bakingSidebarText = this;
    }

    ~SidebarBitmapCapture() { bakingSidebarText = previous; }

    BYTE* Bitmap() const {
        auto* image = help ? Field<BYTE*>(panelObject, scaleProfile.sidebarText.helpImageOffset) : panelObject;
        return image ? Field<BYTE*>(image, bitmapOffset) : direct;
    }

    SidebarBitmapText& text;
    BYTE* panelObject;
    BYTE* direct;
    bool help;
    DWORD bitmapOffset;
    SidebarBitmapCapture* previous;
};

bool ReadSidebarLabel(BYTE* surface, const RECT& box, std::vector<WORD>& colors) {
    const int width = box.right - box.left;
    return InterfaceScale::PaintSurface(surface, nativeMap.surface, box, [&](const WORD* pixels, int pitch) {
        for (int y = 0; y < box.bottom - box.top; ++y) {
            std::copy_n(pixels + y * pitch, width, colors.data() + y * width);
        }
    });
}

int CaptureSidebarInk(SidebarBitmapText& cache, BYTE* face, const NativeTextCall& call) {
    auto* bitmap = call.surface;
    if (!bitmap || cache.size == cache.labels.size() || !call.text || !*call.text || !call.clip ||
        strnlen_s(call.text, 512) == 512 || std::strpbrk(call.text, "\r\n")) return 0;
    if (cache.bitmap != bitmap) {
        cache.Reset();
        cache.bitmap = bitmap;
    }

    auto& label = cache.labels[cache.size];
    const auto measure = reinterpret_cast<int (__thiscall*)(BYTE*, const char*)>(steamImage + profile.font.measureRva);
    const int width = measure(face, call.text);
    const int height = Field<int>(face, scaleProfile.fontHeightOffset);
    label.bounds = {call.x, call.y, call.x + width + 1, call.y + height + 1};
    if (width <= 0 || width > 512 || height < 8 || height > 24) return 0;
    const auto count = size_t(width + 1) * (height + 1);
    label.before.resize(count);
    label.after.resize(count);
    if (!ReadSidebarLabel(bitmap, label.bounds, label.before)) return 0;

    const int end = DrawOriginalNativeText(face, nullptr, call.text, call.x, call.y, call.clip, bitmap, call.color);
    if (ReadSidebarLabel(bitmap, label.bounds, label.after)) {
        label.font = face;
        label.text = call.text;
        label.returnAddress = call.returnAddress;
        label.clip = *call.clip;
        label.color = call.color;
        label.shadow = Field<BYTE>(face, scaleProfile.fontShadowOffset);
        label.visibleFallback = {};
        label.hidden = false;
        ++cache.size;
    }
    return end;
}

template<size_t index>
void __fastcall CacheBudgetLabel(BYTE* face, void*, const char* text, int x, int y, BYTE* target,
                                 unsigned color, const RECT* clip) {
    if constexpr (index == 0) budgetText.Reset();
    const SidebarBitmapCapture capture(budgetText, nullptr, target);
    using Draw = void (__thiscall*)(BYTE*, const char*, int, int, BYTE*, unsigned, const RECT*);
    reinterpret_cast<Draw>(steamImage + nativeUi.drawTextRva)(face, text, x, y, target, color, clip);
}

void __fastcall CacheProvinceText(BYTE* panelObject, void*) {
    provinceText.Reset();
    const SidebarBitmapCapture capture(provinceText, panelObject, nullptr);
    using Refresh = void (__thiscall*)(BYTE*);
    reinterpret_cast<Refresh>(steamImage + scaleProfile.sidebarText.provinceRefreshRva)(panelObject);
}

void __fastcall CacheTradeText(BYTE* panelObject, void*, int province) {
    tradeText.Reset();
    const SidebarBitmapCapture capture(tradeText, panelObject, nullptr);
    using Refresh = void (__thiscall*)(BYTE*, int);
    reinterpret_cast<Refresh>(steamImage + scaleProfile.sidebarText.tradeRefreshRva)(panelObject, province);
}

BYTE* __fastcall CacheSettlerText(BYTE* panelObject, void*, BYTE* controller, BYTE* background) {
    settlerText.Reset();
    const SidebarBitmapCapture capture(settlerText, panelObject, nullptr, true);
    using Construct = BYTE* (__thiscall*)(BYTE*, BYTE*, BYTE*);
    return reinterpret_cast<Construct>(steamImage + scaleProfile.sidebarText.settlerBaseRva)(
        panelObject, controller, background);
}

DWORD nativeButtonResume = 0;
int __stdcall CacheDiplomacyHeader(int country, BYTE* target, const char* heading, const char* detail, int x, int y) {
    diplomacyHeadingText.Reset();
    const SidebarBitmapCapture capture(diplomacyHeadingText, nullptr, target);
    using Draw = int (__stdcall*)(int, BYTE*, const char*, const char*, int, int);
    return reinterpret_cast<Draw>(steamImage + scaleProfile.extraText.diplomacyHeaderRva)(
        country, target, heading, detail, x, y);
}
DWORD nativeReleaseResume = 0;
DWORD nativeImageResume = 0;
DWORD nativeCountryTextResume = 0;

void __declspec(naked) __fastcall OriginalButton(BYTE*, void*, const char*, BYTE*, int, int) {
    __asm {
        push ebp
        mov ebp, esp
        push -1
        jmp dword ptr [nativeButtonResume]
    }
}

int __declspec(naked) __stdcall OriginalReleaseBitmap(BYTE*) {
    __asm {
        push ebp
        mov ebp, esp
        and esp, 0FFFFFFF8h
        jmp dword ptr [nativeReleaseResume]
    }
}

int __declspec(naked) __fastcall OriginalDrawImage(BYTE*, void*, int) {
    __asm {
        push esi
        push edi
        mov edi, ecx
        cmp byte ptr [edi + imageHiddenOffset], 0
        jmp dword ptr [nativeImageResume]
    }
}

void __declspec(naked) __fastcall OriginalCountryText(BYTE*, void*, BYTE*) {
    __asm {
        push ebp
        mov ebp, esp
        and esp, 0FFFFFFF8h
        jmp dword ptr [nativeCountryTextResume]
    }
}

void __fastcall CacheButtonCaption(BYTE* image, void*, const char* text, BYTE* face, int width, int style) {
    SidebarBitmapText caption;
    {
        const SidebarBitmapCapture capture(caption, image, nullptr);
        OriginalButton(image, nullptr, text, face, width, style);
    }
    if (caption.size) buttonCaptions.insert_or_assign(caption.bitmap, std::move(caption));
}

int __stdcall ReleaseCachedBitmap(BYTE* bitmap) {
    buttonCaptions.erase(bitmap);
    reportCaptions.erase(bitmap);
    if (briefingText.bitmap == bitmap) briefingText.Reset();
    if (surrenderText.bitmap == bitmap) surrenderText.Reset();
    if (diplomacyHeadingText.bitmap == bitmap) diplomacyHeadingText.Reset();
    if (policiesText.bitmap == bitmap) policiesText.Reset();
    return OriginalReleaseBitmap(bitmap);
}

DWORD reportComposeResume = 0;

int __declspec(naked) __fastcall OriginalComposeReport(BYTE*, void*) {
    __asm {
        push ebp
        mov ebp, esp
        push -1
        jmp dword ptr [reportComposeResume]
    }
}

int __fastcall CacheReportCaptions(BYTE* window, void*) {
    SidebarBitmapText captions;
    const SidebarBitmapCapture capture(captions, window, nullptr, false, scaleProfile.popup.backingSurfaceOffset);
    const int result = OriginalComposeReport(window, nullptr);
    auto* backing = Field<BYTE*>(window, scaleProfile.popup.backingSurfaceOffset);
    if (captions.size && captions.bitmap == backing) {
        reportCaptions.insert_or_assign(backing, ReportBitmapText{window, Field<DWORD>(window, 0), std::move(captions)});
    } else {
        reportCaptions.erase(backing);
    }
    return result;
}

template<SidebarBitmapText& cache, DWORD ExtraTextProfile::*refreshRva>
void __fastcall CacheSidebarText(BYTE* panelObject, void*) {
    cache.Reset();
    const SidebarBitmapCapture capture(cache, panelObject, nullptr);
    using Refresh = void (__thiscall*)(BYTE*);
    reinterpret_cast<Refresh>(steamImage + (scaleProfile.extraText.*refreshRva))(panelObject);
}

template<size_t label>
void __fastcall CachePolicyLabel(BYTE* face, void*, const char* text, int x, int y, BYTE* target,
                                 unsigned color, int flags) {
    const SidebarBitmapCapture capture(policiesText, nullptr, target);
    using Draw = void (__thiscall*)(BYTE*, const char*, int, int, BYTE*, unsigned, int);
    reinterpret_cast<Draw>(steamImage + scaleProfile.extraText.policyLabelRva[label])(face, text, x, y, target, color, flags);
}

void __fastcall CacheCountryText(BYTE* panelObject, void*, BYTE* country) {
    countryText.Reset();
    const SidebarBitmapCapture capture(countryText, panelObject, nullptr);
    OriginalCountryText(panelObject, nullptr, country);
}

int __fastcall CacheMainText(BYTE* paragraph, void*, int pass) {
    mainText.Reset();
    const SidebarBitmapCapture capture(mainText, nullptr, Field<BYTE*>(paragraph, scaleProfile.paragraphSurfaceOffset));
    using Draw = int (__thiscall*)(BYTE*, int);
    return reinterpret_cast<Draw>(steamImage + scaleProfile.extraText.mainPromptRva)(paragraph, pass);
}

template<SidebarBitmapText& cache, DWORD ExtraTextProfile::*refreshRva>
int __fastcall CacheDialogText(BYTE* window, void*) {
    cache.Reset();
    const SidebarBitmapCapture capture(cache, window, nullptr, false, scaleProfile.popup.backingSurfaceOffset);
    using Refresh = int (__thiscall*)(BYTE*);
    return reinterpret_cast<Refresh>(steamImage + (scaleProfile.extraText.*refreshRva))(window);
}

void PaintSidebarLabel(BYTE* bitmap, SidebarBitmapLabel& label, bool hide) {
    const auto& from = hide ? label.after : label.before;
    const auto& to = hide ? label.before : label.after;
    const int width = label.bounds.right - label.bounds.left;
    InterfaceScale::PaintSurface(bitmap, nativeMap.surface, label.bounds,
        [&](WORD* pixels, int pitch) {
            for (int y = 0; y < label.bounds.bottom - label.bounds.top; ++y) {
                for (int x = 0; x < width; ++x) {
                    const int index = y * width + x;
                    auto& pixel = pixels[y * pitch + x];
                    if (pixel == from[index]) pixel = to[index];
                }
            }
        });
}

void RecordCachedBitmapLabels(SidebarBitmapText& cache, NativeTextBatch& batch, const TextPlacement* fallback,
                              bool smoothAll = false) {
    for (size_t i = 0; i < cache.size; ++i) {
        auto& label = cache.labels[i];
        const NativeTextCall call{label.returnAddress, label.text.c_str(), label.bounds.left, label.bounds.top,
                                  &label.clip, cache.bitmap, label.color};
        label.hidden = batch.Capture(label.font, call, nullptr, false, label.shadow);
        if (!label.hidden && fallback && (smoothAll || label.bounds.bottom - label.bounds.top > 18)) {
            label.visibleFallback = fallback->ScaleRect(label.bounds);
        }
    }
    for (size_t i = cache.size; i > 0; --i) {
        if (cache.labels[i - 1].hidden) PaintSidebarLabel(cache.bitmap, cache.labels[i - 1], true);
    }
}

void RecordBitmapLabels(SidebarBitmapText& cache, BYTE* image, int scale, NativeTextStyle style) {
    if (!cache.size || Field<BYTE*>(image, profile.imageBitmapOffset) != cache.bitmap) return;
    const long x = Field<int>(image, scaleProfile.diplomacy.imageXOffset);
    const long y = Field<int>(image, scaleProfile.diplomacy.imageYOffset);
    const auto& geometry = nativeMap.surface;
    const int width = Field<int>(cache.bitmap, geometry.widthOffset);
    const int height = Field<int>(cache.bitmap, geometry.heightOffset);
    const RECT local{0, 0, width, height};
    const int nav = InterfaceScale::sidebarNavigationHeight;
    const int scaledY = InterfaceScale::toolbarReady ? y * scale / 100 : nav + (y - nav) * scale / 100;
    const RECT scaled = InterfaceScale::Bounds(x * scale / 100, scaledY, width, height, scale);
    const TextPlacement placement{cache.bitmap, local, scaled, {x, y}, style};
    sidebarLabels.Add(cache.bitmap, local, scaled, {x, y}, style);
    RecordCachedBitmapLabels(cache, sidebarLabels, style == NativeTextStyle::Sidebar ? &placement : nullptr);
}

void RestoreBitmapLabels(SidebarBitmapText& cache) {
    for (size_t i = 0; i < cache.size; ++i) {
        auto& label = cache.labels[i];
        if (!label.hidden) continue;
        PaintSidebarLabel(cache.bitmap, label, false);
        label.hidden = false;
    }
}

int __fastcall DrawScaledImageText(BYTE* image, void*, int pass) {
    if (!nativeLabels || Field<BYTE>(image, buttonImage.hiddenOffset) || Field<int>(image, buttonImage.backingModeOffset) != 0) {
        return OriginalDrawImage(image, nullptr, pass);
    }
    auto* bitmap = Field<BYTE*>(image, profile.imageBitmapOffset);
    const auto found = buttonCaptions.find(bitmap);
    if (found == buttonCaptions.end()) return OriginalDrawImage(image, nullptr, pass);
    auto& caption = found->second;
    const auto source = Field<RECT>(image, controls.sourceRectOffset);
    const long x = Field<int>(image, buttonImage.anchorXOffset) - Field<int>(image, buttonImage.scrollXOffset) + Field<int>(image, scaleProfile.diplomacy.imageXOffset) - source.left;
    const long y = Field<int>(image, buttonImage.anchorYOffset) - Field<int>(image, buttonImage.scrollYOffset) + Field<int>(image, scaleProfile.diplomacy.imageYOffset) - source.top;
    const auto& baseClip = Field<RECT>(image, profile.imageClipRectOffset);
    RECT clip{};
    const auto frame = Offset(source, x, y);
    if (!IntersectRect(&clip, &frame, &baseClip)) return OriginalDrawImage(image, nullptr, pass);
    auto* target = Field<BYTE*>(image, buttonImage.targetOffset);
    if (nativeLabels == &popupLabels) {
        const NativeTextCall atButton{0, nullptr, clip.left, clip.top, &clip, target, 0};
        if (const auto* area = popupLabels.Find(atButton)) {
            // The button face is opaque. Leave the rounded frame to the normal compositor.
            RECT face = Offset(clip, area->nativeOrigin.x, area->nativeOrigin.y);
            InflateRect(&face, -5, -3);
            InterfaceScale::popupComposite.MarkSolid(face);
        }
    }
    for (size_t i = 0; i < caption.size; ++i) {
        auto& label = caption.labels[i];
        if (label.bounds.left < source.left || label.bounds.top < source.top ||
            label.bounds.right > source.right || label.bounds.bottom > source.bottom) continue;
        const NativeTextCall call{steamImageBase + scaleProfile.centeredReturnRva, label.text.c_str(),
                                  label.bounds.left + x, label.bounds.top + y, &clip, target, label.color};
        label.hidden = nativeLabels->Capture(label.font, call, nullptr, true, label.shadow);
    }
    for (size_t i = caption.size; i > 0; --i) {
        if (caption.labels[i - 1].hidden) PaintSidebarLabel(bitmap, caption.labels[i - 1], true);
    }
    const int result = OriginalDrawImage(image, nullptr, pass);
    RestoreBitmapLabels(caption);
    return result;
}

void SmoothRecordedText(BYTE* surface, SidebarBitmapText& cache, int greenBits,
                        const TextPlacement* backingPlacement = nullptr) {
    for (size_t i = 0; i < cache.size; ++i) {
        auto& label = cache.labels[i];
        RECT box = label.visibleFallback;
        label.visibleFallback = {};
        if (IsRectEmpty(&box) || greenBits == 0) continue;
        const int width = label.bounds.right - label.bounds.left;
        const int height = label.bounds.bottom - label.bounds.top;
        const auto source = backingPlacement ? backingPlacement->source : label.bounds;
        const auto destination = backingPlacement ? backingPlacement->destination : box;
        const int sourceWidth = source.right - source.left;
        const int sourceHeight = source.bottom - source.top;
        const int targetWidth = destination.right - destination.left;
        const int targetHeight = destination.bottom - destination.top;
        const int inkX = label.bounds.left - source.left;
        const int inkY = label.bounds.top - source.top;
        if (backingPlacement) {
            // The compositor samples the entire backing bitmap. Match its pixel boundaries at fractional scales.
            const auto edge = [](int offset, int sourceSize, int targetSize) {
                return (offset * targetSize + sourceSize - 1) / sourceSize;
            };
            box = {destination.left + edge(inkX, sourceWidth, targetWidth),
                   destination.top + edge(inkY, sourceHeight, targetHeight),
                   destination.left + edge(inkX + width, sourceWidth, targetWidth),
                   destination.top + edge(inkY + height, sourceHeight, targetHeight)};
        }
        const auto withinInk = [](InterfaceScale::TooltipSample sample, int start, int size) {
            sample.first = std::clamp(sample.first - start, 0, size - 1);
            sample.second = std::clamp(sample.second - start, 0, size - 1);
            return sample;
        };
        InterfaceScale::PaintSurface(surface, nativeMap.surface, box, [&](WORD* pixels, int pitch) {
            for (int y = 0; y < box.bottom - box.top; ++y) {
                const int imageY = box.top - destination.top + y;
                const auto row = withinInk(InterfaceScale::TooltipPixelCenter(imageY, sourceHeight, targetHeight), inkY, height);
                const int sourceRow = (imageY * sourceHeight / targetHeight - inkY) * width;
                auto* target = pixels + y * pitch;
                for (int x = 0; x < box.right - box.left; ++x) {
                    const int imageX = box.left - destination.left + x;
                    const int pixel = sourceRow + imageX * sourceWidth / targetWidth - inkX;
                    const WORD nearest = label.after[pixel];
                    if (target[x] != nearest) continue;
                    const auto column = withinInk(
                        InterfaceScale::TooltipPixelCenter(imageX, sourceWidth, targetWidth), inkX, width);
                    target[x] = InterfaceScale::FilterRecordedInk(nearest, label.after.data(), label.before.data(),
                        width, column, row, greenBits, pixel);
                }
            }
        });
    }
}

int __fastcall CaptureNativeText(BYTE* face, const NativeTextCall* call) {
    if (bakingSidebarText && bakingSidebarText->Bitmap() == call->surface) {
        const int end = CaptureSidebarInk(bakingSidebarText->text, face, *call);
        if (end > 0) return end;
    }
    if (!nativeLabels) return 0;
    int advance = 0;
    if (nativeLabels->Capture(face, *call, &advance)) return advance;
    if ((nativeLabels == &sidebarLabels || nativeLabels == &topLabels) &&
        Field<int>(face, scaleProfile.fontHeightOffset) >= 18) {
        const auto* area = nativeLabels->Find(*call);
        if (area && (area->style == NativeTextStyle::Sidebar || area->style == NativeTextStyle::Toolbar ||
            area->style == NativeTextStyle::ForeignDiplomacy)) {
            auto& cache = nativeLabels == &topLabels ? topBarText : sidebarTitles;
            const size_t before = cache.size;
            const int end = CaptureSidebarInk(cache, face, *call);
            if (cache.size > before) {
                auto& label = cache.labels[cache.size - 1];
                label.visibleFallback = area->ScaleRect(label.bounds);
            }
            if (end > 0) return end;
        }
    }
    // Let FTG draw only the unsupported run into the bitmap. The compositor
    // will scale it with the background and replay the other runs normally.
    return 0;
}

void __declspec(naked) NativeTextDraw() {
    __asm {
        push ebp
        mov ebp, esp
        pushfd
        pushad
        lea edx, [ebp + 4]
        call CaptureNativeText
        test eax, eax
        jnz captured
        popad
        popfd
        sub esp, nativeFontFrameSize
        jmp dword ptr [nativeFontResume]
    captured:
        mov [esp + 28], eax
        popad
        popfd
        pop ebp
        ret 18h
    }
}
