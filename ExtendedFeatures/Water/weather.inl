// Included in Landscape. All dates use FTG's 360-day campaign calendar.
    struct Climate {
        unsigned region = 0, area = 0;
        enum Kind { Temperate, Tropical, Desertic, North, South, Tundra, Arctic } kind = Temperate;

        static unsigned Seed(std::string_view name) {
            unsigned seed = 0;
            for (unsigned char ch : name) seed = seed * 31 + ch;
            return Mix(seed);
        }

        // Adjacent areas share a regional front but have shorter local showers.
        static int Front(unsigned seed, int day, int span) {
            const int time = day + static_cast<int>(seed % span);
            const unsigned key = seed + time / span;
            const int a = Mix(key) & 255, b = Mix(key + 1) & 255;
            return a + (b - a) * (time % span) / span;
        }

        BYTE Intensity(int day) const {
            if (day < 0 || kind == Desertic) return 0;
            // A triangular annual cycle peaks in July. Southern seasons invert it.
            const int summer = 90 - std::abs((day + 345) % 360 - 180);
            int bias = -summer / 6;
            switch (kind) {
            case North: bias = summer / 5; break;
            case South: bias = -summer / 5; break;
            case Tropical: bias = 27 + summer / 3; break;
            case Tundra: bias = -12 + summer / 6; break;
            case Arctic: bias = -26 + summer / 8; break;
            default: break;
            }
            const int moisture = (3 * Front(region, day, 7) + Front(area, day, 4)) / 4 + bias;
            return static_cast<BYTE>((std::clamp)((moisture - 135) / 5, 0, 14));
        }
    };
    std::vector<Climate> climates;
    bool precipitation = false;

    // Read only top-level province fields. Skip comments, quoted names and nested
    // gfx/history blocks without interpreting mod scripts.
    static std::string_view NextField(std::string_view& text) {
        while (!text.empty()) {
            const char ch = text.front();
            if (ch == '#') {
                const auto end = text.find_first_of("\r\n");
                text.remove_prefix((std::min)(end, text.size()));
            } else if (ch == '=' || static_cast<unsigned char>(ch) <= ' ') {
                text.remove_prefix(1);
            } else {
                const bool quoted = ch == '"';
                if (quoted) text.remove_prefix(1);
                const size_t n = quoted ? text.find('"') :
                    (ch == '{' || ch == '}' ? 1 : text.find_first_of(" \t\r\n={}#\""));
                const auto value = text.substr(0, n);
                text.remove_prefix(value.size() + (quoted && n != text.npos ? 1 : 0));
                return value;
            }
        }
        return {};
    }

    void ParseClimates(std::string_view text) {
        while (!text.empty()) {
            if (NextField(text) != "province" || NextField(text) != "{") continue;
            unsigned id = 0xffffffffu;
            Climate c;
            c.kind = Climate::Arctic; // FTG default when the climate field is absent.
            int depth = 1;
            while (depth && !text.empty()) {
                const auto key = NextField(text);
                if (key == "{") ++depth;
                else if (key == "}") --depth;
                else if (depth == 1) {
                    const auto value = NextField(text);
                    if (value == "{") { ++depth; continue; }
                    if (key == "id" && !value.empty()) {
                        unsigned number = 0;
                        const auto end = value.data() + value.size();
                        const auto result = std::from_chars(value.data(), end, number);
                        if (result.ec == std::errc{} && result.ptr == end) id = number;
                    } else if (key == "region") c.region = Climate::Seed(value);
                    else if (key == "area") c.area = Climate::Seed(value);
                    else if (key == "climate") {
                        c.kind = value == "tropical" ? Climate::Tropical : value == "desertic" ? Climate::Desertic :
                                 value == "ncontinental" ? Climate::North : value == "scontinental" ? Climate::South :
                                 value == "tundra" ? Climate::Tundra : value == "arctic" ? Climate::Arctic : Climate::Temperate;
                    }
                }
            }
            if (depth || id >= climates.size()) continue;
            if (!c.region) c.region = c.area ? c.area : climates[id].region;
            if (!c.area) c.area = c.region;
            climates[id] = c;
        }
    }

    void LoadClimates(size_t count) {
        climates.assign(count, Climate{});
        for (unsigned i = 0; i < count; ++i) {
            climates[i].region = Mix(i / 16);
            climates[i].area = Mix(i / 4);
        }
        auto file = OpenMapFile("db\\Map\\provinces.txt");
        if (!file || fseek(file.get(), 0, SEEK_END)) return;
        const long size = ftell(file.get());
        if (size <= 0 || size > 32 * 1024 * 1024) return;
        rewind(file.get());
        std::string text(size, '\0');
        if (fread(text.data(), 1, text.size(), file.get()) == text.size()) ParseClimates(text);
    }
