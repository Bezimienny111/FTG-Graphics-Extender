// Included in Landscape. All province state is copied before dispatch.
    struct Realm {
        DWORD owner, controller;
        bool known, visible, contested;
        bool OccupiedByEnemy() const {
            return visible && owner && controller && owner != controller;
        }
    };
    std::vector<Realm> realms;
    DWORD player = 0;
    int selected = -1;
    int autumn = 0;
    bool colorChanged = false;

    static int Pulse(unsigned phase) {
        const int n = phase & 255;
        return n < 128 ? n : 255 - n;
    }

    void Lines(const Band& band, const InputRow* source, WORD* pixels, const WaterMask& mask,
               DWORD tick, bool rgb555, unsigned options) const {
        const int flash = Pulse(tick / 6) / 10;
        if (band.edges.empty()) return;
        for (int y = 0; y < band.rows; ++y) {
            const int line = band.offsetY + y;
            const int start = line * band.stride + band.offsetX;
            for (size_t j = band.edgeStart[line]; j < band.edgeStart[line + 1]; ++j) {
                const auto& edge = band.edges[j];
                const int x = edge.index - start;
                if (x < 0 || x >= width) continue;
                const int i = edge.index;
                const WORD id = band.ids[i];
                const auto& a = realms[id];
                if (!a.known) continue;
                const auto& b = realms[edge.other];
                const bool highlight = (options & Selected) && selected == id;
                const bool boundary = a.owner && (a.owner != b.owner || !b.known);
                if (!highlight && !boundary) continue;
                if (!mask.land[source[y].pixels[x]]) continue;
                WORD& p = pixels[y * width + x];
                const int w = 4 - edge.distance;
                if (boundary) {
                    if (options & Borders) p = Blend(p, 4, 3, 5, w * 3, rgb555);
                    if (options & Raised) p = Tint(p, edge.direction * w * 3, rgb555);
                    if ((options & Home) && player && player == a.owner)
                        p = Blend(p, 31, 25, 8, w * 5, rgb555);
                    // Only mark observed fighting or control across the boundary.
                    if ((options & War) && b.owner && b.known && a.visible && b.visible &&
                        (a.contested || b.contested || a.controller == b.owner || b.controller == a.owner))
                        p = Blend(p, 31, 3, 1, w * 5 + flash, rgb555);
                }
                if (highlight) p = Blend(p, 31, 31, 18, w * 8, rgb555);
            }
        }
    }

    static WORD Grade(WORD p, unsigned grade, bool sea, bool rgb555) {
        if (grade == OldAtlas)
            return sea ? Blend(p, 11, 19, 17, 10, rgb555) : Blend(p, 28, 22, 12, 9, rgb555);
        if (grade == Royal)
            return sea ? Blend(p, 3, 6, 14, 8, rgb555) : Blend(p, 27, 16, 8, 3, rgb555);
        if (grade == Natural)
            return sea ? Blend(p, 4, 19, 22, 6, rgb555) : Blend(p, 11, 20, 7, 4, rgb555);
        return p;
    }

    // A flake travels with its cell. Fractional offsets spread its light over adjacent pixels.
    static int Flake(unsigned x, unsigned y, DWORD tick) {
        const unsigned u = x * 64 + tick / 3;
        const unsigned v = y * 64 - tick;
        const unsigned seed = Mix((u >> 9) + (v >> 9) * 32771u);
        const int dx = int(u & 511) - 96 - int(seed % 320);
        const int dy = int(v & 511) - 96 - int((seed >> 16) % 320);
        return (std::max)(0, 6400 - dx * dx - dy * dy);
    }

    void Decorate(const Band& band, const InputRow* source, WORD* pixels, const WaterMask& mask,
                  const Pattern& pattern, DWORD tick, bool rgb555, unsigned options) const {
        const int scale = 1 << zoom;
        const int dawn = Pulse(tick / 350);
        if (options & Rivers) {
            for (int i : band.streams) {
                const int y = i / band.stride - band.offsetY;
                const int x = i % band.stride - band.offsetX;
                if (y < 0 || y >= band.rows || x < 0 || x >= width) continue;
                const WORD raw = source[y].pixels[x];
                if (!mask.strength[raw] && !mask.land[raw]) continue;
                const int wx = (left + x) * scale;
                const int wy = (top + band.first + y) * scale;
                const auto& sample = pattern.tile[wy & 511][wx & 511];
                const int flow = Pulse(wx * 6 + wy * 9 + sample.elevation / 2 - tick / 6);
                WORD& p = pixels[y * width + x];
                if (flow > 72) p = Blend(p, 22, 30, 31, (flow - 72) / 4, rgb555);
            }
        }
        if (options & Politics) Lines(band, source, pixels, mask, tick, rgb555, options);
        if (!(options & Atmosphere)) return;
        for (int y = 0; y < band.rows; ++y) {
            const int wy = (top + band.first + y) * scale;
            const int start = (band.offsetY + y) * band.stride + band.offsetX;
            const auto* tile = pattern.tile[wy & 511];
            const auto* wind = pattern.tile[(wy / 2 + tick / 170) & 511];
            WORD* row = pixels + y * width;
            for (int x = 0; x < width; ++x) {
                const int i = start + x;
                const int t = band.terrain[i];
                const WORD raw = source[y].pixels[x];
                const int wx = (left + x) * scale;
                WORD& p = row[x];
                if (!(t & land) || !mask.land[raw]) continue;
                const int cover = wind[(wx / 2 - tick / 90) & 511].elevation;
                if ((options & Mist) && dawn < 60 && cover > 104)
                    p = Blend(p, 27, 29, 30, (60 - dawn) * (cover - 104) / 760, rgb555);
                if ((options & Dust) && (t & desert) && cover > 105) {
                    const int sand = tile[(wx - tick / 12) & 511].grain;
                    p = Blend(p, 31, 22, 10, (cover - 105) * (sand + 170) / 3300, rgb555);
                }
                if ((options & Storms) && cover > 125 && !(t & desert)) {
                    const auto& weather = snowCover[band.ids[i]];
                    const int strength = weather.intensity;
                    const int cloudCover = cover - 167 + 3 * strength;
                    if (!strength || cloudCover <= 0) continue;
                    const int cold = weather.weight;
                    const int cloud = (std::min)(64, cloudCover) * (7 + strength) / 21;
                    if (cold) {
                        const int flake = Flake(left + x, top + band.first + y, tick);
                        const int light = (flake * cold * cloud + (1 << 21)) >> 22;
                        if (light) p = Blend(p, 27, 30, 31, light * 3 / 5, rgb555);
                    }
                    if (cold < 256) {
                        const unsigned py = wy - tick / 9;
                        if ((Mix(wx + py / 3 + (py >> 2) * 32771u) & 511u) < 2u + strength)
                            p = Blend(p, 27, 30, 31, (256 - cold) * cloud * 11 / 16384, rgb555);
                    }
                }
            }
        }
    }
