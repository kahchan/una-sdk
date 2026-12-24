// Test tracks: a GPX file played back at 1 Hz, with the watch's float coordinates. The mock files in design/gpx were
// traced from OpenStreetMap, (c) OpenStreetMap contributors; their times are invented.
#pragma once
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <random>
#include <string>
#include <vector>

#include "Run.hpp"

struct Gpx {
    struct P { double t, lat, lon; };
    std::vector<P> p;

    explicit Gpx(const char *path)
    {
        FILE *f = std::fopen(path, "rb");
        if (!f) { std::printf("no %s\n", path); std::exit(1); }
        std::string s;
        char buf[4096];
        for (size_t n; (n = std::fread(buf, 1, sizeof buf, f)) > 0;) s.append(buf, n);
        std::fclose(f);
        for (size_t i = 0; (i = s.find("<trkpt", i)) != std::string::npos; ++i) {
            P q{};
            std::tm tm{};
            std::sscanf(s.c_str() + i, "<trkpt lat=\"%lf\" lon=\"%lf\"", &q.lat, &q.lon);
            std::sscanf(s.c_str() + s.find("<time>", i), "<time>%d-%d-%dT%d:%d:%d", &tm.tm_year, &tm.tm_mon, &tm.tm_mday, &tm.tm_hour, &tm.tm_min, &tm.tm_sec);
            tm.tm_year -= 1900; tm.tm_mon -= 1;
            q.t = double(timegm(&tm));
            p.push_back(q);
        }
        for (size_t i = p.size(); i--;) p[i].t -= p[0].t;
    }
    double secs() const { return p.back().t; }

    // `stretch` slows the whole run; `noise` adds a wander of that many metres, different for each seed.
    Five::Geo at(double t, double stretch = 1, double noise = 0, unsigned seed = 0) const
    {
        t = std::min(t / stretch, secs());
        size_t i = 1;
        while (i + 1 < p.size() && p[i].t < t) ++i;
        const double f = (t - p[i - 1].t) / (p[i].t - p[i - 1].t);
        const double w = seed * 1.7;
        const double e = noise * (std::sin(t * .031 + w) + .5 * std::sin(t * .11 + 2 * w)), n = noise * (std::cos(t * .027 + 3 * w) + .5 * std::sin(t * .13 + w));
        const double lat = p[i - 1].lat + f * (p[i].lat - p[i - 1].lat) + n / 111195;
        const double lon = p[i - 1].lon + f * (p[i].lon - p[i - 1].lon) + e / (111195 * std::cos(lat * M_PI / 180));
        return {static_cast<float>(lat), static_cast<float>(lon)};
    }
};
