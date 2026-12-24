// The clockface GUI must get its Refresh out on resume: the service re-reads the picker's choice only then.

#include "GuiHarness.hpp"

#include "Commands.hpp"

namespace {

void lostRefreshIsSentAgain()
{
    static Gui g;
    static int lose = 0, got = 0;
    g.comm.onSend = [](SDK::MessageBase *m) {
        if (m->getType() != CustomMessage::REFRESH) return true;
        if (lose > 0) { --lose; return false; }
        ++got;
        return true;
    };
    g.check(5000, [] { CHECK_EQ(got, 1); });
    g.suspend(6000);
    g.check(60000, [] { lose = 3; });
    g.resume(60001);
    g.run(70000);
    CHECK_EQ(got, 2);   // once per resume, however many tries it took
}

} // namespace

int main() { return runForked("lostRefreshIsSentAgain", lostRefreshIsSentAgain) ? 0 : 1; }
