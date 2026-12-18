#include <switch.h>
#include <array>
#include <chrono>
#include <cstdio>
#include <string>
#include <sys/stat.h>
#include <vector>

int nx_sim_main(int argc, char** argv);

int main() {
    consoleInit(nullptr);
    std::printf("PhantomCrash-NX 0.2.0 - headless ARM64 simulator\n");
    std::printf("Running the existing simulator across all stage selectors.\n"
                "Results: sdmc:/switch/PhantomCrash-NX/sim.log\n"
                "The application exits after the batch.\n");
    consoleUpdate(nullptr);
    mkdir("sdmc:/switch", 0755);
    mkdir("sdmc:/switch/PhantomCrash-NX", 0755);
    const char* log = "sdmc:/switch/PhantomCrash-NX/sim.log";
    if (!std::freopen(log, "w", stdout)) {
        consoleExit(nullptr);
        return 1;
    }
    std::setvbuf(stdout, nullptr, _IOLBF, 0);
    std::freopen("sdmc:/switch/PhantomCrash-NX/sim-error.log", "w", stderr);
    std::setvbuf(stderr, nullptr, _IOLBF, 0);
    PadState pad;
    padConfigureInput(1, HidNpadStyleSet_NpadStandard);
    padInitializeDefault(&pad);
    unsigned passed = 0, attempted = 0;
    for (unsigned stage = 0; stage < 8 && appletMainLoop(); ++stage) {
        padUpdate(&pad);
        if (padGetButtons(&pad) & HidNpadButton_Plus) break;
        std::vector<std::string> args{
            "pc_sim", "--data", "sdmc:/switch/PhantomCrash-NX/data",
            "--cooked", "sdmc:/switch/PhantomCrash-NX/cooked", "--stage", std::to_string(stage),
            "--frames", "600", "--demo", "--opponents", "1,2,3,4,5",
            "--hash", "120", "--rollback", "120", "--time", "--seed", "0"};
        std::vector<char*> argv;
        for (auto& arg : args) argv.push_back(arg.data());
        const auto start = std::chrono::steady_clock::now();
        std::printf("=== case %u BEGIN ===\n", stage);
        const int result = nx_sim_main(static_cast<int>(argv.size()), argv.data());
        const auto ms = std::chrono::duration_cast<std::chrono::milliseconds>(
            std::chrono::steady_clock::now() - start).count();
        std::printf("=== case %u result %d elapsed %lld ms ===\n",
                    stage, result, static_cast<long long>(ms));
        ++attempted;
        passed += result == 0;
    }
    std::printf("Batch: %u/%u passed (8 planned); see rollback counts above.\n", passed, attempted);
    std::fflush(stdout);
    std::fflush(stderr);
    consoleExit(nullptr);
    return 0;
}
