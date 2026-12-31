// camrig.cutscene: flow rows and actions start a cutscene by its file name, and a name no file has is refused
#include "camrig/sim/CutsceneSystem.h"

#include "mealkit/core/Composition.h"
#include "mealkit/platform/Paths.h"
#include "mealkit/sim/Pool.h"
#include "mealkit/data/Tables.h"

#include <cstdio>
#include <filesystem>
#include <fstream>

namespace sys = mealkit::systems;
using mealkit::u32;

static int g_failed = 0;
#define CHECK(x)                                                                                                       \
    do {                                                                                                               \
        if (!(x)) {                                                                                                    \
            std::printf("%s(%d): FAIL %s\n", __FILE__, __LINE__, #x);                                                  \
            ++g_failed;                                                                                                \
        }                                                                                                              \
    } while (0)

// Something for a row to wait for: the only system here that reports an event
MEALKIT_STRUCT(Bell) {
    MEALKIT_FIELD(u32, rung, 0, "Times it rang");
};
static void step(sys::Context&, sys::Components<Bell>) {}
MEALKIT_SYSTEM(camrigTestBell, "bell") {
    system.match = true;
    system.component<Bell>();
    system.onStep<Bell, &step>();
    system.events = {"rings"};
}

int main() {
    namespace fs = std::filesystem;
    const fs::path dir = fs::temp_directory_path() / "mealkit_camrig_tests";
    fs::remove_all(dir);
    fs::create_directories(dir / "assets/cutscenes");
    for (const char* name : {"intro", "ending"})
        std::ofstream(dir / "assets/cutscenes" / (std::string(name) + ".cutscene"), std::ios::binary) << "@format cutscene 1\n";
    const std::string before = mealkit::projectRoot();
    mealkit::setProjectRoot(dir.string());

    sys::Composition composition;
    std::vector<std::string> errors;
    CHECK(sys::parseComposition("@format compose 1\nkind Match\n  use bell\n  use camrig.cutscene\norder\n  bell\n  camrig.cutscene\n  flow\n", "game.compose", composition, errors));
    sys::Runner runner;
    sys::ComponentStore parts;
    CHECK(runner.setup(composition, {}, parts, errors) && errors.empty());
    for (const std::string& e : errors) std::printf("%s\n", e.c_str());

    const auto* state = parts.edit<camrig::CutsceneState>(sys::kMatchKind, 0, "camrig.cutscene");
    CHECK(state && state->serial == 0);
    if (state) {
        const auto play = [&](const char* name, u32 tick) {
            return runner.act(parts, sys::kMatchKind, mealkit::sim::Id<int>{0, 1}, "camrig.cutscene", "play", 0.0f, tick, name);
        };
        CHECK(play("intro", 1) && state->serial == 1 && state->name == camrig::cutsceneHash("intro"));
        CHECK(play("intro", 2) && state->serial == 2); // the same one again counts as a new start
        CHECK(play("ending", 3) && state->serial == 3 && state->name == camrig::cutsceneHash("ending"));
        CHECK(!play(nullptr, 4) && state->serial == 3); // which one is needed
    }

    // Rows: a name a file has is taken, a misspelled one is reported at match start
    const auto rowIsTaken = [&](const char* with) {
        mealkit::sim::Table<sys::FlowRow> flow;
        flow.ids.push_back("row");
        flow.rows.emplace_back();
        flow.rows.back().when = "bell.rings", flow.rows.back().run = "camrig.cutscene.play", flow.rows.back().with = with;
        errors.clear();
        const bool ok = runner.setFlow(flow, errors);
        if (std::string(with) == "intro")
            for (const std::string& e : errors) std::printf("%s\n", e.c_str());
        return ok;
    };
    CHECK(rowIsTaken("intro"));
    CHECK(!rowIsTaken("intor") && !errors.empty());

    mealkit::setProjectRoot(before);
    fs::remove_all(dir);
    std::printf(g_failed ? "%d failed\n" : "camrig tests ok\n", g_failed);
    return g_failed ? 1 : 0;
}
