// The service through whole days: counting with the app closed, restarts, midnight, peaks, laps, changes by hand.
#include "bench.hpp"

static bool near(double a, double b, double by) { return std::fabs(a - b) <= by; }

int main()
{
    using S = Snap;
    const int32_t mon = dayOf(2026, 12, 21);
    {
        sCase = "closed all day";
        Bench b;
        b.boot();
        CHECK(b.comm.press.on && b.comm.steps.on && b.comm.press.latency == 20000 && b.comm.press.period == 2000);
        b.w.go({sit(30), stairs(12), sit(60), walk(20), stairs(6), sit(60)});
        CHECK(near(b.total(), 18, 1.5));
        CHECK(b.comm.snaps == 0 && b.comm.gui == 0);
        const Log l = b.file();
        CHECK(l.find(mon) && l.find(mon)->count == 2 && l.find(mon)->row[0].minute == 8 * 60 + 31);
        // What the battery pays for: the times the processor is woken with nobody walking.
        const int before = b.comm.wakes;
        b.w.go(sit(60));
        std::printf("wake-ups in an hour at rest: %d\n", b.comm.wakes - before);
        CHECK(b.comm.wakes - before <= 200);

        sCase = "open in the middle of a climb";
        b.w.go({stairs(9)});
        b.gui(true);
        CHECK(b.comm.press.latency == 0 && b.comm.press.period == 1000);
        b.w.go({stairs(9)});
        CHECK(b.has(S::RISING) && !b.has(S::LIFT) && b.comm.last.rate > 9 && b.comm.last.gain > 12);
        std::printf("live after 18 m: gain %.1f, counted %.1f, rate %.1f (true %.1f)\n", b.comm.last.gain, b.comm.last.counted, b.comm.last.rate, .175 * 1.6 * 60);
        b.w.go(sit(3));
        CHECK(near(b.total(), 36, 3) && !b.has(S::RISING) && b.comm.last.rate == 0);
        b.gui(false);
        CHECK(b.comm.press.latency == 20000);

        sCase = "a lift, counted by hand";
        b.w.go({stand(20), lift(30), stand(60), sit(3)});
        Log x = b.file();
        const Day &d = *x.find(mon);
        CHECK(near(b.total(), 36, 3) && d.count == 4 && d.row[3].kind == Row::LIFT && near(d.row[3].dm / 10., 30, 1));
        b.gui(true);
        const double was = b.total();
        b.act(Act::TOGGLE, 3, mon, d.row[3].minute);
        CHECK(near(b.total() - was, 30, 1) && b.file().find(mon)->row[3].kind == Row::ADDED);
        b.act(Act::TOGGLE, 3, mon, d.row[3].minute + 1);      // not the line the wearer saw
        CHECK(near(b.total() - was, 30, 1));
        b.act(Act::TOGGLE, 3, mon, d.row[3].minute);
        CHECK(b.total() == was);
        b.act(Act::TOGGLE, 0, mon, d.row[0].minute);
        CHECK(near(was - b.total(), 12, 1.5) && b.file().find(mon)->row[0].kind == Row::OFF);
        b.act(Act::TOGGLE, 0, mon, d.row[0].minute);
        CHECK(b.total() == was);
    }
    {
        sCase = "live lift";
        Bench b;
        b.boot();
        b.gui(true);
        CHECK(!b.has(S::READY));
        b.w.go(sit(2));
        CHECK(b.has(S::READY) && !b.has(S::RISING));
        b.w.go({walk(1), stand(25), lift(20)});
        CHECK(b.has(S::RISING) && b.has(S::LIFT) && b.comm.last.rate > 25);
        b.w.go(stand(90));
        CHECK(!b.has(S::RISING) && b.total() == 0);
    }
    {
        sCase = "restart on a hill";
        Bench b;
        b.boot();
        b.w.go({sit(5), walk(20, .1)});
        const double truth = b.w.truth;
        b.crash();
        std::printf("restart after %.0f m: %.0f m in the file\n", truth, b.total());
        CHECK(near(b.total(), truth, 20) && b.total() > truth - 20);
        b.w.go(walk(2, .1));                                  // off for two minutes
        b.boot();
        b.w.go({walk(20, .1), sit(5)});
        std::printf("... and at the top: %.0f of %.0f m\n", b.total(), b.w.truth);
        CHECK(near(b.total(), b.w.truth - 16, 24));
        const double t = b.total();
        b.close();                                            // an orderly stop, then a cut-off write
        b.fs.files[std::string(kLogPath) + ".new"] = b.fs.files[kLogPath];
        b.fs.files.erase(kLogPath);
        CHECK(b.total() == t);
        b.boot();
        b.w.go(sit(5));
        CHECK(b.total() == t);
    }
    {
        sCase = "eight days";
        Bench b(3);
        b.boot();
        for (int i = 0; i < 8; ++i) b.w.go({sit(120), stairs(12), sit(22 * 60)});
        Log l = b.file();
        CHECK(!l.find(mon) && l.find(mon + 7) && near(l.total / 10., 96, 9));
        double week = 0;
        for (int i = 1; i < 8; ++i) { CHECK(l.find(mon + i) && l.find(mon + i)->count == 1); week += l.find(mon + i) ? l.find(mon + i)->dm / 10. : 0; }
        CHECK(near(l.week() / 10., week, .1));
    }
    {
        sCase = "peaks and laps";
        Bench b;
        Log l;
        l.total = 2510;                                       // 9 m below Rangitoto
        l.seen = true;
        b.boot(); b.close();
        CHECK(save(b.kernel, kLogPath, l));
        b.boot();
        b.w.go({sit(2), stairs(15), sit(3)});
        CHECK(b.file().reached == 1 && b.file().shown == 0 && b.comm.buzz == 1 && b.comm.gui == 1);
        b.gui(true);
        b.act(Act::POSTER, 9);
        CHECK(b.file().shown == 1);
        b.gui(false);
        b.crash();
        l = b.file();
        l.total = 212800;
        l.reached = l.shown = 14;
        CHECK(save(b.kernel, kLogPath, l));
        b.boot();
        b.w.go({sit(2), stairs(100), sit(3)});
        CHECK(b.file().reached == 15 && b.comm.gui == 2);
        b.gui(true);
        b.act(Act::LAP);
        CHECK(b.file().lap == 1);                             // the poster comes first
        b.act(Act::POSTER, 15);
        CHECK(b.file().lapDone());
        b.act(Act::LAP);
        l = b.file();
        CHECK(l.lap == 2 && l.reached == 0 && near(l.climbed() / 10., 93, 4));
        b.act(Act::LAP);
        CHECK(b.file().lap == 2);
    }
    {
        sCase = "weather";
        Bench b(1, {-9, 0, 0});
        b.boot();
        b.gui(true);
        b.w.go(sit(15));
        CHECK(b.has(S::HOLD));
        b.w.go({stairs(12), sit(20)});
        CHECK(b.total() == 0 && b.file().day[mon % 7].count == 1 && b.file().day[mon % 7].row[0].kind == Row::HELD);
        b.w.air.drift = 0;
        b.w.go(sit(15));
        std::printf("held in a front: %.1f of 12 m\n", b.total());
        CHECK(!b.has(S::HOLD) && near(b.total(), 12, 4));
    }
    {
        sCase = "no sensor";
        Bench b;
        b.comm.noSensor = true;
        b.boot();
        b.w.go(sit(9));
        CHECK(!b.comm.ended);
        b.w.go(sit(3));
        CHECK(b.comm.ended);
        b.thread.join();
    }
    {
        sCase = "a full day of lines";
        Log l;
        Gain g;
        g.fresh = true;
        for (int i = 0; i < 40; ++i) {
            g.kind = i % 2 ? Gain::LIFT : Gain::FOOT;
            g.metres = 10 + i;
            l.add(g, mon, uint16_t(300 + i * 20));
        }
        uint32_t sum = 0;
        for (int i = 0; i < l.find(mon)->count; ++i) sum += l.find(mon)->row[i].counts() ? l.find(mon)->row[i].dm : 0;
        CHECK(sum == l.total && l.total == (20 * 10 + 380) * 10);
    }
    std::printf(sFailures ? "service: %d FAILED\n" : "service: ok\n", sFailures);
    return sFailures != 0;
}
