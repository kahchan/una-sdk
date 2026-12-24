// Runs a year of Saturdays through the real service and writes the app's files to a folder, so that the simulator can start
// with a full dial: seed_year <GPX folder> <file system folder> [last week, 49]
#include "bench.hpp"

#include <sys/stat.h>

int main(int argc, char **argv)
{
    setenv("TZ", "UTC", 1);
    const Gpx porirua((std::string(argv[1]) + "/porirua-mock.gpx").c_str()), clapham((std::string(argv[1]) + "/clapham-mock.gpx").c_str());
    static Bench b;
    b.fs.seedFile("/app_config.json", R"({"schema":1,"values":{"runnerId":"A0000000","course1":"Porirua","course2":"Clapham"}})");
    const int last = argc > 3 ? std::atoi(argv[3]) : 49;
    for (int w = 0; w <= last; ++w) {
        if (w == 6 || w == 17 || w == 18 || (w > 27 && w < 31) || w == 41) continue;
        const bool away = w == 22;
        b.open(dayOf(Slot{2026, static_cast<uint8_t>(w)}));
        b.act(Act::SEEN);
        b.comm.stretch = 1.06 - .1 * w / 52 + .02 * std::sin(w * 2.1);
        if (w == 35) {
            b.begin(porirua, w + 1);
            b.wait(700);
            b.comm.gpx = nullptr;
            b.wait(200);
            b.comm.gpx = &porirua;
            b.wait(std::floor(porirua.secs() * b.comm.stretch) - 900);
            b.act(Act::OPEN);
        } else {
            b.runAll(away ? clapham : porirua, w + 1);
        }
        b.act(Act::OPEN);
        CHECK(b.s().inked == 1);
        b.close();
    }
    mkdir(argv[2], 0755);
    mkdir((std::string(argv[2]) + "/Data").c_str(), 0755);
    for (const auto &f : b.fs.files) {
        if (!f.second.exists) continue;
        FILE *out = std::fopen((std::string(argv[2]) + "/" + f.first).c_str(), "wb");
        std::fwrite(f.second.content.data(), 1, f.second.content.size(), out);
        std::fclose(out);
    }
    std::printf("%zu files\n", b.fs.files.size());
    return sFailures != 0;
}
