// State-machine tests only. Targets are booleans, never executable memory.
#ifdef NDEBUG
#undef NDEBUG
#endif
#include <array>
#include <cassert>
#include <cstdio>

enum class State { Idle, Active, Faulted };

struct Targets {
    std::array<bool, 3> installed{};
    int failInstall = -1;
    int failRemove = -1;
    int installCalls = 0;

    bool install(int index) {
        ++installCalls;
        if (index == failInstall) return false;
        assert(!installed[index]);
        installed[index] = true;
        return true;
    }

    bool remove(int index) {
        if (index == failRemove) return false;
        assert(installed[index]);
        installed[index] = false;
        return true;
    }
};

struct Installer {
    Targets& targets;
    State state = State::Idle;
    std::array<bool, 3> owned{};

    bool stop() {
        bool clean = true;
        for (int i = 2; i >= 0; --i) {
            if (!owned[i]) continue;
            if (targets.remove(i)) owned[i] = false;
            else clean = false;
        }
        state = clean ? State::Idle : State::Faulted;
        return clean;
    }

    bool start() {
        if (state == State::Active) return true;
        if (state == State::Faulted) return false;
        for (int i = 0; i < 3; ++i) {
            if (!targets.install(i)) {
                stop();
                return false;
            }
            owned[i] = true;
        }
        state = State::Active;
        return true;
    }
};

int main() {
    // Repeated start must not install targets twice; repeated stop is safe.
    {
        Targets targets;
        Installer installer{targets};
        assert(installer.start());
        assert(installer.start());
        assert(targets.installCalls == 3);
        assert(installer.state == State::Active);
        assert(installer.stop() && installer.stop());
        assert((targets.installed == std::array<bool, 3>{false, false, false}));
        assert(installer.state == State::Idle);
    }
    // Failure at each target must roll back all previously installed targets.
    for (int failure = 0; failure < 3; ++failure) {
        Targets targets;
        targets.failInstall = failure;
        Installer installer{targets};
        assert(!installer.start());
        assert(targets.installCalls == failure + 1);
        assert(installer.state == State::Idle);
        assert((targets.installed == std::array<bool, 3>{false, false, false}));
        targets.failInstall = -1;
        assert(installer.start() && installer.stop());
    }
    // Failed rollback must block restart until cleanup succeeds.
    {
        Targets targets;
        targets.failInstall = 2;
        targets.failRemove = 0;
        Installer installer{targets};
        assert(!installer.start());
        assert(installer.state == State::Faulted);
        assert((targets.installed == std::array<bool, 3>{true, false, false}));
        assert(!installer.start() && targets.installCalls == 3);
        targets.failRemove = -1;
        assert(installer.stop());
        assert(installer.state == State::Idle);
        assert((targets.installed == std::array<bool, 3>{false, false, false}));
    }
    // Failed stop retains ownership of the failed target for a later retry.
    {
        Targets targets;
        Installer installer{targets};
        assert(installer.start());
        targets.failRemove = 1;
        assert(!installer.stop());
        assert(installer.state == State::Faulted);
        assert((targets.installed == std::array<bool, 3>{false, true, false}));
        targets.failRemove = -1;
        assert(installer.stop());
        assert(installer.state == State::Idle);
    }
    std::puts("Simulated installation lifecycle passed");
}
