// A year of what can happen to a runner, through the real service.
#include "bench.hpp"

int main(int, char **argv)
{
    setenv("TZ", "UTC", 1);
    const std::string dir = argv[1];
    const Gpx porirua((dir + "/porirua-mock.gpx").c_str()), clapham((dir + "/clapham-mock.gpx").c_str());
    static Bench b;
    const int32_t sat = dayOf(2026, 12, 5);
    CHECK(isSaturday(sat) && slotOf(sat).week == 48 && saturdaysIn(2026) == 52);
    CHECK(slotOf(dayOf(2027, 1, 1)).year == 2026 && slotOf(dayOf(2027, 1, 2)).week == 0 && slotOf(dayOf(2027, 1, 2)).year == 2027);
    for (int32_t d = dayOf(1999, 1, 1); d < dayOf(2101, 1, 1); ++d) {
        const Date x = dateOf(d);
        CHECK(dayOf(x.year, x.month, x.day) == d && slotOf(d).week < saturdaysIn(slotOf(d).year) && isSaturday(dayOf(slotOf(d))));
    }

    sCase = "first run";
    b.open(sat);
    CHECK(b.in(Stage::IDLE) && !(b.s().flags & Snap::SEEN) && b.s().today == sat);
    b.act(Act::SEEN);
    CHECK(b.s().flags & Snap::SEEN);
    b.begin(porirua);
    CHECK(b.s().rowCount == 2 && b.s().rows[0] == Rival::NONE && b.s().rivalMetres < 0);
    b.act(Act::OPEN);
    CHECK(b.in(Stage::RUN));                    // a double press
    const int buzz = b.comm.buzz;
    b.wait(porirua.secs() / 2);
    CHECK(b.s().split == 2 && b.comm.buzz == buzz + 2 && std::fabs(b.s().metres - 2500) < 200);
    b.wait(porirua.secs() / 2 + .4);
    b.act(Act::OPEN, 0, "", int(Stage::READY));
    CHECK(b.in(Stage::RUN));                    // a press for another screen
    b.act(Act::OPEN);
    CHECK(b.in(Stage::DONE) && b.s().secs == porirua.secs() && b.s().split == 0 && (b.s().flags & Snap::CAN_INK) && (b.s().flags & Snap::CAN_GO_ON));
    CHECK(b.has(kPendingPath));
    b.act(Act::BACK);
    CHECK(b.in(Stage::RUN) && !b.has(kPendingPath) && b.s().stageMs / 1000 == porirua.secs());
    b.wait(3);
    b.act(Act::OPEN);
    CHECK(b.in(Stage::DONE) && b.s().secs == porirua.secs() + 3);
    b.act(Act::OPEN);
    CHECK(b.in(Stage::IDLE) && b.s().inked == 1 && b.s().files == 1 && !b.comm.connected && !b.has(kPendingPath));
    Year y = b.file<Year>("Data/y2026.bin");
    CHECK(y.week[48].secs == porirua.secs() + 3 && y.week[48].course == 1 && y.week[48].line.n > 50 && y.week[48].day == sat);
    CHECK(b.has("Data/t2026_48.bin"));
    b.close();

    sCase = "a week later";
    b.open(sat + 7);
    b.comm.seed = 2;
    b.begin(porirua, 2);
    CHECK(b.s().rowCount == 3 && b.s().rows[0] == Rival::LAST && b.s().row == 0 && !std::strcmp(b.s().course, "Course 1") && b.s().lastIsWeek);
    b.wait(600);
    CHECK(std::abs(b.s().gap) < 12 && std::fabs(b.s().rivalMetres - b.s().metres) < 60);
    b.wait(porirua.secs() - 600);
    b.act(Act::OPEN);
    CHECK(b.in(Stage::DONE) && b.s().gap == 3);
    b.wait(700);                                // no answer
    CHECK(b.in(Stage::IDLE) && b.s().inked == 1);
    y = b.file<Year>("Data/y2026.bin");
    CHECK(y.week[49].course == 1 && y.week[48].inked());
    CHECK(b.file<Courses>(kCoursesPath).made == 1 && b.file<Courses>(kCoursesPath).c[0].best.secs == porirua.secs());

    sCase = "again on the same day";
    b.runAll(porirua, 3);
    CHECK(!(b.s().flags & Snap::CAN_INK));
    b.act(Act::OPEN);
    CHECK(b.in(Stage::IDLE) && b.s().inked == 1 && b.kept() == 1);
    b.close();

    sCase = "Thursday, for a Saturday that was missed";
    b.open(sat + 19);
    b.runAll(clapham, 1);
    CHECK((b.s().flags & Snap::CAN_INK) && !std::strcmp(b.s().course, "") && b.s().slot.week == 50);
    b.act(Act::OPEN);
    y = b.file<Year>("Data/y2026.bin");
    CHECK(y.week[50].course == 2 && y.week[50].day == sat + 19);
    b.runAll(clapham, 1);
    CHECK(!(b.s().flags & Snap::CAN_INK));      // Friday cannot fill it a second time
    b.act(Act::OPEN);
    b.close();

    sCase = "the target, a new year, the first course again";
    b.open(dayOf(2027, 1, 2));
    b.comm.gpx = &porirua;
    b.comm.at = 0;
    b.comm.moving = false;
    b.act(Act::BEGIN);
    b.wait(5);
    CHECK(!b.s().lastIsWeek && b.s().courseNumber == 1);
    b.act(Act::RIVAL, 2);
    b.act(Act::TARGET, 1470);
    CHECK(b.s().row == 2 && b.s().rowSecs[2] == 1470);
    b.act(Act::TARGET, 60000);
    CHECK(b.s().rowSecs[2] == 3600);
    b.act(Act::TARGET, 1500);
    b.act(Act::OPEN);
    b.comm.moving = true;
    b.wait(porirua.secs());
    CHECK(std::abs(b.s().gap + 12) < 12);
    b.act(Act::OPEN);
    b.act(Act::OPEN);
    y = b.file<Year>("Data/y2027.bin");
    CHECK(y.week[0].course == 1 && b.file<Courses>(kCoursesPath).made == 2);

    sCase = "stop early";
    b.close();
    b.open(dayOf(2027, 1, 9));
    b.begin(porirua, 4);
    CHECK(b.s().row == 2 && b.s().rowSecs[2] == 1500);   // the last choice stays
    b.wait(600);
    b.act(Act::OPEN);
    CHECK(b.in(Stage::STOP));
    b.wait(31);
    CHECK(b.in(Stage::RUN));
    b.act(Act::OPEN);
    b.wait(1);
    b.act(Act::BACK);
    CHECK(b.in(Stage::RUN));
    b.act(Act::OPEN);
    b.wait(5);
    b.act(Act::OPEN);
    CHECK(b.in(Stage::SHORT) && b.s().secs == 637 && b.s().metres > 1900 && b.s().metres < 2300);
    b.act(Act::BACK);
    CHECK(b.in(Stage::RUN));
    b.act(Act::OPEN);
    b.act(Act::OPEN);
    const int kept = b.kept();
    b.act(Act::DOWN);
    CHECK(b.in(Stage::IDLE) && b.kept() == kept);
    b.begin(porirua, 4);
    b.wait(300);
    b.act(Act::OPEN);
    b.act(Act::OPEN);
    b.act(Act::OPEN);
    CHECK(b.in(Stage::IDLE) && b.kept() == kept + 1 && b.s().inked == 0);

    sCase = "nearly 5 km";
    b.begin(porirua, 4);
    b.wait(porirua.secs() * .93);
    b.act(Act::OPEN);
    CHECK(b.in(Stage::ASK));
    b.act(Act::DOWN);
    CHECK(b.in(Stage::SHORT));
    b.act(Act::DOWN);

    sCase = "GPS lost";
    b.begin(porirua, 5);
    b.wait(900);
    b.comm.gpx = nullptr;
    b.wait(12);
    CHECK(b.s().flags & Snap::LOST);
    b.wait(porirua.secs() - 912);
    b.act(Act::OPEN);
    CHECK(b.in(Stage::ASK) && b.s().secs == porirua.secs());
    b.wait(20);
    CHECK(b.s().secs == porirua.secs());
    b.act(Act::OPEN);
    CHECK(b.in(Stage::IDLE) && b.s().inked == 1);
    y = b.file<Year>("Data/y2027.bin");
    CHECK(y.week[1].course == 1 && y.week[1].secs == porirua.secs() && y.week[1].line.estimated(y.week[1].line.n - 2) && !y.week[1].line.estimated(5));
    b.close();

    sCase = "GPS lost early";
    b.open(dayOf(2027, 1, 16));
    b.begin(porirua, 5);
    b.wait(300);
    b.comm.gpx = nullptr;
    b.wait(60);
    b.act(Act::OPEN);
    CHECK(b.in(Stage::STOP));
    b.act(Act::OPEN);
    b.act(Act::DOWN);

    sCase = "never any GPS";
    b.act(Act::BEGIN);
    b.wait(59);
    CHECK(b.in(Stage::SEARCH));
    b.wait(1.1);
    CHECK(b.in(Stage::NO_FIX));
    b.act(Act::BACK);
    CHECK(b.in(Stage::SEARCH));
    b.wait(61);
    CHECK(b.in(Stage::NO_FIX));
    b.act(Act::OPEN);
    CHECK(b.in(Stage::READY) && b.s().courseNumber == 1);
    b.act(Act::OPEN);
    b.wait(1600);
    CHECK((b.s().flags & Snap::LOST) && b.in(Stage::RUN));
    b.act(Act::OPEN);
    CHECK(b.in(Stage::ASK));
    b.wait(601);
    CHECK(b.in(Stage::IDLE) && b.s().inked == 1);
    y = b.file<Year>("Data/y2027.bin");
    CHECK(y.week[2].secs == 1600 && y.week[2].course == 1 && y.week[2].line.estimated(4));
    b.close();

    sCase = "restart on the finish line";
    b.open(dayOf(2027, 1, 23));
    b.runAll(clapham, 6);
    b.close();
    b.open(dayOf(2027, 1, 23));
    CHECK(b.in(Stage::DONE) && b.s().secs == clapham.secs() && !(b.s().flags & Snap::CAN_GO_ON) && b.s().rowCount == 3);
    b.act(Act::BACK);
    CHECK(b.in(Stage::DONE));
    b.act(Act::OPEN);
    CHECK(b.s().inked == 1 && b.file<Year>("Data/y2027.bin").week[3].course == 2);

    sCase = "restart in the middle of a run";
    b.close();
    b.open(dayOf(2027, 1, 30));
    b.begin(porirua, 5);
    b.wait(1000);
    CHECK(b.has(kGoingPath));
    b.crash(dayOf(2027, 1, 30), 60);
    CHECK(b.in(Stage::RUN) && b.comm.connected && std::abs(int(b.s().stageMs / 1000) - 1060) < 3 && b.s().courseNumber == 1);
    CHECK(b.s().flags & Snap::CAN_GO_ON);
    b.wait(porirua.secs() - 1060);
    CHECK(!(b.s().flags & Snap::LOST) && std::fabs(b.s().metres - 5000) < 100);
    b.act(Act::OPEN);
    CHECK(b.in(Stage::DONE) && std::abs(int(b.s().secs) - int(porirua.secs())) < 3 && !b.has(kGoingPath));
    b.act(Act::OPEN);
    CHECK(b.s().inked == 1 && b.file<Year>("Data/y2027.bin").week[4].course == 1);

    sCase = "restart on a new course";
    b.close();
    b.open(dayOf(2027, 2, 6));
    b.fs.files["Data/courses.bin"].exists = false;
    b.close();
    b.open(dayOf(2027, 2, 6));
    b.begin(porirua, 5);
    b.wait(700);
    b.crash(dayOf(2027, 2, 6), 40);
    b.wait(porirua.secs() - 740);
    CHECK(b.in(Stage::RUN) && std::fabs(b.s().metres - 5000) < 250);
    b.act(Act::OPEN);
    b.act(Act::BACK);
    CHECK(b.in(Stage::RUN) && b.has(kGoingPath) && !b.has(kPendingPath));
    b.act(Act::OPEN);
    b.act(Act::OPEN);
    CHECK(b.s().inked == 1 && !b.has(kGoingPath));

    sCase = "closed during a run";
    b.close();
    b.open(dayOf(2027, 2, 13));
    b.begin(porirua, 5);
    b.wait(615);
    b.close();
    b.open(dayOf(2027, 2, 13), 5);
    CHECK(b.in(Stage::RUN) && std::abs(int(b.s().stageMs / 1000) - 620) < 3 && !(b.s().flags & Snap::LOST));

    sCase = "opened again after a long time";
    int all = b.kept();
    b.crash(dayOf(2027, 2, 13), 1500);
    CHECK(b.in(Stage::SHORT) && b.s().secs >= 590 && b.s().secs < 625 && b.s().metres > 1800);
    b.act(Act::BACK);
    CHECK(b.in(Stage::RUN) && std::abs(int(b.s().stageMs / 1000) - 2120) < 40);
    b.close();
    b.open(dayOf(2027, 2, 13), 9 * 3600);
    CHECK(b.in(Stage::IDLE) && !b.has(kGoingPath) && b.kept() == all + 1 && !b.comm.connected);
    b.begin(porirua, 5);
    b.wait(300);
    b.close();
    b.open(dayOf(2027, 2, 12));                 // the clock was set back
    CHECK(b.in(Stage::IDLE) && !b.has(kGoingPath) && b.kept() == all + 2);
    CHECK(b.file<Kept>(kKeptPath).run[0].day == dayOf(2027, 2, 13) && b.file<Kept>(kKeptPath).run[0].secs == 300);
    b.close();
    b.open(dayOf(2027, 2, 14));

    sCase = "many kept runs";
    for (int i = 0; i < 24; ++i) {
        b.begin(porirua, 4);
        b.wait(60 + i);
        b.act(Act::OPEN);
        b.act(Act::OPEN);
        const int before = b.s().kept;
        b.act(Act::OPEN);
        CHECK(b.in(Stage::IDLE) && b.s().kept == before + 1);
    }
    {
        const Kept k = b.file<Kept>(kKeptPath);
        CHECK(k.count == Kept::kMax && b.kept() == Kept::kMax && k.run[0].secs == 83 && k.run[19].secs == 64);
        for (const KeptRun &r : k.run) {
            CHECK(b.file<TrackFile>(Path::kept(r).s).track.n > 5 && r.metres > 100);
        }
    }

    sCase = "nobody presses Open";
    b.begin(porirua, 7);
    b.wait(3 * 3600 + 5);
    CHECK(b.in(Stage::IDLE) && !b.comm.connected);
    b.act(Act::BEGIN);
    b.wait(1900);
    CHECK(b.in(Stage::IDLE) && !b.comm.connected);

    sCase = "ID";
    b.act(Act::ID, 0, "A1234567");
    CHECK(!std::strcmp(b.s().id, "A1234567"));
    CHECK(b.fs.readFile("/app_config.json").find("A1234567") != std::string::npos);
    b.act(Act::ID, 0, "A12x");
    CHECK(!std::strcmp(b.s().id, "A1234567"));
    b.close();
    b.fs.seedFile("/app_config.json", R"({"schema":1,"values":{"runnerId":"a7654321","course1":"Porirua"}})");
    b.open(dayOf(2027, 1, 30));
    CHECK(!std::strcmp(b.s().id, "A7654321"));
    b.comm.gpx = &porirua;
    b.comm.at = 0;
    b.comm.moving = false;
    b.act(Act::BEGIN);
    b.wait(4);
    CHECK(!std::strcmp(b.s().course, "Porirua"));

    sCase = "no message memory";
    b.comm.noPool = true;
    b.act(Act::BACK);
    CHECK(b.in(Stage::READY));
    b.comm.noPool = false;
    b.wait(1.1);
    CHECK(b.in(Stage::IDLE));
    b.close();

    sCase = "clock alone on the very first run";
    b.fs.files.clear();
    b.open(sat);
    b.comm.gpx = nullptr;
    b.act(Act::BEGIN);
    b.wait(61);
    b.act(Act::OPEN);
    CHECK(b.in(Stage::READY) && b.s().rowCount == 2);
    b.act(Act::OPEN);
    b.wait(1500);
    b.act(Act::OPEN);
    b.act(Act::OPEN);
    y = b.file<Year>("Data/y2026.bin");
    CHECK(b.s().inked == 1 && y.week[48].course == 0 && y.week[48].line.n > 50 && y.week[48].line.estimated(9));
    b.close();

    sCase = "a full disk";
    b.fs.files.clear();
    b.open(sat);
    b.runAll(porirua);
    b.fs.failWritesAfterBytes = b.fs.bytesWritten;
    b.act(Act::OPEN);
    CHECK(b.in(Stage::IDLE) && b.has(kPendingPath) && !b.has(kGoingPath));
    b.fs.failWritesAfterBytes = static_cast<size_t>(-1);
    b.close();
    b.open(sat);
    CHECK(b.in(Stage::DONE));
    b.act(Act::OPEN);
    CHECK(b.file<Year>("Data/y2026.bin").week[48].inked());
    b.close();

    std::printf(sFailures ? "%d FAILED\n" : "service_test: all passed\n", sFailures);
    return sFailures != 0;
}
