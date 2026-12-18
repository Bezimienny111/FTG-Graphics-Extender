// Included in the UI hook namespace. Uses the active executable profile and font cache.
struct NativeTextCall {
    DWORD returnAddress;
    const char* text;
    int x;
    int y;
    const RECT* clip;
    BYTE* surface;
    unsigned color;
};

enum class NativeTextStyle {
    PreserveWeight, Caption, Sidebar, FinancialSummary, Toolbar, Popup, Tooltip, ContextMenu, ForeignDiplomacy
};

struct TextPlacement {
    BYTE* input;
    RECT source;
    RECT destination;
    POINT nativeOrigin;
    NativeTextStyle style;

    POINT ScalePoint(POINT point) const {
        return {
            destination.left + (point.x - source.left) * (destination.right - destination.left) /
                (source.right - source.left),
            destination.top + (point.y - source.top) * (destination.bottom - destination.top) /
                (source.bottom - source.top),
        };
    }

    RECT ScaleRect(const RECT& box) const {
        const auto first = ScalePoint({box.left, box.top});
        const auto last = ScalePoint({box.right, box.bottom});
        return {first.x, first.y, last.x, last.y};
    }
};

enum { nativeFontFrameSize = 0x84 };
DWORD nativeFontResume = 0;

int __declspec(naked) __fastcall DrawOriginalNativeText(BYTE*, void*, const char*, int, int,
                                                        const RECT*, BYTE*, unsigned) {
    __asm {
        push ebp
        mov ebp, esp
        sub esp, nativeFontFrameSize
        jmp dword ptr [nativeFontResume]
    }
}

class InlineCoin {
public:
    InlineCoin(BYTE* face, BYTE* original, const char* text) {
        if (face == original || !std::strchr(text, '$')) return;
        constexpr DWORD coin = '$';
        auto& nativeImage = Field<BYTE*>(original, scaleProfile.fontInlineImageOffset + coin * sizeof(void*));
        if (!nativeImage) return;
        image = &Field<BYTE*>(face, scaleProfile.fontInlineImageOffset + coin * sizeof(void*));
        glyph = &Field<BYTE**>(face, scaleProfile.fontGlyphTableOffset)[coin];
        previousImage = *image;
        previousGlyph = *glyph;
        *image = nativeImage;
        *glyph = Field<BYTE**>(original, scaleProfile.fontGlyphTableOffset)[coin];
    }

    ~InlineCoin() {
        if (image) {
            *image = previousImage;
            *glyph = previousGlyph;
        }
    }

private:
    BYTE** image = nullptr;
    BYTE** glyph = nullptr;
    BYTE* previousImage = nullptr;
    BYTE* previousGlyph = nullptr;
};

struct TitleMask {
    std::string text;
    int width = 0;
    int height = 0;
    int align = 0;
    int fontHeight = 0;
    std::vector<BYTE> coverage;
};

const TitleMask& GetTitleMask(const char* label, int width, int height, int align = 2, int fontHeight = 0) {
    // Keep masks for the visible windows and a bounded number of recently drawn lines.
    static std::array<TitleMask, 192> cache;
    static size_t next = 0;
    for (const auto& entry : cache) {
        if (entry.width == width && entry.height == height && entry.align == align &&
            entry.fontHeight == fontHeight && entry.text == label) return entry;
    }
    auto& entry = cache[next++ % cache.size()];
    entry.text = label;
    entry.width = width;
    entry.height = height;
    entry.align = align;
    entry.fontHeight = fontHeight;
    entry.coverage.clear();

    auto dc = CreateCompatibleDC(nullptr);
    if (!dc) return entry;
    const int size = (std::max)(1, (fontHeight ? fontHeight : height) * 4 / 5);
    const auto create = [](int pixels) {
        return CreateFontA(-pixels, 0, 0, 0, FW_BOLD, FALSE, FALSE, FALSE, DEFAULT_CHARSET,
                           OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, ANTIALIASED_QUALITY,
                           VARIABLE_PITCH | FF_ROMAN, "Georgia");
    };
    auto face = create(size);
    if (face) {
        const auto oldFont = SelectObject(dc, face);
        const int length = static_cast<int>(entry.text.size());
        SIZE measured{};
        GetTextExtentPoint32A(dc, label, length, &measured);
        if (!fontHeight && measured.cx > width) {
            if (auto fitted = create(MulDiv(size, width - 2, measured.cx))) {
                SelectObject(dc, fitted);
                DeleteObject(face);
                face = fitted;
                GetTextExtentPoint32A(dc, label, length, &measured);
            }
        }
        const LONG available = fontHeight ? (std::max)(1, width - 1) : width;
        const bool squeeze = fontHeight && measured.cx > available;
        const int rasterWidth = squeeze ? measured.cx : width;
        if (measured.cx > 0 && (fontHeight || measured.cx <= width)) {
            BITMAPINFO info{};
            info.bmiHeader.biSize = sizeof(info.bmiHeader);
            info.bmiHeader.biWidth = rasterWidth;
            info.bmiHeader.biHeight = -height;
            info.bmiHeader.biPlanes = 1;
            info.bmiHeader.biBitCount = 32;
            void* bits = nullptr;
            if (auto image = CreateDIBSection(dc, &info, DIB_RGB_COLORS, &bits, nullptr, 0)) {
                const auto oldBitmap = SelectObject(dc, image);
                SetTextColor(dc, RGB(255, 255, 255));
                SetBkMode(dc, TRANSPARENT);
                auto* pixels = static_cast<DWORD*>(bits);
                std::fill_n(pixels, static_cast<size_t>(rasterWidth) * height, 0);
                const int left = !fontHeight ? width / 2 : squeeze || !align ? 0 : (width - measured.cx) / align;
                SetTextAlign(dc, (fontHeight ? TA_LEFT : TA_CENTER) | TA_TOP);
                if (TextOutA(dc, left, (std::max)(0L, (height - measured.cy) / 2), label, length)) {
                    GdiFlush();
                    entry.coverage.resize(static_cast<size_t>(width) * height);
                    if (squeeze) {
                        // Keep the same hinted glyphs across the paragraph. Resample their coverage after rasterizing.
                        for (int x = 0; x < available; ++x) {
                            const auto sample = InterfaceScale::TooltipPixelCenter(x, rasterWidth, available);
                            for (int y = 0; y < height; ++y) {
                                const auto* row = pixels + y * rasterWidth;
                                const int first = static_cast<BYTE>(row[sample.first]);
                                const int second = static_cast<BYTE>(row[sample.second]);
                                entry.coverage[y * width + x] =
                                    static_cast<BYTE>((first * (256 - sample.weight) + second * sample.weight + 128) / 256);
                            }
                        }
                    } else {
                        for (size_t i = 0; i < entry.coverage.size(); ++i) entry.coverage[i] = static_cast<BYTE>(pixels[i]);
                    }
                }
                SelectObject(dc, oldBitmap);
                DeleteObject(image);
            }
        }
        SelectObject(dc, oldFont);
        DeleteObject(face);
    }
    DeleteDC(dc);
    return entry;
}

bool PaintOutlineTitle(BYTE* surface, const RECT& box, const char* text, WORD color, BYTE shadow,
                       int align = 2, int fontHeight = 0, const RECT* clip = nullptr) {
    const int format = *reinterpret_cast<const int*>(steamImage + nativeMap.pixelFormatRva);
    if (box.right <= box.left || box.bottom <= box.top || (format != 0 && format != 1)) return false;
    const auto& mask = GetTitleMask(text, box.right - box.left, box.bottom - box.top, align, fontHeight);
    if (mask.coverage.empty()) return false;
    const int greenBits = 6 - format;
    RECT visible = box;
    if (clip && !IntersectRect(&visible, &box, clip)) return true;
    return InterfaceScale::PaintSurface(surface, nativeMap.surface, visible, [&](WORD* pixels, int pitch) {
        const int greenMask = (1 << greenBits) - 1;
        const int redShift = 5 + greenBits;
        const auto blend = [&](WORD background, WORD ink, unsigned alpha) {
            const auto channel = [&](int shift, int field) {
                const unsigned base = (background >> shift) & field;
                const unsigned end = (ink >> shift) & field;
                return ((base * (255 - alpha) + end * alpha + 127) / 255) << shift;
            };
            return static_cast<WORD>(channel(redShift, 31) | channel(5, greenMask) | channel(0, 31));
        };
        const int firstX = visible.left - box.left;
        const int firstY = visible.top - box.top;
        for (int y = firstY; y < visible.bottom - box.top; ++y) {
            for (int x = firstX; x < visible.right - box.left; ++x) {
                const auto index = static_cast<size_t>(y) * mask.width + x;
                auto& pixel = pixels[(y - firstY) * pitch + x - firstX];
                if (shadow && x > 0 && y > 0) {
                    const unsigned alpha = mask.coverage[index - mask.width - 1];
                    if (alpha) pixel = blend(pixel, 0, alpha);
                }
                const unsigned alpha = mask.coverage[index];
                if (alpha) pixel = blend(pixel, color, alpha);
            }
        }
    });
}

struct PopupTextPart {
    std::string text;
    std::string nativeText;
    RECT box;
    WORD color;
    int align;
    bool image;
};

bool LayoutPopupText(std::vector<PopupTextPart>& parts, BYTE* face, const NativeTextCall& call,
                     const TextPlacement& area, int height, int fontHeight, int align) {
    const int format = *reinterpret_cast<const int*>(steamImage + nativeMap.pixelFormatRva);
    if (format != 0 && format != 1) return false;
    const auto measure = reinterpret_cast<int (__thiscall*)(BYTE*, const char*)>(steamImage + profile.font.measureRva);
    const auto rgb = reinterpret_cast<WORD (__stdcall*)(int, int, int)>(steamImage + nativeUi.rgbColorRva);
    const auto* palette = *reinterpret_cast<const int* const*>(steamImage + nativeUi.captionColorTableRva);
    const auto* images = &Field<BYTE*>(face, scaleProfile.fontInlineImageOffset);
    int x = call.x;
    WORD color = static_cast<WORD>(call.color);
    std::string encoded;
    std::string readable;
    const auto append = [&](const std::string& text, int advance, bool image, int alignment) {
        const auto box = area.ScaleRect({x, call.y, x + advance, call.y + height});
        x += advance;
        if (IsRectEmpty(&box) || text.find_first_not_of(' ') == std::string::npos) return true;
        if (!image && GetTitleMask(text.c_str(), box.right - box.left, box.bottom - box.top, alignment, fontHeight)
                          .coverage.empty()) return false;
        parts.push_back({text, image ? std::string{} : encoded, box, color, alignment, image});
        return true;
    };
    const auto flush = [&](int alignment) {
        if (encoded.empty()) return true;
        const bool added = append(readable, measure(face, encoded.c_str()), false, alignment);
        encoded.clear();
        readable.clear();
        return added;
    };
    for (const char* ch = call.text; *ch; ++ch) {
        const char* start = ch;
        if (*ch == '\\') {
            if (!ch[1] || ch[1] == 'n') return false;
            ++ch;
        } else if (*ch == '%' || static_cast<BYTE>(*ch) == 0xA7) {
            if (!flush(0)) return false;
            if (static_cast<BYTE>(*ch) == 0xA7 && (ch[1] == 'Y' || ch[1] == 'W')) {
                if (!palette) return false;
                const auto* components = palette + (*++ch == 'Y' ? 0 : 12);
                color = rgb(components[0], components[1], components[2]);
                continue;
            }
            if (strspn(ch + 1, "0123456789") < 3) return false;
            color = rgb((ch[1] - '0') * 32, (ch[2] - '0') * 32, (ch[3] - '0') * 32);
            ch += 3;
            continue;
        }
        if (images[static_cast<BYTE>(*ch)]) {
            if (!flush(0)) return false;
            const std::string token(start, ch + 1);
            if (!append(token, measure(face, token.c_str()), true, 0)) return false;
        } else {
            encoded.append(start, ch + 1);
            readable += *ch;
        }
    }
    return flush(x == call.x ? align : 0);
}

class NativeTextBatch {
public:
    void Reset() {
        areaCount = runCount = 0;
    }

    void Add(BYTE* input, RECT source, RECT destination, POINT nativeOrigin = {},
             NativeTextStyle style = NativeTextStyle::PreserveWeight) {
        if (input && areaCount < areas.size() && source.right > source.left && source.bottom > source.top &&
            destination.right > source.right - source.left + destination.left && destination.bottom > destination.top) {
            areas[areaCount++] = {input, source, destination, nativeOrigin, style};
        }
    }

    const TextPlacement* Find(const NativeTextCall& call) const {
        for (size_t i = 0; i < areaCount; ++i) {
            if (areas[i].input == call.surface && Inside(areas[i].source, {call.x, call.y})) return &areas[i];
        }
        return nullptr;
    }

    bool Capture(BYTE* face, const NativeTextCall& call, int* advance = nullptr, bool buttonCaption = false,
                 int savedShadow = -1) {
        const auto* area = Find(call);
        if (!area || !call.text || !call.clip) return false;
        const bool useBoldFont = buttonCaption || area->style != NativeTextStyle::PreserveWeight;
        const size_t length = strnlen_s(call.text, sizeof(runs[0].text));
        if (!length || length == sizeof(runs[0].text) ||
            std::strpbrk(call.text, useBoldFont ? "\r\n" : "$\r\n")) return false;
        const int height = Field<int>(face, scaleProfile.fontHeightOffset);
        const auto measure = reinterpret_cast<int (__thiscall*)(BYTE*, const char*)>(steamImage + profile.font.measureRva);
        const int width = measure(face, call.text);
        const bool popup = area->style == NativeTextStyle::Popup || area->style == NativeTextStyle::Tooltip ||
                           area->style == NativeTextStyle::ContextMenu;
        RECT clip{};
        if (!IntersectRect(&clip, &area->source, call.clip) || height < 8 || height > 24 ||
            width <= 0 || width > area->source.right - area->source.left ||
            call.x >= clip.right || call.y >= clip.bottom ||
            call.x + width <= clip.left || call.y + height <= clip.top) return false;
        const bool clipped = call.x < clip.left || call.y < clip.top ||
            width > clip.right - call.x || height > clip.bottom - call.y;
        if (!popup && clipped) return false;

        const auto target = area->ScalePoint({call.x, call.y});
        const int targetHeight = area->ScalePoint({call.x, call.y + height}).y - target.y;
        const int targetWidth = area->ScalePoint({call.x + width, call.y}).x - target.x;
        const auto targetClip = area->ScaleRect(clip);
        // The summary precomputes the right-aligned position before calling the left-aligned text wrapper.
        const bool amount = area->style == NativeTextStyle::FinancialSummary &&
            call.x + width == area->source.right - static_cast<int>(scaleProfile.sidebarText.financeAmountInset);
        const bool ribbon = nativeRibbon(call, *area);
        const int align = call.returnAddress == steamImageBase + scaleProfile.centeredReturnRva ? 2 :
            (amount || call.returnAddress == steamImageBase + scaleProfile.rightAlignedReturnRva) ? 1 : 0;
        const int shadow = savedShadow < 0 ? Field<BYTE>(face, scaleProfile.fontShadowOffset) : savedShadow;
        if (runCount == runs.size()) {
            try {
                runs.emplace_back();
            } catch (const std::bad_alloc&) {
                return false;
            }
        }
        auto& next = runs[runCount];
        next.popupText.clear();
        // Use the effective scale, independent of how each row rounds to whole pixels.
        const int fontHeight = MulDiv(height, area->destination.bottom - area->destination.top,
                                     area->source.bottom - area->source.top);
        if (popup && LayoutPopupText(next.popupText, face, call, *area, height, fontHeight, align)) {
            std::copy_n(call.text, length + 1, next.text);
            next.original = face;
            next.native = {call.x + area->nativeOrigin.x, call.y + area->nativeOrigin.y};
            next.clip = targetClip;
            next.nativeClip = Offset(clip, area->nativeOrigin.x, area->nativeOrigin.y);
            next.color = call.color;
            next.shadow = static_cast<BYTE>(shadow);
            next.fontHeight = fontHeight;
            next.usePopupText = true;
            ++runCount;
            if (advance) *advance = call.x + width;
            return true;
        }

        if (clipped) return false;
        RECT outline{};
        if (((area->style == NativeTextStyle::Sidebar && align == 2) ||
             (area->style == NativeTextStyle::ForeignDiplomacy && call.y < area->source.top + 68)) &&
            height >= 20 && targetHeight > height && !std::strpbrk(call.text, "%$\\\xA7")) {
            const long pad = targetHeight / 3;
            const RECT title{target.x - pad, target.y, target.x + targetWidth + pad, target.y + targetHeight};
            if (!IntersectRect(&outline, &title, &targetClip) ||
                GetTitleMask(call.text, outline.right - outline.left, outline.bottom - outline.top).coverage.empty()) {
                return false;
            }
        }

        const bool regular = !useBoldFont && (face == CachedInterfaceFont(regularFonts[0], false) ||
                                         face == CachedInterfaceFont(regularFonts[1], false));
        // Select the face by scale, so line length cannot change the font within a paragraph.
        const int scaledHeight = (height * (area->destination.bottom - area->destination.top) +
                                  (area->source.bottom - area->source.top) / 2) /
                                 (area->source.bottom - area->source.top);
        const int fontLimit = useBoldFont ? (std::max)(14, scaledHeight + 1) : scaledHeight + 1;
        auto* choices = regular ? regularFonts : interfaceFonts;
        const auto choiceCount = regular ? std::size(regularFonts) : std::size(interfaceFonts);
        for (size_t i = 0; i < choiceCount; ++i) {
            auto& candidate = choices[i];
            const int minimumHeight = outline.right || area->style == NativeTextStyle::Toolbar
                ? height : (scaledHeight * 3 + 3) / 4;
            if ((!useBoldFont && candidate.height <= height) || candidate.height > fontLimit ||
                candidate.height < minimumHeight || !CachedInterfaceFont(candidate, !regular)) continue;
            const InlineCoin coin(candidate.face, face, call.text);
            const int newWidth = measure(candidate.face, call.text);
            const int x = ribbon ? (area->destination.left + area->destination.right - newWidth) / 2 :
                align ? target.x + (targetWidth - newWidth) / align : target.x;
            const int y = target.y + (std::max)(0, (targetHeight - candidate.height) / 2);
            if (newWidth <= 0 || (area->style != NativeTextStyle::Caption && newWidth > targetWidth + targetHeight / 3) ||
                x < targetClip.left || x + newWidth > targetClip.right ||
                y < targetClip.top || y + candidate.height > targetClip.bottom) {
                return false;
            }

            auto& run = runs[runCount++];
            std::copy_n(call.text, length + 1, run.text);
            run.original = face;
            run.larger = candidate.face;
            run.source = {x, y};
            run.native = {call.x + area->nativeOrigin.x, call.y + area->nativeOrigin.y};
            run.clip = targetClip;
            run.nativeClip = Offset(clip, area->nativeOrigin.x, area->nativeOrigin.y);
            run.outline = outline;
            run.color = call.color;
            run.shadow = static_cast<BYTE>(shadow);
            run.usePopupText = false;
            if (advance) *advance = call.x + width;
            return true;
        }
        return false;
    }

    void Paint(BYTE* target, bool enlarged) {
        for (size_t i = 0; target && i < runCount; ++i) {
            auto& run = runs[i];
            if (run.usePopupText) {
                auto& shadow = Field<BYTE>(run.original, scaleProfile.fontShadowOffset);
                const BYTE previous = shadow;
                shadow = run.shadow;
                if (enlarged) {
                    for (const auto& part : run.popupText) {
                        if (part.image) {
                            const int height = Field<int>(run.original, scaleProfile.fontHeightOffset);
                            const int y = part.box.top + (std::max)(0L, part.box.bottom - part.box.top - height) / 2;
                            DrawOriginalNativeText(run.original, nullptr, part.text.c_str(), part.box.left, y,
                                                   &run.clip, target, part.color);
                        } else if (!PaintOutlineTitle(target, part.box, part.text.c_str(), part.color, run.shadow,
                                                      part.align, run.fontHeight, &run.clip)) {
                            RECT clip{};
                            if (IntersectRect(&clip, &run.clip, &part.box)) {
                                DrawOriginalNativeText(run.original, nullptr, part.nativeText.c_str(), part.box.left,
                                                       part.box.top, &clip, target, part.color);
                            }
                        }
                    }
                } else {
                    DrawOriginalNativeText(run.original, nullptr, run.text, run.native.x, run.native.y,
                                           &run.nativeClip, target, run.color);
                }
                shadow = previous;
                continue;
            }
            if (enlarged && run.outline.right && PaintOutlineTitle(target, run.outline, run.text,
                static_cast<WORD>(run.color), run.shadow)) continue;
            auto* face = enlarged ? run.larger : run.original;
            auto& shadow = Field<BYTE>(face, scaleProfile.fontShadowOffset);
            const BYTE previous = shadow;
            shadow = run.shadow;
            const InlineCoin coin(face, run.original, run.text);
            const auto& position = enlarged ? run.source : run.native;
            const auto& clip = enlarged ? run.clip : run.nativeClip;
            DrawOriginalNativeText(face, nullptr, run.text, position.x, position.y, &clip, target, run.color);
            shadow = previous;
        }
        Reset();
    }

private:
    static bool nativeRibbon(const NativeTextCall& call, const TextPlacement& area) {
        return !area.nativeOrigin.x && !area.nativeOrigin.y && area.source.left == 0 &&
            area.source.right == profile.toolbar.sidebarWidth && call.y >= 65 && call.y <= 95 &&
            call.returnAddress == steamImageBase + scaleProfile.extraText.ribbonTextReturnRva;
    }

    struct Run {
        char text[512];
        BYTE* original;
        BYTE* larger;
        POINT source;
        POINT native;
        RECT clip;
        RECT nativeClip;
        RECT outline;
        unsigned color;
        BYTE shadow;
        int fontHeight;
        bool usePopupText;
        std::vector<PopupTextPart> popupText;
    };

    std::array<TextPlacement, 6> areas{};
    std::vector<Run> runs;
    size_t areaCount = 0;
    size_t runCount = 0;
};
