// Included inside Water. One immutable image for the game thread, one job
// in flight at most. A slow effect cannot queue up old frames.
struct MapView {
    int left, top, width, height, worldWidth, zoom;
    bool rgb555;
    unsigned options;
    DWORD tick;
    bool oceanLight, gpuWeather, compose;

    unsigned CpuOptions() const { return gpuWeather ? options & ~Atmosphere : options; }

    unsigned LandStyle() const { return (options & (Land | Depth | Occupied | Autumn | (7u << gpuFirst))) | (rgb555 ? 256u : 0u); }

    bool Compatible(const MapView& other) const {
        return options == other.options && zoom == other.zoom && rgb555 == other.rgb555 &&
               worldWidth == other.worldWidth && oceanLight == other.oceanLight && gpuWeather == other.gpuWeather && compose == other.compose;
    }
};

struct MapFrames {
    struct Frame {
        MapView view{};
        std::vector<InputRow> rows;
        std::vector<WORD> output, zones;
        DWORD generation = 0, zoneGeneration = 0, originalGeneration = 0;
        WORD* original = nullptr;
        unsigned terrainVersion = 0;
    };
    Frame ready, job;
    // CPU composition alternates slots per row. GPU composition needs each
    // snapshot contiguous, so it alternates entire halves of the same allocation.
    std::vector<WORD> sources;
    enum State { idle, running, complete };
    std::atomic<State> state{idle};
    HMODULE library = nullptr;
    Landscape landscape;
    WaterMask mask{};
    std::vector<Landscape::Band> bands;
    unsigned previousStyle = 0;
    LONGLONG elapsed = 0;
    bool terrain = false;
    bool reuse = false, reuseZones = false, overlapZones = false;
    int shiftX = 0;

    // All reads from FTG memory happen here, before dispatch. Do not change
    // the palette or the decoded province table while a worker is using it.
    bool Begin(const MapView& view, const WORD* palette) {
        const auto status = state.load(std::memory_order_acquire);
        if (status == running) return false;
        if (status == complete) {
            if (Video::performanceLog) Video::timing.background.Add(elapsed);
            if (reuseZones) ready.zones.swap(job.zones);
            std::swap(ready, job);
            state.store(idle, std::memory_order_relaxed);
        }
        const auto& last = ready.view;
        const bool stationary = view.Compatible(last) && view.left == last.left && view.top == last.top &&
                                view.width == last.width && view.height == last.height;
        const bool animation = (view.CpuOptions() & (Coast | Glints | Waves | Shadows | CloudLayer | Rivers | Atmosphere | War | Activity)) != 0;
        const DWORD interval = animation ? 30 : ((view.options & (Snow | Weather)) && landscape.meltingOrFreezing ? 60 : 250);
        // A day change may also change FTG's base colors. Capture the new
        // terrain promptly instead of waiting up to 250 ms on a static view.
        if (stationary && view.tick - last.tick < interval &&
            (!(view.options & (Snow | Storms)) || !ready.terrainVersion || Landscape::CurrentDay() == landscape.lastDay))
            return false;
        if (view.width > 32000000 / view.height) return false;
        try {
            job.rows.resize(view.height);
            if (view.width != last.width || view.height != last.height || view.compose != last.compose) {
                sources.resize(size_t(view.width) * view.height * 2);
                ready.view = {};
                ready.original = nullptr;
            }
        } catch (const std::bad_alloc&) {
            return false;
        }
        job.view = view;
        // Two captures may share the same coarse GetTickCount timestamp during fast pans.
        job.generation = ready.generation + 1;
        job.original = nullptr;
        if (view.compose) {
            job.original = sources.data();
            if (job.original == ready.original) job.original += size_t(view.width) * view.height;
            shiftX = ScrollDelta(view.left - last.left, view.worldWidth);
        }
        terrain = (view.oceanLight || view.options & (Land | Coast | Rivers | Depth | Weather | Politics | Activity) || (view.options >> gpuFirst) >= OldAtlas) &&
            landscape.Prepare(view.left, view.top, view.width, view.height, view.zoom, view.tick, view.options);
        const bool changed = (terrain || (view.options & (Waves | Glints))) && mask.Refresh(palette);
        job.terrainVersion = landscape.terrainVersion;
        overlapZones = terrain && view.Compatible(last) && !ready.zones.empty() &&
            ready.terrainVersion == job.terrainVersion && (!view.gpuWeather || !changed);
        reuseZones = stationary && overlapZones;
        reuse = terrain && !changed && !landscape.colorChanged && previousStyle == view.LandStyle();
        previousStyle = 0;
        return true;
    }

    // The game can change fog, province colors and borders between snapshots.
    // Replace a pixel only while its underlying map color is still identical.
    template<bool Capture>
    static bool CompositeRow(WORD* row, const WORD* source, const WORD* output, int width, WORD* slot) {
        auto equal = _mm_set1_epi16(-1);
        int x = 0;
        for (; x + 8 <= width; x += 8) {
            const auto now = _mm_loadu_si128(reinterpret_cast<const __m128i*>(row + x));
            const auto before = _mm_loadu_si128(reinterpret_cast<const __m128i*>(source + x));
            const auto after = _mm_loadu_si128(reinterpret_cast<const __m128i*>(output + x));
            const auto match = _mm_cmpeq_epi16(now, before);
            if constexpr (Capture) {
                _mm_storeu_si128(reinterpret_cast<__m128i*>(slot + x), now);
                equal = _mm_and_si128(equal, match);
            }
            const auto result = _mm_or_si128(_mm_and_si128(match, after), _mm_andnot_si128(match, now));
            _mm_storeu_si128(reinterpret_cast<__m128i*>(row + x), result);
        }
        bool same = _mm_movemask_epi8(equal) == 0xffff;
        for (; x < width; ++x) {
            if constexpr (Capture) slot[x] = row[x];
            if (row[x] == source[x]) row[x] = output[x];
            else same = false;
        }
        return same;
    }

    static constexpr int ScrollDelta(int dx, int period) {
        return dx > period / 2 ? dx - period : (dx < -period / 2 ? dx + period : dx);
    }

    // Compare the captured terrain on the background worker, outside FTG's surface lock.
    void PrepareOriginal() {
        const auto& v = job.view;
        const auto& prior = ready.view;
        const int dy = v.top - prior.top;
        const int x = (std::max)(0, -shiftX);
        const int count = v.width - std::abs(shiftX);
        const bool compare = ready.original && v.Compatible(prior) && count > 0;
        bool identical = compare && !shiftX && !dy;
        for (int y = 0; y < v.height; ++y) {
            const auto* row = job.original + y * v.width;
            const int srcY = y + dy;
            const bool match = compare && srcY >= 0 && srcY < prior.height &&
                !std::memcmp(row + x, ready.original + srcY * prior.width + (x + shiftX), count * sizeof(WORD));
            job.rows[y] = {row, match};
            identical &= match;
        }
        job.originalGeneration = identical ? ready.originalGeneration : job.generation;
    }

    void Composite(const MapView& view, WORD* map, int pitch, bool capture) {
        const auto& old = ready.view;
        const bool display = view.Compatible(old) && view.tick - old.tick <= 1000;
        if (!capture && !display) return;
        const int dx = ScrollDelta(view.left - old.left, view.worldWidth);
        const int dy = view.top - old.top;
        if (capture) shiftX = dx;
        const int x = (std::max)(0, -dx);
        const int count = (std::min)(view.width, old.width - dx) - x;
        const bool aligned = display && !dx && !dy && old.width == view.width;
        const size_t bytes = view.width * sizeof(WORD);
        const auto processRows = [&](int first, int end) {
            if (view.compose) {
                if (pitch == view.width)
                    std::memcpy(job.original + first * pitch, map + first * pitch, (end - first) * bytes);
                else for (int y = first; y < end; ++y)
                    std::memcpy(job.original + y * view.width, map + y * pitch, bytes);
                return;
            }
            for (int y = first; y < end; ++y) {
                WORD* row = map + y * pitch;
                const WORD* prior = y < old.height ? ready.rows[y].pixels : nullptr;
                if (aligned && prior && !std::memcmp(row, prior, bytes)) {
                    if (capture) job.rows[y] = {prior, true};
                    std::memcpy(row, ready.output.data() + y * old.width, bytes);
                    continue;
                }
                const int srcY = y + dy;
                const WORD* previous = display && count > 0 && srcY >= 0 && srcY < old.height
                    ? ready.rows[srcY].pixels : nullptr;
                WORD* slot = nullptr;
                if (capture) {
                    slot = sources.data() + 2 * y * view.width;
                    if (prior == slot) slot += view.width;
                    job.rows[y] = {slot, false};
                }
                if (!previous) {
                    if (capture) std::memcpy(slot, row, bytes);
                    continue;
                }
                const int col = x + dx;
                const WORD* output = ready.output.data() + srcY * old.width + col;
                if (!capture) {
                    CompositeRow<false>(row + x, previous + col, output, count, nullptr);
                    continue;
                }
                // During a pan capture the original pixels and compare the overlap in one pass.
                if (x) std::memcpy(slot, row, x * sizeof(WORD));
                const int stop = x + count;
                if (stop < view.width)
                    std::memcpy(slot + stop, row + stop, (view.width - stop) * sizeof(WORD));
                job.rows[y].unchanged = CompositeRow<true>(row + x, previous + col, output, count, slot + x);
            }
        };
        // At high resolutions split the memory traffic into four contiguous
        // strips. No worker calls FTG or DirectDraw, or touches a neighbor's slot.
        if (size_t(view.width) * view.height < 1024 * 1024) {
            processRows(0, view.height);
        } else {
            constexpr int strips[] = {0, 1, 2, 3};
            std::for_each(std::execution::par, std::begin(strips), std::end(strips), [&](int i) {
                processRows(i * view.height / 4, (i + 1) * view.height / 4);
            });
        }
    }

    void Render() {
        const auto& v = job.view;
        constexpr int lines = Landscape::Band::lines;
        const int slots = (v.height + lines - 1) / lines + 1;
        bands.resize(slots);
        for (auto& band : bands) band.rows = 0;
        for (int y = 0; y < v.height;) {
            const int worldY = v.top + y;
            auto& band = bands[(worldY / lines) % slots];
            band.first = y;
            band.rows = (std::min)(lines - worldY % lines, v.height - y);
            y += band.rows;
        }
        if (v.compose) PrepareOriginal();
        job.output.resize(v.width * v.height);
        const int stride = v.gpuWeather ? Video::ZoneStride(v.width) : Video::SeaStride(v.width);
        if (reuseZones && v.gpuWeather)
            reuseZones = std::all_of(job.rows.begin(), job.rows.end(),
                [](const InputRow& row) { return row.unchanged; }) &&
                std::none_of(bands.begin(), bands.end(), [&](const Landscape::Band& band) {
                    return band.rows && band.WeatherDirty(landscape);
                });
        job.zoneGeneration = reuseZones ? ready.zoneGeneration : job.generation;
        if (!reuseZones && (v.oceanLight || v.gpuWeather) && terrain)
            job.zones.resize(stride * v.height);
        else job.zones.clear();
        const Clouds* clouds = nullptr;
        if (v.options & (CloudLayer | Shadows)) {
            static const Clouds sky;
            clouds = &sky;
        }
        auto* map = job.output.data();
        const auto drawBand = [&](Landscape::Band& band) {
            if (!band.rows) return;
            WORD* row = map + band.first * v.width;
            const int worldY = v.top + band.first;
            const auto* inputs = job.rows.data() + band.first;
            bool filled = false;
            if (terrain) {
                try {
                    landscape.Draw(band, inputs, row, mask, v.tick, v.rgb555, reuse, shiftX, v.CpuOptions());
                    if (!job.zones.empty()) {
                        auto* zones = job.zones.data() + band.first * stride;
                        if (v.gpuWeather) {
                            const int dy = v.top - ready.view.top;
                            landscape.CopyZones(band, inputs, mask, zones, stride,
                                overlapZones ? ready.zones.data() : nullptr, shiftX, dy);
                        } else band.CopySea(zones, v.width, stride);
                    }
                    filled = true;
                } catch (const std::bad_alloc&) {
                    band.version = 0;
                }
            }
            if (!filled) {
                if (!job.zones.empty())
                    std::fill_n(job.zones.data() + band.first * stride, band.rows * stride, WORD{});
                for (int y = 0; y < band.rows; ++y)
                    std::memcpy(row + y * v.width, inputs[y].pixels, v.width * sizeof(WORD));
            }
            if (v.options & (Waves | Glints))
                DrawWaves(job.rows.data(), map, v.width, v.width, v.height, v.left, v.top, v.worldWidth, v.tick,
                          v.rgb555, mask, band.first, band.first + band.rows, v.options);
            if (v.options & Shadows)
                clouds->Draw(clouds->shadows, row, v.width, v.width, band.rows,
                             v.left - (16 >> v.zoom), worldY - (12 >> v.zoom), v.tick, v.rgb555);
            if (v.options & CloudLayer)
                clouds->Draw(clouds->texture, row, v.width, v.width, band.rows, v.left, worldY, v.tick, v.rgb555);
            if (terrain && (v.options & Activity))
                landscape.DrawActivity(row, band, v.tick, v.rgb555);
        };
        std::for_each(std::execution::par, bands.begin(), bands.end(), drawBand);
        // A recolored row can leave the weather mask byte-for-byte identical.
        // Keep the existing GPU copy in that case, even after a terrain refresh.
        if (!job.zones.empty() && job.zones.size() == ready.zones.size() &&
            v.Compatible(ready.view) && v.left == ready.view.left && v.top == ready.view.top &&
            v.width == ready.view.width && v.height == ready.view.height &&
            !std::memcmp(job.zones.data(), ready.zones.data(), job.zones.size() * sizeof(WORD)))
            job.zoneGeneration = ready.zoneGeneration;
        if (terrain) previousStyle = v.LandStyle();
    }

    void Finish() noexcept {
        try {
            const auto began = Video::MapTiming::Now();
            Render();
            elapsed = Video::MapTiming::Now() - began;
            state.store(complete, std::memory_order_release);
        } catch (const std::bad_alloc&) {
            state.store(idle, std::memory_order_release);
        }
    }

    static void CALLBACK Worker(PTP_CALLBACK_INSTANCE instance, void* context) {
        auto& self = *static_cast<MapFrames*>(context);
        FreeLibraryWhenCallbackReturns(instance, self.library);
        self.Finish();
    }

    void Submit() {
        // Keep the DLL alive through the callback, including explicit unload.
        state.store(running, std::memory_order_release);
        if (GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS,
                               reinterpret_cast<LPCWSTR>(&gameImage), &library)) {
            if (TrySubmitThreadpoolCallback(Worker, this, nullptr)) return;
            FreeLibrary(library);
        }
        Finish();
    }
};
