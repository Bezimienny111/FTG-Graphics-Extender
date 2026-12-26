// Included in Landscape. Read game objects on the map thread only.
// In both builds the late province fields have fixed offsets from winter.
    struct Point { int x, y; };
    struct Marker {
        Point center;
        unsigned flags, seed;
        int dx, dy;
        DWORD age;
    };
    struct Position {
        int province;
        Point anchor;
        int dx, dy;
        DWORD moved, seen;
    };
    std::unordered_map<DWORD, Position> positions;
    std::vector<Marker> markers, worldMarkers;
    DWORD previousTick = 0;

    static constexpr int AutumnWeight(int month, int day) {
        const int date = month * 30 + day;
        if (date < 225 || date >= 345) return 0;
        return (date <= 285 ? date - 225 : 345 - date) / 3;
    }

    struct Events {
        bool town, siege, combat;
        DWORD units[32];
        int count;
    };

    // Optional linked objects can disappear during a session transition.
    // Keep exception handling local to reads of those objects.
    static Events ReadEvents(const BYTE* record, const BYTE* winterField, unsigned options, int layers) {
        Events result{};
        __try {
            const BYTE* town = Read<const BYTE*>(winterField, 0x2c);
            if (town && (layers & 0x10)) {
                result.town = town[0x2c] != 0;
                if (options & (Siege | War)) {
                    const BYTE* conflict = Read<const BYTE*>(town, 0x30);
                    if (conflict) {
                        const int phase = Read<int>(conflict, 0x2c);
                        result.siege = phase == 5 || (phase == 4 && Read<DWORD>(conflict, 0x54));
                    }
                }
            }
            if ((layers & 1) && (options & (Battle | War))) {
                const BYTE* fights = Read<const BYTE*>(record, 0xac);
                result.combat = fights && Read<int>(fights, 12) > 0;
            }
            if ((layers & 1) && (options & (March | Wake))) {
                const auto* list = Read<const BYTE*>(record, 0xc0);
                const auto* node = list ? Read<const BYTE*>(list, 4) : nullptr;
                for (int j = 0; node && j < 32; ++j) {
                    const BYTE* unit = Read<const BYTE*>(node, 0);
                    if (unit && unit[0x6e]) result.units[result.count++] = reinterpret_cast<DWORD>(unit);
                    node = Read<const BYTE*>(node, 8);
                }
            }
        } __except (EXCEPTION_EXECUTE_HANDLER) {
            result = {};
        }
        return result;
    }

    bool Valid(Point point) const {
        return point.x >= 0 && point.x < worldWidth && point.y >= 0 && point.y < worldHeight &&
               (point.x || point.y);
    }

    void Mark(Point point, unsigned flags, int id, int dx = 0, int dy = 0, DWORD age = 0) {
        if (!flags || !Valid(point)) return;
        worldMarkers.push_back({point, flags, Mix(id), dx, dy, age});
    }

    void ProjectMarkers() {
        markers.clear();
        const int period = worldWidth >> zoom;
        for (auto m : worldMarkers) {
            const int y = (m.center.y >> zoom) - top;
            if (y < -64 || y >= height + 64) continue;
            int x = (m.center.x >> zoom) - left;
            if (x < -64) x += period;
            if (x >= period - 64) x -= period;
            for (; x < width + 64; x += period) {
                m.center = {x, y};
                markers.push_back(m);
            }
        }
    }

    void Tracks(const Events& events, Point point, int id, DWORD tick, unsigned flags) {
        if (!flags || !Valid(point)) return;
        bool drawn = false;
        for (int j = 0; j < events.count; ++j) {
            auto& last = positions[events.units[j]];
            if (!last.province || last.seen != previousTick || tick - last.seen > 1000) {
                last = {id, point, 0, 0, 0, tick};
            } else if (last.province != id) {
                int dx = last.anchor.x - point.x;
                if (dx > worldWidth / 2) dx -= worldWidth;
                if (dx < -worldWidth / 2) dx += worldWidth;
                const int dy = last.anchor.y - point.y;
                const int span = (std::max)(std::abs(dx), std::abs(dy));
                if (span > 0 && span < 1600)
                    last = {id, point, 64 * dx / span, 64 * dy / span, tick, tick};
                else last = {id, point, 0, 0, 0, tick};
            }
            last.seen = tick;
            if (!drawn && (last.dx || last.dy) && tick - last.moved < 2000) {
                Mark(point, flags, id, last.dx, last.dy, tick - last.moved);
                drawn = true;
            }
        }
    }

    DWORD lastSnapshot = 0;
    unsigned previousOptions = 0;
    int previousLayers = 0;

    void Snapshot(unsigned options, DWORD tick, bool reset) {
        const auto& profile = *activeRenderer;
        const int layers = Read<int>(gameImage, profile.layerFlagsRva);
        const DWORD currentPlayer = Read<DWORD>(gameImage, profile.playerRva);
        colorChanged = false;
        selected = Read<int>(gameImage, profile.selectedProvinceRva);
        // Avoid walking the linked unit lists at animation speed. Never reuse
        // markers across a visibility change or a layer switch.
        if (!reset && options == previousOptions && layers == previousLayers && player == currentPlayer &&
            tick - lastSnapshot < 90 && realms.size() == provinces.size()) {
            bool same = true;
            const BYTE* field = records + profile.winterOffset;
            for (size_t id = 1; id < realms.size(); ++id) {
                field += profile.provinceSize;
                if (realms[id].known != (field[-0x4f] == 1) ||
                    realms[id].visible != (field[-0x4f] == 1 && field[0x44] != 0)) {
                    same = false;
                    break;
                }
            }
            if (same) return;
        }
        lastSnapshot = tick;
        previousOptions = options;
        previousLayers = layers;
        player = currentPlayer;
        const auto* clock = Read<const BYTE*>(gameImage, profile.clockRva);
        const int leaves = clock && (options & Autumn) ? AutumnWeight(clock[0x15], clock[0x14]) : 0;
        colorChanged = leaves != autumn;
        autumn = leaves;
        worldMarkers.clear();
        if (!(options & (Politics | Activity))) {
            positions.clear();
            return;
        }
        realms.resize(provinces.size());
        for (int id = 1; id < static_cast<int>(provinces.size()); ++id) {
            const BYTE* record = records + id * profile.provinceSize;
            const BYTE* field = record + profile.winterOffset;
            auto& realm = realms[id];
            const bool occupied = realm.OccupiedByEnemy();
            realm.known = field[-0x4f] == 1;
            realm.visible = realm.known && field[0x44] != 0;
            realm.owner = realm.known ? Read<DWORD>(field - 0x30, 0) : 0;
            realm.controller = realm.visible ? Read<DWORD>(field - 0x2c, 0) : 0;
            realm.contested = false;
            if ((options & Occupied) && occupied != realm.OccupiedByEnemy()) colorChanged = true;
            if (!realm.visible) continue;
            if (!(options & (Activity | War))) continue;
            const auto events = ReadEvents(record, field, options, layers);
            realm.contested = events.combat || events.siege;
            const Point army = Read<Point>(field, 12);
            const Point town = Read<Point>(field, 4);
            unsigned townFlags = events.town ? options & (Smoke | Lights) : 0;
            if (events.siege) townFlags |= options & Siege;
            if ((layers & 0x10) && field[-0x28]) townFlags |= options & Loot;
            Mark(Valid(town) ? town : Read<Point>(field - 28, 0), townFlags, id);
            if ((options & Birds) && (layers & 1) && Read<DWORD>(field, 0x40))
                Mark(Read<Point>(field - 8, 0), Birds, id);
            if (events.combat) Mark(army, options & Battle, id);
            Tracks(events, army, id, tick, options & (provinces[id] == ocean ? Wake : March));
        }
        for (auto it = positions.begin(); it != positions.end();) {
            if (it->second.seen != tick) it = positions.erase(it);
            else ++it;
        }
        previousTick = tick;
    }

    void DrawActivity(WORD* pixels, const Band& band, DWORD tick, bool rgb555) const {
        const int scale = 1 << (std::min)(zoom, 2);
        for (const auto& m : markers) {
            const int cy = m.center.y - band.first;
            if (cy < -56 || cy >= band.rows + 56) continue;
            const DWORD t = tick + (m.seed & 32767);
            const auto dot = [&](int dx, int dy, int radius, int r, int g, int b, int weight) {
                const int x = m.center.x + dx / scale;
                const int y = cy + dy / scale;
                const int size = radius / scale;
                const int limit = size * size + 1;
                for (int v = -size; v <= size; ++v) {
                    if (y + v < 0 || y + v >= band.rows) continue;
                    for (int u = -size; u <= size; ++u) {
                        if (x + u < 0 || x + u >= width) continue;
                        const int d = limit - u * u - v * v;
                        if (d <= 0) continue;
                        WORD& p = pixels[(y + v) * width + x + u];
                        p = Blend(p, r, g, b, weight * d / limit, rgb555);
                    }
                }
            };
            const bool fire = (m.flags & (Loot | Siege)) != 0;
            if (fire || (m.flags & Smoke)) {
                const int stacks = fire ? 3 : 1;
                for (int stack = 0; stack < stacks; ++stack) {
                    const int base = fire ? (stack - 1) * 18 : 6;
                    const int bottom = fire ? -6 : -16;
                    for (int k = 0; k < 5; ++k) {
                        const int rise = (t / 86 + k * 6 + stack * 7) % 30;
                        const int x = base + rise / 3 + Pulse(t / 18 + rise * 7) / 28;
                        const int gray = fire ? 5 : 24;
                        dot(x, bottom - rise, 2 + rise / 6, gray, gray, gray, (30 - rise) / (fire ? 1 : 2));
                    }
                    if (fire) {
                        const int high = 4 + Pulse(t / 2 + 83 * stack) / 19;
                        dot(base, bottom, 9, 31, 8, 0, 21);
                        dot(base + 1, bottom - high, 4, 31, 13, 1, 23);
                        dot(base, bottom - high / 2, 3, 31, 28, 7, 31);
                    }
                }
            }
            if (m.flags & Lights) {
                for (int k = 0; k < 6; ++k) {
                    const int x = (k % 3 - 1) * 12;
                    const int y = k < 3 ? 9 : -10;
                    dot(x, y, 4, 31, 20, 3, 6 + Pulse(t / 14 + k * 49) / 11);
                    dot(x, y, 1, 31, 30, 15, 29);
                }
            }
            if ((m.flags & Battle) && t % 1120 < 145) {
                const int x = (t / 1120) & 1 ? 17 : -17;
                dot(x, -6, 12, 31, 15, 3, 26 - (t % 1120) / 6);
                dot(x, -6, 4, 31, 31, 23, 31);
            }
            if (m.flags & Birds) {
                for (int k = 0; k < 3; ++k) {
                    const int x = Pulse(t / 32 + k * 52) / 3 - 21;
                    const int y = -17 - Pulse(t / 21 + k * 69) / 10;
                    for (int j = -3; j <= 3; ++j) {
                        const int h = (t / 250 + k) & 1 ? -std::abs(j) / 2 : std::abs(j) / 2;
                        dot(x + j, y + h, 0, 30, 31, 31, 26);
                    }
                }
            }
            if (m.flags & (Wake | March)) {
                const int alpha = 22 - m.age / 100;
                for (int j = 0; j < 21; ++j) {
                    const int d = 8 + (j * 2 + m.age / 40) % 42;
                    const int x = m.dx * d / 64;
                    const int y = m.dy * d / 64;
                    if (m.flags & Wake) {
                        dot(x - y / 4, y + x / 4, 2, 26, 31, 31, alpha);
                        dot(x + y / 4, y - x / 4, 2, 26, 31, 31, alpha);
                    } else if (j % 3 == 0) {
                        dot(x, y - j / 3, 3 + j / 5, 25, 20, 12, alpha / 2);
                    }
                }
            }
        }
    }
