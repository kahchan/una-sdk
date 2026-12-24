// The picker is a full-size face with a fixed 10:09, so it must never stay on screen by itself.

#include "GuiHarness.hpp"

#include "AtelierShared.hpp"

namespace {

using Id = Gui::Btn::Id;
constexpr Id kL2 = Id::SW3, kR1 = Id::SW2, kR2 = Id::SW4;

void near(int64_t at, int64_t want) { CHECK(at >= want && at <= want + 500); if (at < want || at > want + 500) std::printf("  closed at %lld, want %lld\n", (long long)at, (long long)want); }

void closesWithNoKey()
{
    static Gui g;
    g.run(120000);
    near(g.sys.exitAt, 30000);
    CHECK_EQ(AtelierShared::readFace(g.fs), -1);   // leaving by itself chooses nothing
}

void everyKeyRestartsTheTime()
{
    static Gui g;
    g.click(20000, kL2);
    g.click(45000, kL2);
    g.run(120000);
    near(g.sys.exitAt, 75000);
}

void resumeRestartsTheTime()
{
    static Gui g;
    g.suspend(10000);
    g.resume(3600000);   // back an hour later: a full 30 s, not a flash
    g.run(3700000);
    near(g.sys.exitAt, 3630000);
}

void r1SavesAndCloses()
{
    static Gui g;
    g.click(1000, kL2);
    g.click(2000, kR1);
    g.run(120000);
    near(g.sys.exitAt, 2000);
    CHECK_EQ(AtelierShared::readFace(g.fs), 1);
}

void r2Closes()
{
    static Gui g;
    g.click(2000, kR2);
    g.run(120000);
    near(g.sys.exitAt, 2000);
}

void failedRenameStillCloses()
{
    static Gui g;
    g.fs.failRenames = true;   // Atelier reads the temporary, so the choice took effect
    g.click(1000, kL2);
    g.click(2000, kR1);
    g.run(120000);
    near(g.sys.exitAt, 2000);
    CHECK_EQ(AtelierShared::readFace(g.fs), 1);
}

void failedSaveStaysThenCloses()
{
    static Gui g;
    g.fs.failWriteOpenSuffix = ".tmp";
    g.click(2000, kR1);
    g.run(120000);
    near(g.sys.exitAt, 32000);
}

} // namespace

int main()
{
    bool ok = true;
#define T(f) ok &= runForked(#f, f)
    T(closesWithNoKey);
    T(everyKeyRestartsTheTime);
    T(resumeRestartsTheTime);
    T(r1SavesAndCloses);
    T(r2Closes);
    T(failedRenameStillCloses);
    T(failedSaveStaysThenCloses);
#undef T
    return ok ? 0 : 1;
}
