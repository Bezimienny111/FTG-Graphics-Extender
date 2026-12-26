// Shared by the DX11 pixel shader and Vulkan compute shader.
// Sample the terrain copy only. Text, sprites and dialogs arrive after that pass.
float3 Expand565(uint p) {
    return float3(float(p >> 11), float((p >> 5) & 63u), float(p & 31u)) / float3(31.0,63.0,31.0);
}
float Luma(float3 c) { return dot(c, float3(0.25, 0.62, 0.13)); }

// Match the CPU's world-space wind tile and particle seeds. Keep the final
// lighting in floating point until the renderer writes the output pixel.
uint MixSeed(uint n) {
    n ^= n >> 16;
    n *= 0x7feb352du;
    n ^= n >> 15;
    n *= 0x846ca68bu;
    return n ^ (n >> 16);
}
float3 Weather(float3 color, int2 pos, uint zone) {
    int flags = meta.w;
    uint tick = uint(meta.z);
    // Dry land has no particles. Mist still uses the animated wind field.
    if (zone == 3u && (flags & 32) == 0) return color;
    int2 world = pos * dims.w;
    int cover = int(Wind((world.x >> 1) - int(tick / 90u), (world.y >> 1) + int(tick / 170u)) & 255u);
    if (cover <= 104) return color;
    if ((flags & 32) != 0) {
        int cycle = int((tick / 350u) & 255u);
        int dawn = min(cycle, 255 - cycle);
        float mist = float(max(60 - dawn, 0) * (cover - 104)) / (760.0 * 32.0);
        color += (float3(27.0,29.0,30.0) / 31.0 - color) * mist;
    }
    if (zone == 2u) {
        if ((flags & 64) != 0 && cover > 105) {
            uint sand = Wind(world.x - int(tick / 12u), world.y) >> 8;
            float dust = float((cover - 105) * (int(sand) + 170)) / (3300.0 * 32.0);
            color += (float3(1.0,0.71,0.32) - color) * dust;
        }
    } else if ((flags & 128) != 0 && zone > 3u) {
        uint strength = (zone - 3u) >> 4;
        int cloudCover = cover - 167 + 3 * int(strength);
        if (cloudCover <= 0) return color;
        float cold = float((zone - 3u) & 15u) / 15.0;
        float cloud = float(min(64, cloudCover)) * float(7u + strength) / (64.0 * 21.0);
        float light = 0.0;
        if (cold > 0.0) {
            uint u = uint(pos.x) * 64u + tick / 3u;
            uint v = uint(pos.y) * 64u - tick;
            uint seed = MixSeed((u >> 9) + (v >> 9) * 32771u);
            int dx = int(u & 511u) - 96 - int(seed % 320u);
            int dy = int(v & 511u) - 96 - int((seed >> 16) % 320u);
            light = float(max(0, 6400 - dx * dx - dy * dy)) * cold * 0.6 / 256.0;
        }
        if (cold < 1.0) {
            uint py = uint(world.y) - tick / 9u;
            if ((MixSeed(uint(world.x) + py / 3u + (py >> 2) * 32771u) & 511u) < 2u + strength)
                light += (1.0 - cold) * 11.0;
        }
        color += (float3(27.0,30.0,31.0) / 31.0 - color) * (light * cloud / 32.0);
    }
    return color;
}

float3 Illuminate(int2 screen, uint raw) {
    float3 c = Expand565(raw);
    int flags = meta.w;
    int2 q = screen - region.xy;
    if (flags == 0 || q.x < 0 || q.y < 0 || q.x >= region.z || q.y >= region.w) return c;
    if (screen.x < bounds.x || screen.y < bounds.y || screen.x >= bounds.z || screen.y >= bounds.w) return c;
    // Keep sprites and text drawn by FTG after the terrain pass.
    if ((flags & 256) != 0) {
        if (ReadOriginal(q) != raw) return c;
        raw = ReadMap(q);
        c = Expand565(raw);
    } else if (ReadMap(q) != raw) return c;
    if (raw == 0u || raw == 65535u || q.x < 2 || q.y < 2 ||
        q.x + 2 >= region.z || q.y + 2 >= region.w) return c;
    float2 w = float2(q + meta.xy) * float(dims.w);
    bool weather = (flags & 224) != 0;
    uint zone = 0u;
    if (weather) {
        zone = Zone(q);
        if (zone >= 2u) c = Weather(c, q + meta.xy, zone);
    }
    float phase = float(meta.z & 65535) * 0.000095873799;
    if ((flags & 7) != 0) {
        float3 north = Expand565(ReadMap(q - int2(0,1)));
        float3 south = Expand565(ReadMap(q + int2(0,1)));
        float3 east = Expand565(ReadMap(q + int2(1,0)));
        float3 west = Expand565(ReadMap(q - int2(1,0)));
        float3 avg = (north + south + east + west) * 0.25;
        if ((flags & 1) != 0) {
            float slope = clamp(Luma(south + east - north - west), -0.22, 0.22);
            float sun = sin(w.x * 0.002 + w.y * 0.0014 + phase);
            c *= 1.0 + slope * 0.48 + 0.055 * sun;
            c += float3(0.04,0.02,0.002) * max(0.0, sun);
        }
        if ((flags & 2) != 0) {
            float3 halo = 0.25 * (Expand565(ReadMap(q + int2(2,2))) + Expand565(ReadMap(q - int2(2,2)))
                       + Expand565(ReadMap(q + int2(2,-2))) + Expand565(ReadMap(q - int2(2,-2))));
            c += (avg + halo) * 0.17 * smoothstep(0.58,0.90,Luma(halo + avg) * 0.5);
        }
        if ((flags & 4) != 0) c += clamp((Expand565(raw) - avg) * 0.55, -0.075, 0.075);
    }
    if ((flags & 8) != 0) {
        float drift = w.y * 0.029 + w.x * 0.007 + sin(w.x * 0.016 + phase) + phase * 2.0;
        float veil = sin(drift) + 0.6 * sin(2.4 * drift + w.x * 0.025 - phase * 3.8)
                   + 0.4 * cos(w.x * 0.009 - w.y * 0.014 + phase * 4.0);
        c += (float3(0.91,0.94,1.0) - c) * smoothstep(0.65,1.9,veil) * 0.19;
    }
    if ((flags & 16) != 0 && (weather ? zone == 1u : IsSea(q)) && c.b > c.r + 0.15 && c.b > c.g && c.g > c.r) {
        float ripple = sin(w.y * 0.49 + w.x * 0.055 + phase * 21.0 + sin(w.x * 0.13 + phase * 9.0))
                     + cos(w.y * 0.23 - w.x * 0.075 - phase * 13.0);
        c += float3(0.09,0.14,0.16) * smoothstep(1.48,2.0,ripple) + ripple * 0.017;
    }
    return clamp(c,0.0,1.0);
}
