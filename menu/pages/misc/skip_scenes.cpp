#include "common/real_time.hpp"
#include "misc/misc.hpp"

using namespace ol;

bool skipsScenes;

namespace {

/* Holds the game's own button for skipping a cutscene. How long it takes and when to give up are from Kerosene (MIT),
 * after worldsmith by worldsmithh and palmline by Raxu14. */
class SceneSkipper {
  public:
    void update() {
        const float passed = realTime_.passed();
        if (!skipsScenes || !isScene()) {
            seconds_ = 0.0F;
            return;
        }
        seconds_ += passed;
        const float held = seconds_ - before;
        if (held < 0.0F || held > longest) {
            return; /* it has only just begun, or it cannot be skipped */
        }
        constexpr float round = holdSeconds + restSeconds;
        const auto rounds = static_cast<float>(static_cast<int32_t>(held / round));
        if (held - (rounds * round) < holdSeconds) {
            constexpr int32_t player = 0;
            constexpr uint32_t skipCutscene = 0xcdc4e4e9; /* INPUT_SKIP_CUTSCENE */
            menu::natives::buttonHold.call(player, skipCutscene, 1.0F);
        }
    }

  private:
    static constexpr float before = 0.7F; /* seconds */
    static constexpr float holdSeconds = 2.0F;
    static constexpr float restSeconds = 0.5F;
    static constexpr float longest = 10.0F;

    /* In a scene the game shows a camera of its own and moves the player. With a camera of the menu, such as the one of
     * photo mode, the player still has control. */
    static bool isScene() {
        constexpr int32_t player = 0;
        return !menu::natives::gameCameraShown.call<bool>() && !menu::natives::playerHasControl.call<bool>(player);
    }

    RealTime realTime_;
    float seconds_ = 0.0F; /* in this scene */
};

SceneSkipper skipper;

constexpr Setting settings[] = {
    {"skip_cutscenes", skipsScenes, false},
};

} // namespace

const Feature skipScenesFeature = {.settings = settings, .frame = [] { skipper.update(); }};
