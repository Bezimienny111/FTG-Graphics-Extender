// Included inside Water. Read the province runs separately so sampling a pixel
// never changes FTG's own tile cache or the game's random generator.
struct Landscape {
    enum : BYTE { unknown = 0, woods = 1, desert = 2, ocean = 10, river = 11, land = 16, hill = 32, mountain = 64, winter = 128 };
    std::vector<DWORD> table;
    std::vector<BYTE> provinces;
    unsigned terrainVersion = 0;
    const BYTE* records = nullptr;
    int worldWidth = 0, worldHeight = 0;
    int left = 0, top = 0, width = 0, height = 0, zoom = 0;
    DWORD lastUpdate = 0;
    bool withCoast = false, withEdges = false, snowChanged = false;
    bool terrainMode = false;
    struct Snowpack {
        static constexpr int thawDays = 18;
        static constexpr int duration = thawDays * 1000;
        int phase = 0, target = 0, weight = 0;
        int thawDay = -1, thawStart = 0;
        int winterScale = -1, terrainScale = -1;
        bool changed = false, weatherChanged = false;

        static constexpr int Weight(int ms) {
            const int t = ms * 256 / duration;
            return (t * t * (768 - 2 * t) + 32768) >> 16;
        }
        BYTE intensity = 0, zone = 3;

        // Reserve 0..2 for ink, sea and desert. Dry land needs no snow fraction.
        static constexpr BYTE Zone(int strength, int snow) {
            return static_cast<BYTE>(strength ? 3 + strength * 16 + (snow * 15 + 128) / 256 : 3);
        }

        void SetWinter(bool cold, int day, bool reset) {
            const int next = cold ? duration : 0;
            if (reset) {
                phase = next;
                thawDay = -1;
            } else if (target != next) {
                thawDay = cold ? -1 : day;
                thawStart = phase;
            }
            target = next;
        }
        WORD ThawColor(WORD base, const WaterMask& mask, bool rgb555, int grain) const {
            if (target || !weight || winterScale < 0 || terrainScale == winterScale) return base;
            const WORD index = mask.terrainIndex[base];
            if (index == 0xffff || (index & 31) != terrainScale) return base;
            // Keep the shade and fog-of-war bit. Only the terrain scale changes.
            const WORD frozen = mask.previous[(index & ~31) | winterScale];
            const auto channel = [&](int shift, int bits) {
                const int a = (base >> shift) & bits, b = (frozen >> shift) & bits;
                return ((a * (256 - weight) + b * weight + grain) >> 8) << shift;
            };
            return static_cast<WORD>(channel(rgb555 ? 10 : 11, 31) |
                                     channel(5, rgb555 ? 31 : 63) | channel(0, 31));
        }
        constexpr int Goal(int day) const {
            if (target || thawDay < 0 || day < thawDay) return target;
            const int remaining = thawDays - 1 - (day - thawDay);
            return remaining > 0 ? thawStart * remaining / thawDays : 0;
        }
        void Advance(int elapsed, int day) {
            // The calendar limits how far a thaw can progress. Wall time
            // interpolates within that limit, including on very fast game speeds.
            const int step = 2 * elapsed;
            phase += (std::clamp)(Goal(day) - phase, -step, step);
            const int next = Weight(phase);
            changed = next != weight;
            weight = next;
        }
    };
    int lastDay = -1;
    bool weatherChanged = false;

    static int CampaignDay(const BYTE* clock) {
        if (!clock || clock[0x15] >= 12 || clock[0x14] > 30) return -1;
        return Read<WORD>(clock, 0x16) * 360 + clock[0x15] * 30 + clock[0x14];
    }
    static int CurrentDay() {
        return CampaignDay(Read<const BYTE*>(gameImage, activeRenderer->clockRva));
    }
    std::vector<Snowpack> snowCover;
    DWORD lastSnowTick = 0;
    bool meltingOrFreezing = false;

    static std::string GameString(DWORD rva) {
        const BYTE* value = gameImage + rva;
        const DWORD length = Read<DWORD>(value, 0x14);
        const DWORD capacity = Read<DWORD>(value, 0x18);
        if (!length || length > capacity || length > MAX_PATH) return {};
        const char* data = capacity < 16 ? reinterpret_cast<const char*>(value + 4)
                                         : Read<const char*>(value, 4);
        return data ? std::string(data, length) : std::string();
    }

    static std::unique_ptr<FILE, decltype(&fclose)> OpenMapFile(const char* relative) {
        const auto& profile = *activeRenderer;
        const auto mod = GameString(profile.modNameRva);
        FILE* file = nullptr;
        if (!mod.empty()) {
            const auto path = GameString(profile.modPrefixRva) + mod + "\\" + relative;
            fopen_s(&file, path.c_str(), "rb");
        }
        if (!file) fopen_s(&file, relative, "rb");
        return {file, fclose};
    }

    #include "weather.inl"

    bool LoadTable() {
        const auto handle = OpenMapFile("map\\id.tbl");
        auto* file = handle.get();
        if (!file) return false;
        DWORD count = 0;
        if (fread(&count, sizeof(count), 1, file) != 1 || !count || count > 8000000) return false;
        // A row offset counts packed (x start, province ID) pairs, not bytes.
        table.resize(worldHeight + count);
        if (fread(table.data(), sizeof(DWORD), table.size(), file) != table.size() ||
            fgetc(file) != EOF || table[0] != 0) return false;
        const auto* runs = table.data() + worldHeight;
        for (int y = 0; y < worldHeight; ++y) {
            const DWORD end = y + 1 == worldHeight ? count : table[y + 1];
            if (table[y] >= end || end > count || LOWORD(runs[table[y]]) != 0) return false;
            for (DWORD i = table[y] + 1; i < end; ++i) {
                if (LOWORD(runs[i]) < LOWORD(runs[i - 1]) || LOWORD(runs[i]) > worldWidth)
                    return false;
            }
        }
        return true;
    }

    static BYTE Classify(const char* name) {
        if (!name) return unknown;
        if (!_strnicmp(name, "river", 5)) return river;
        if (!_strnicmp(name, "forest", 6)) return land | woods;
        if (!_strnicmp(name, "desert", 6)) return land | desert;
        if (!_strnicmp(name, "sea", 4) || !_strnicmp(name, "ocean", 6)) return ocean;
        if (!_strnicmp(name, "mountain", 8)) return land | mountain;
        if (!_strnicmp(name, "hill", 4) || !_strnicmp(name, "highland", 8)) return land | hill;
        if (!_strnicmp(name, "plains", 6) || !_strnicmp(name, "marsh", 5)) return land;
        return unknown;
    }

    bool UpdateProvinces(int count, const char* const* names, int nameCount, int day) {
        const auto& profile = *activeRenderer;
        bool changed = provinces.size() != static_cast<size_t>(count);
        const bool reload = lastDay >= 0 && day >= 0 && (day < lastDay || day - lastDay > 60);
        provinces.resize(count);
        snowCover.resize(count);
        for (int id = 1; id < count; ++id) {
            const auto* province = records + id * profile.provinceSize;
            const int type = Read<int>(province, profile.terrainOffset);
            BYTE flags = type >= 0 && type < nameCount ? Classify(names[type]) : static_cast<BYTE>(unknown);
            auto& cover = snowCover[id];
            const bool reset = !lastUpdate || reload || !(flags & land);
            const bool cold = (flags & land) && province[profile.winterOffset];
            if (reset || (cold && !cover.target)) cover.winterScale = -1;
            cover.SetWinter(cold, day, reset);
            // The bit marks runs that can carry snow. Keep their geometry when
            // weight reaches zero so the last day never rebuilds all coasts.
            if (cover.phase || cover.target || (!reset && (provinces[id] & winter))) flags |= winter;
            if (provinces[id] != flags) {
                provinces[id] = flags;
                changed = true;
            }
        }
        return changed;
    }

    void FillView(BYTE* view, WORD* ids, int startX, int startY, int stride, int rows) const {
        const auto* runs = table.data() + worldHeight;
        const int scale = 1 << zoom;
        const int period = worldWidth >> zoom;
        for (int y = 0; y < rows; ++y) {
            const int line = (startY + y) * scale;
            const size_t end = line + 1 == worldHeight ? table.size() - worldHeight : table[line + 1];
            BYTE* row = view + y * stride;
            for (int base = -startX; base < stride; base += period) {
                int start = base;
                for (size_t i = table[line]; i < end && start < stride; ++i) {
                    const int next = i + 1 == end ? worldWidth : LOWORD(runs[i + 1]);
                    int stop = base + ((next + scale - 1) >> zoom);
                    if (stop > stride) stop = stride;
                    const int begin = start < 0 ? 0 : start;
                    if (stop > begin) {
                        const size_t id = HIWORD(runs[i]);
                        std::fill_n(ids + y * stride + begin, stop - begin, static_cast<WORD>(id < provinces.size() ? id : 0));
                        std::memset(row + begin, id < provinces.size() ? provinces[id] : static_cast<BYTE>(unknown), stop - begin);
                    }
                    start = stop;
                }
            }
        }
    }

    // Only sea cells take a distance. Rivers and unmapped areas stop propagation.
    static void Approach(BYTE& cell, BYTE neighbor) {
        if (neighbor & land) cell = 1;
        else if (neighbor && neighbor + 1 < cell) cell = static_cast<BYTE>(neighbor + 1);
    }

    static void TraceCoast(BYTE* view, int stride, int rows) {
        for (int y = 0; y < rows; ++y) {
            auto* row = view + y * stride;
            for (int x = 0; x < stride; ++x) {
                if (row[x] != ocean) continue;
                if (x) Approach(row[x], row[x - 1]);
                if (y) Approach(row[x], row[x - stride]);
            }
        }
        for (int y = rows - 1; y >= 0; --y) {
            auto* row = view + y * stride;
            for (int x = stride - 1; x >= 0; --x) {
                if (!row[x] || row[x] > ocean) continue;
                if (x + 1 < stride) Approach(row[x], row[x + 1]);
                if (y + 1 < rows) Approach(row[x], row[x + stride]);
            }
        }
    }

    bool Prepare(int x, int y, int w, int h, int level, DWORD tick, unsigned options) {
        const bool coastEnabled = (options & (Coast | Depth | Ice)) != 0;
        const auto& profile = *activeRenderer;
        const auto* data = Read<const BYTE*>(gameImage, profile.provincesRva);
        const int count = Read<int>(gameImage, profile.provinceCountRva);
        const auto* names = Read<const char* const*>(gameImage, profile.terrainsRva);
        const int types = Read<int>(gameImage, profile.terrainsRva + 8);
        const int mapWidth = Read<int>(gameImage, profile.worldWidthRva);
        const int mapHeight = Read<int>(gameImage, profile.worldHeightRva);
        if (!data || !names || count < 2 || count > 65536 || types < 1 || types > 4096 ||
            mapWidth > 65535 || mapHeight > 65535 || w > 32000000 / h) return false;
        try {
            if (data != records || mapWidth != worldWidth || mapHeight != worldHeight) {
                records = data;
                worldWidth = mapWidth;
                worldHeight = mapHeight;
                provinces.clear();
                lastUpdate = 0;
                lastDay = -1;
                snowCover.clear();
                climates.clear();
                precipitation = false;
                positions.clear();
                table.clear();
                if (!LoadTable()) table.clear();
            }
            if (table.empty()) return false;
            const bool edges = (options & (Borders | Raised | Home | Selected | War)) != 0;
            snowChanged = false;
            bool changed = false;
            const int day = CurrentDay();
            const bool storms = (options & Storms) != 0;
            const bool forecast = storms && (!precipitation || day != lastDay || climates.size() != static_cast<size_t>(count));
            if (forecast && climates.size() != static_cast<size_t>(count)) LoadClimates(count);
            precipitation = storms;
            const bool terrainNow = Read<int>(gameImage, profile.layerFlagsRva - sizeof(DWORD)) == 0;
            const bool modeChanged = terrainNow != terrainMode;
            terrainMode = terrainNow;
            if (modeChanged || provinces.size() != static_cast<size_t>(count) || day != lastDay || tick - lastUpdate >= 500) {
                changed = UpdateProvinces(count, names, types, day);
                lastUpdate = tick;
                lastDay = day;
            }
            // The game updates winter flags in batches. Interpolate independently of the polling interval.
            const int elapsed = static_cast<int>((std::min)(tick - lastSnowTick, 100UL));
            lastSnowTick = tick;
            meltingOrFreezing = weatherChanged = false;
            for (size_t id = 1; id < snowCover.size(); ++id) {
                auto& cover = snowCover[id];
                if (forecast)
                    cover.intensity = (provinces[id] & land) && !(provinces[id] & desert) ? climates[id].Intensity(day) : 0;
                cover.weatherChanged = false;
                if (!cover.phase && !cover.target && !cover.weight) {
                    cover.changed = false;
                } else {
                    cover.Advance(elapsed, day);
                    snowChanged |= cover.changed;
                    meltingOrFreezing |= cover.phase != cover.Goal(day);
                }
                if (storms && (forecast || cover.changed)) {
                    const BYTE zone = Snowpack::Zone(cover.intensity, cover.weight);
                    cover.weatherChanged = cover.zone != zone;
                    cover.zone = zone;
                    weatherChanged |= cover.weatherChanged;
                }
                if (terrainMode && (options & Snow) && (cover.phase || cover.target)) {
                    const auto* province = records + id * profile.provinceSize;
                    const int scale = province[0x64] & 31;
                    if (cover.target && province[profile.winterOffset] && scale != 27 && scale < 30)
                        cover.winterScale = scale;
                    cover.changed |= cover.terrainScale != scale;
                    snowChanged |= cover.changed;
                    cover.terrainScale = scale;
                }
            }
            if (withEdges != edges) {
                changed = true;
                withEdges = edges;
            }
            x %= worldWidth >> level;
            const bool moved = changed || left != x || top != y || width != w || height != h ||
                               zoom != level || withCoast != coastEnabled;
            if (moved) {
                if (changed || width != w || zoom != level || withCoast != coastEnabled) ++terrainVersion;
                left = x;
                top = y;
                width = w;
                height = h;
                zoom = level;
                withCoast = coastEnabled;
            }
            Snapshot(options, tick, changed);
            colorChanged |= modeChanged;
            ProjectMarkers();
            return true;
        } catch (const std::bad_alloc&) {
            table.clear();
            return false;
        }
    }

    // The texture repeats every 512 world pixels. Its coordinates stay fixed
    // while the player scrolls and zooms. A slope faces the light from the NW.
    struct Pattern {
        struct Sample {
            signed char slope;
            BYTE elevation;
            BYTE grain;
        };
        Sample tile[512][512];
        WORD wind[512 * 512];

        static int Noise(int x, int y, int size) {
            const int dx = x & (size - 1), dy = y & (size - 1);
            auto value = [size](int u, int v) {
                return static_cast<int>(Mix((u & 511) + (v & 511) * 512 + size * 262144) & 255);
            };
            x -= dx;
            y -= dy;
            const int a = value(x, y) * (size - dx) + value(x + size, y) * dx;
            const int b = value(x, y + size) * (size - dx) + value(x + size, y + size) * dx;
            return (a * (size - dy) + b * dy) / (size * size);
        }

        Pattern() {
            for (int y = 0; y < 512; ++y) {
                for (int x = 0; x < 512; ++x) {
                    const int n = (Noise(x, y, 32) * 3 + Noise(x, y, 16) * 2 + Noise(x, y, 8)) / 6;
                    const int ridge = 255 - 2 * (n < 128 ? 127 - n : n - 128);
                    auto& sample = tile[y][x];
                    sample.elevation = static_cast<BYTE>((ridge * 3 + Noise(x, y, 64)) / 4);
                    sample.grain = static_cast<BYTE>((Mix(x + y * 512) & 255) * 3 / 4 +
                                                     Noise(x, y * 4, 16) / 4);
                }
            }
            for (int y = 0; y < 512; ++y) {
                for (int x = 0; x < 512; ++x) {
                    const int slope = tile[(y + 2) & 511][(x + 2) & 511].elevation -
                                      tile[(y - 2) & 511][(x - 2) & 511].elevation;
                    auto& sample = tile[y][x];
                    sample.slope = static_cast<signed char>(slope / 2);
                    wind[y * 512 + x] = static_cast<WORD>(sample.elevation | (sample.grain << 8));
                }
            }
        }
    };

    static const Pattern& Textures() {
        static const Pattern pattern;
        return pattern;
    }

    static WORD Shoal(WORD pixel, int distance, const Pattern::Sample& sample, DWORD tick,
                      int strength, bool rgb555) {
        const int phase = static_cast<int>((tick / 16 + sample.elevation * 2 + distance * 42) & 255);
        const int pulse = phase < 128 ? phase : 255 - phase;
        const int breaker = (pulse + sample.grain / 4 - 88) * (5 - distance);
        const int foam = distance < 5 && breaker > 0 ? breaker / 20 : 0;
        const int light = strength > 10 ? 2 : 1;
        pixel = Blend(pixel, 12, 27, 26, (10 - distance) * light / 2, rgb555);
        return foam ? Blend(pixel, 30, 31, 31, foam * light / 2, rgb555) : pixel;
    }


    // Index cached strips by world row so a vertical pan only builds the new
    // strips at the edges. Horizontal padding absorbs short sideways pans.
    struct Band {
        static constexpr int lines = 64;
        int first = 0, rows = 0;
        int originX = 0, originY = 0, stride = 0;
        int offsetX = 0, offsetY = 0;
        unsigned version = 0;
        std::vector<BYTE> terrain;
        std::vector<WORD> ids;
        struct Edge { int index; WORD other; signed char direction; BYTE distance; };
        std::vector<Edge> edges;
        size_t edgeStart[lines + 2 * ocean + 1]{};

        // Keep geometry separate from ownership. A capture only changes the snapshot.
        void TraceEdges(int count) {
            edges.clear();
            for (int y = 0; y < count; ++y) {
                edgeStart[y] = edges.size();
                for (int x = 3; x < stride - 3; ++x) {
                    const int i = y * stride + x;
                    const WORD id = ids[i];
                    if (!id || !(terrain[i] & land)) continue;
                    for (int d = 1; d <= 3; ++d) {
                        const int delta = ids[i - d] != id ? -d :
                            (y >= d && ids[i - d * stride] != id) ? -d * stride :
                            ids[i + d] != id ? d :
                            (y + d < count && ids[i + d * stride] != id) ? d * stride : 0;
                        if (!delta) continue;
                        edges.push_back({i, ids[i + delta], static_cast<signed char>(delta < 0 ? 1 : -1),
                                         static_cast<BYTE>(d)});
                        break;
                    }
                }
            }
            edgeStart[count] = edges.size();
        }
        std::vector<int> shore, streams;
        struct LandRun { int left, right; WORD id; };
        std::vector<LandRun> landRuns;
        size_t landStart[lines + 2 * ocean + 1]{};

        template<typename DrawRange>
        void ChangedRuns(const Landscape& map, int y, int first, int end, bool weather, DrawRange draw) const {
            if (landRuns.empty() || !(weather ? map.weatherChanged : map.snowChanged)) return;
            const int line = offsetY + y;
            for (size_t j = landStart[line]; j < landStart[line + 1]; ++j) {
                const auto& run = landRuns[j];
                const auto& snow = map.snowCover[run.id];
                if (!(weather ? snow.weatherChanged : snow.changed)) continue;
                const int a = (std::max)(first, run.left - offsetX);
                const int b = (std::min)(end, run.right - offsetX);
                if (b > a) draw(a, b);
            }
        }

        bool WeatherDirty(const Landscape& map) const {
            if (version != map.terrainVersion) return true;
            if (!map.weatherChanged || landRuns.empty()) return false;
            for (size_t i = landStart[offsetY]; i < landStart[offsetY + rows]; ++i) {
                const auto& run = landRuns[i];
                if (run.right > offsetX && run.left < offsetX + map.width && map.snowCover[run.id].weatherChanged)
                    return true;
            }
            return false;
        }
        std::vector<WORD> shaded;

        // Only a sea province or one of its shallow-water distances can reflect light.
        static constexpr bool IsSea(BYTE type) { return type > unknown && type <= ocean; }

        void CopySea(WORD* out, int width, int pitch) const {
            const auto one = _mm_set1_epi8(1);
            const auto last = _mm_set1_epi8(ocean - 1);
            for (int y = 0; y < rows; ++y) {
                const auto* row = terrain.data() + (offsetY + y) * stride + offsetX;
                int x = 0;
                for (; x + 16 <= width; x += 16) {
                    const auto t = _mm_loadu_si128(reinterpret_cast<const __m128i*>(row + x));
                    const auto u = _mm_sub_epi8(t, one);
                    const auto sea = _mm_cmpeq_epi8(_mm_min_epu8(u, last), u);
                    out[x / 16] = static_cast<WORD>(_mm_movemask_epi8(sea));
                }
                for (int j = x / 16; j < pitch; ++j) out[j] = 0;
                for (; x < width; ++x)
                    if (IsSea(row[x])) out[x / 16] |= static_cast<WORD>(1u << (x & 15));
                out += pitch;
            }
        }

        const BYTE* Prepare(const Landscape& map) {
            const int radius = map.withCoast ? (ocean - 1) >> map.zoom : 0;
            const int pad = (std::max)(3, radius);
            const int period = map.worldWidth >> map.zoom;
            const int y = map.top + first;
            const int block = y - y % lines;
            const int startY = (std::max)(0, block - pad);
            offsetX = (map.left - originX + period) % period;
            if (version != map.terrainVersion || originY != startY ||
                offsetX < pad || offsetX + map.width + pad > stride) {
                version = 0;
                const int margin = (std::min)(192, period / 4) + pad;
                stride = map.width + 2 * margin;
                originX = (map.left + period - margin) % period;
                originY = startY;
                offsetX = margin;
                const int bottom = (std::min)(map.worldHeight >> map.zoom, block + lines + pad);
                const int count = bottom - originY;
                terrain.resize(stride * count);
                ids.resize(stride * count);
                map.FillView(terrain.data(), ids.data(), originX, originY, stride, count);
                if (map.withEdges) TraceEdges(count);
                else edges.clear();
                streams.clear();
                landRuns.clear();
                for (int line = 0; line < count; ++line) {
                    landStart[line] = landRuns.size();
                    const int start = line * stride;
                    for (int col = 0; col < stride;) {
                        const int i = start + col;
                        const int firstCol = col++;
                        if (terrain[i] == river) streams.push_back(i);
                        if (!(terrain[i] & land)) continue;
                        const WORD id = ids[i];
                        while (col < stride && ids[start + col] == id) ++col;
                        landRuns.push_back({firstCol, col, id});
                    }
                }
                landStart[count] = landRuns.size();
                shore.clear();
                if (map.withCoast) {
                    TraceCoast(terrain.data(), stride, count);
                    for (int i = 0; i < stride * count; ++i) {
                        const int type = terrain[i];
                        if (type > 0 && type <= pad) shore.push_back(i);
                    }
                }
                version = map.terrainVersion;
            }
            offsetY = y - originY;
            return terrain.data() + offsetY * stride + offsetX;
        }
    };

    // One byte per weather pixel. 0 skips ink and rivers, 1 is sea, 2 desert,
    // Land packs regional intensity and the local snow fraction into one byte.
    void CopyZones(const Band& band, const InputRow* source, const WaterMask& mask,
                   WORD* zones, int pitch, const WORD* previous, int dx, int dy) const {
        const int begin = (std::max)(0, -dx);
        const int end = (std::min)(width, width - dx);
        for (int y = 0; y < band.rows; ++y) {
            const int start = (band.offsetY + y) * band.stride + band.offsetX;
            const auto* flags = band.terrain.data() + start;
            const auto* ids = band.ids.data() + start;
            const auto* raw = source[y].pixels;
            auto* out = reinterpret_cast<BYTE*>(zones + y * pitch);
            const auto update = [&](int first, int last) {
                for (int x = first; x < last; ++x) {
                    const BYTE t = flags[x];
                    if (!(t & land)) out[x] = Band::IsSea(t) ? 1 : 0;
                    else if (!mask.land[raw[x]]) out[x] = 0;
                    else if (t & desert) out[x] = 2;
                    else out[x] = snowCover[ids[x]].zone;
                }
            };
            if (previous && source[y].unchanged && begin < end) {
                const int srcY = band.first + y + dy;
                const auto* prior = reinterpret_cast<const BYTE*>(previous + srcY * pitch);
                std::memcpy(out + begin, prior + (begin + dx), end - begin);
                band.ChangedRuns(*this, y, begin, end, true, update);
                if (begin) update(0, begin);
                if (end < width) update(end, width);
            } else update(0, width);
        }
    }

    void Draw(Band& band, const InputRow* inputs, WORD* pixels, const WaterMask& mask, DWORD tick,
              bool rgb555, bool reuse, int dx, unsigned options) const {
        const auto& pattern = Textures();
        const bool same = reuse && band.version == terrainVersion;
        const auto* view = band.Prepare(*this);
        const int scale = 1 << zoom;
        const int shift = rgb555 ? 10 : 11;
        const bool shade = (options & (Land | Depth | Autumn | Occupied)) || (options >> gpuFirst) >= OldAtlas;
        // A world row keeps its slot when a vertical pan clips the top of a band.
        if (shade) band.shaded.resize(width * Band::lines);
        const int begin = (std::max)(0, -dx);
        const int end = (std::min)(width, width - dx);
        const size_t bytes = width * sizeof(WORD);
        for (int y = 0; y < band.rows; ++y) {
            WORD* row = pixels + y * width;
            const auto& input = inputs[y];
            if (!shade) {
                std::memcpy(row, input.pixels, bytes);
                continue;
            }
            const int worldY = top + band.first + y;
            WORD* cached = band.shaded.data() + (worldY % Band::lines) * width;
            const auto* flags = view + y * band.stride;
            const auto* ids = band.ids.data() + (band.offsetY + y) * band.stride + band.offsetX;
            const auto* samples = pattern.tile[(worldY * scale) & 511];
            const auto shadeRange = [&](int first, int last) {
                std::memcpy(row + first, input.pixels + first, (last - first) * sizeof(WORD));
                ShadeLand(row, flags, ids, samples, worldY * scale, mask, rgb555, shift, scale, options, first, last);
            };
            if (same && input.unchanged && begin < end) {
                std::memcpy(row + begin, cached + (begin + dx), (end - begin) * sizeof(WORD));
                if (options & (Snow | Autumn)) {
                    band.ChangedRuns(*this, y, begin, end, false, [&](int first, int last) {
                        shadeRange(first, last);
                        if (!dx) std::memcpy(cached + first, row + first, (last - first) * sizeof(WORD));
                    });
                }
                if (!dx) continue;
                if (begin) shadeRange(0, begin);
                if (end < width) shadeRange(end, width);
            } else shadeRange(0, width);
            std::memcpy(cached, row, bytes);
        }
        Decorate(band, inputs, pixels, mask, pattern, tick, rgb555, options);
        if (!(options & (Coast | Ice))) return;
        // Animate only pixels recorded as shallow water when the camera moved.
        for (int i : band.shore) {
            const int y = i / band.stride - band.offsetY;
            const int x = i % band.stride - band.offsetX;
            if (y < 0 || y >= band.rows || x < 0 || x >= width) continue;
            WORD& pixel = pixels[y * width + x];
            if (const int strength = mask.strength[inputs[y].pixels[x]]) {
                const auto& sample = pattern.tile[((top + band.first + y) * scale) & 511][((left + x) * scale) & 511];
                const int distance = band.terrain[i] * scale;
                if ((options & Ice) && band.terrain[i] <= 3 && sample.elevation > 148) {
                    const auto ice = [&](int j) { return snowCover[band.ids[j]].weight; };
                    for (int d = 1; d <= 3; ++d) {
                        int amount = (std::max)(ice(i - d), ice(i + d));
                        if (band.offsetY + y >= d) amount = (std::max)(amount, ice(i - d * band.stride));
                        if (i + d * band.stride < static_cast<int>(band.terrain.size()))
                            amount = (std::max)(amount, ice(i + d * band.stride));
                        if (!amount) continue;
                        pixel = Blend(pixel, 26, 30, 31, (12 + sample.grain / 16) * amount / 256, rgb555);
                        break;
                    }
                }
                if ((options & Coast) && distance < ocean)
                    pixel = Shoal(pixel, distance, sample, tick, strength, rgb555);
            }
        }
    }

    #include "atlas.inl"
    #include "activity.inl"

    void ShadeLand(WORD* row, const BYTE* flags, const WORD* ids, const Pattern::Sample* samples, int wy,
                   const WaterMask& mask, bool rgb555, int shift, int scale, unsigned options,
                   int first, int last) const {
        const unsigned grade = options >> gpuFirst;
        const int affected = ((options & (Paper | Occupied | Autumn)) || grade >= OldAtlas ? int(land) : 0) |
                             ((options & Relief) ? (mountain | hill) : 0) |
                             ((options & Snow) ? int(winter) : 0);
        for (int x = first; x < last; ++x) {
            const int type = flags[x];
            const WORD raw = row[x];
            if ((options & Depth) && type > 0 && type <= ocean && mask.strength[raw]) {
                const int depth = (std::min)(10, type * scale);
                const auto& water = samples[((left + x) * scale) & 511];
                row[x] = Blend(row[x], 2, 6, 14, (depth * 3 + water.elevation / 36) / 4, rgb555);
            }
            if (!(type & affected)) {
                if (grade >= OldAtlas && type && !(type & land) &&
                    (mask.strength[raw] || (type == river && mask.land[raw])))
                    row[x] = Grade(row[x], grade, true, rgb555);
                continue;
            }
            WORD pixel = row[x];
            const auto& sample = samples[((left + x) * scale) & 511];
            if (terrainMode && (options & Snow) && (type & winter)) {
                pixel = snowCover[ids[x]].ThawColor(raw, mask, rgb555, sample.grain);
                row[x] = pixel;
            }
            const int visibility = mask.land[raw];
            if (!visibility) continue;
            const int r = (pixel >> shift) & 31;
            const int b = pixel & 31;
            if (r + b < 7 || (r >= 30 && b >= 26)) continue;
            if (options & Paper) {
                if (sample.grain > 184) pixel = Blend(pixel, 31, 28, 19, visibility + 1, rgb555);
                else if (sample.grain < 78) pixel = Blend(pixel, 12, 7, 3, visibility, rgb555);
            }
            const int altitude = (type & mountain) ? 2 : ((type & hill) ? 1 : 0);
            if ((options & Relief) && altitude) {
                const int light = sample.slope * altitude * visibility / (10 + 5 * zoom);
                if (light) pixel = Tint(pixel, light < -10 ? -10 : (light > 10 ? 10 : light), rgb555);
            }
            if ((options & Snow) && (type & winter)) {
                const int frost = sample.elevation + sample.grain / 4 + altitude * 15 - 158;
                if (frost > 0) {
                    // Stable spatial rounding prevents a whole province crossing a 16-bit shade at once.
                    const int opacity = (std::min)(120, frost) * visibility * snowCover[ids[x]].weight;
                    const int weight = (opacity + sample.grain * 16) >> 12;
                    if (weight) pixel = Blend(pixel, 28, 30, 31, weight, rgb555);
                }
            }
            if (grade >= OldAtlas) pixel = Grade(pixel, grade, false, rgb555);
            if ((options & Occupied) && ((((left + x) * scale + wy) & 15) < (zoom >= 3 ? 5 : 3)) &&
                realms[ids[x]].OccupiedByEnemy()) pixel = Blend(pixel, 8, 2, 3, 10, rgb555);
            if ((options & Autumn) && (type & woods) && autumn) {
                const int warm = 256 - snowCover[ids[x]].weight;
                pixel = Blend(pixel, 28, 10 + sample.grain / 32, 3,
                              autumn * (sample.elevation + 90) * warm / (330 * 256), rgb555);
            }
            row[x] = pixel;
        }
    }
};
