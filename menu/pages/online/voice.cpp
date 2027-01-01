#include "online/voice.hpp"

#include "online/players.hpp"
#include "online/rules.hpp"

using namespace ol;

namespace lan {

namespace {

using online::Device;

namespace ways {

constexpr int32_t speaking = 0;
constexpr int32_t holding = 1;
constexpr int32_t listening = 2;
constexpr const char *names[] = {"When you speak", "While you hold a button", "Not at all, only listen", nullptr};

} // namespace ways

constexpr const char *buttonNames[] = {"Touchpad", "D-pad Down", "D-pad Left", "L3", nullptr};
constexpr uint32_t talkButtons[] = {buttons::touchpad, buttons::padDown, buttons::padLeft, buttons::l3};
static_assert(count(buttonNames) == count(talkButtons) + 1, "a name for each button");

constexpr IntRange channelRange = {.min = 0, .max = 20, .step = 1, .initial = 0};
constexpr IntRange volumeRange = {.min = 0, .max = 300, .step = 10, .initial = 100};

bool isOn;
bool hearsSelf; /* not kept, as it is only for trying it out */
int32_t way;
int32_t button;
int32_t channel; /* of the radio, or 0 for none */
int32_t volume;

online::VoiceOptions options;

bool isPlaying() {
    return online::status().state == online::State::Joined;
}

/* --- The page --- */

void writeMicrophone(TextWriter &out) {
    constexpr int32_t steps = 12;
    const online::VoiceNow now = online::voice();
    if (!isOn || way == ways::listening) {
        out.append("Off");
        return;
    }
    if (!options.isOn) {
        out.append("Waits for a game");
        return;
    }
    switch (now.microphone) {
    case Device::Works: {
        const auto level = clamp(static_cast<int32_t>(now.level * 2.0F * static_cast<float>(steps)), 0, steps);
        out.append("Works ");
        for (int32_t i = 0; i < steps; i++) {
            out.append(i < level ? "|" : ".");
        }
        break;
    }
    case Device::Missing:
        out.append("None found. Plug in a headset");
        break;
    case Device::Silenced:
        out.append("Muted. Press the button on the controller");
        break;
    case Device::Failed:
        out.append("The PS5 refused it (", Hex{static_cast<uint32_t>(now.problem)}, ")");
        break;
    default:
        out.append("Starting...");
        break;
    }
}

void writeSpeakers(TextWriter &out) {
    const online::VoiceNow now = online::voice();
    if (!options.isOn) {
        out.append(isOn ? "Waits for a game" : "Off");
    } else if (now.speakers == Device::Failed) {
        out.append("The PS5 refused it (", Hex{static_cast<uint32_t>(now.problem)}, ")");
    } else {
        out.append(now.speakers == Device::Works ? "Works" : "Starting...");
    }
}

void writeReach(TextWriter &out) {
    const uint16_t reach = ruleNow(XL_RULE_VOICE);
    if (!isPlaying()) {
        out.append("Not in a game");
    } else if (reach == 0) {
        out.append("No voices in this game");
    } else if (reach >= XL_EVERYBODY) {
        out.append("Everybody hears you");
    } else {
        out.append("Up to ", int32_t{reach}, " m away");
    }
}

constexpr Item items[] = {
    Toggle("Voice chat", isOn).about("Those who are near hear you, and you hear them. It uses your microphone"),
    Info("Microphone", writeMicrophone),
    Info("Sound", writeSpeakers),
    Info("You are heard", writeReach),
    Section("Talking"),
    Choice("You talk", way, ways::names).withoutPosition(),
    Choice("Button", button, buttonNames)
        .withoutPosition()
        .about("Hold it to talk. When you talk without one, hold it to talk on the radio"),
    Number("Radio channel (0 = off)", channel, channelRange)
        .about("Everybody on the same channel hears it, wherever they are"),
    Section("Listening"),
    Number("Volume of the others", volume, volumeRange, "%"),
    Toggle("Hear yourself", hearsSelf).about("To try your microphone. It also works without a game"),
};

/* --- Every frame --- */

bool isButtonUsed() {
    return options.isOn && (way == ways::holding || (way == ways::speaking && options.channel != 0));
}

void chooseTalk() {
    const uint32_t talkButton = talkButtons[button];
    const bool isHeld = isButtonUsed() && padInput().isHeld(talkButton);
    if (isButtonUsed()) {
        hideFromGame(talkButton);
    }
    options.hasMicrophone = way != ways::listening;
    options.isByRadio = isHeld && options.channel != 0;
    switch (way) {
    case ways::speaking:
        options.talk = options.isByRadio ? XL_TALK_ALL : XL_TALK_LOUD;
        break;
    case ways::holding:
        options.talk = isHeld ? XL_TALK_ALL : XL_TALK_NOT;
        break;
    default:
        options.talk = XL_TALK_NOT;
        break;
    }
}

/* Who talks, above the chat's place, also when they are behind a wall or on the radio. */
void showTalkers() {
    constexpr int32_t size = 32;
    constexpr uint32_t green = 0x8ef0a6;
    constexpr uint32_t white = 0xf2f4f8;
    constexpr float left = 90.0F;
    constexpr float top = 1385.0F;
    const online::VoiceNow now = online::voice();
    char names[120];
    TextWriter writer(names);
    bool isFirst = true;
    if (now.isSending) {
        writer.append(options.isByRadio ? "You on the radio" : "You");
        isFirst = false;
    }
    for (int32_t i = 0; i < XL_MOST_PLAYERS; i++) {
        if ((now.players >> static_cast<uint32_t>(i) & 1U) != 0) {
            writer.append(isFirst ? "" : ", ", nameOfPlayer(i));
            isFirst = false;
        }
    }
    if (!isFirst) {
        const TextSpan spans[] = {{.text = "))) ", .size = size, .color = green, .font = TextFont::Bold},
                                  {.text = names, .size = size, .color = white, .font = TextFont::Regular}};
        showOverlayText({.x = left, .y = top, .width = 2400.0F, .height = 52.0F}, spans);
    }
}

void frame() {
    options.isOn = (isOn && isPlaying()) || hearsSelf;
    options.hearsSelf = hearsSelf;
    options.channel = static_cast<uint8_t>(!isPlaying() || ruleNow(XL_RULE_RADIO) != 0 ? channel : channelRange.min);
    options.volume = volume;
    options.muted = 0;
    for (int32_t i = 0; i < XL_MOST_PLAYERS; i++) {
        options.muted |= isMuted(i) ? 1U << static_cast<uint32_t>(i) : 0U;
    }
    const Vec3 ears = Player::current().position();
    const Vec3 look = cameraForward().horizontal().normalized();
    options.ears = {.x = ears.x, .y = ears.y, .z = ears.z};
    options.lookX = look.x;
    options.lookY = look.y;
    chooseTalk();
    online::setVoice(options);
    if (options.isOn) {
        showTalkers();
    }
}

/* In a loading screen nobody should hear what is said. */
void background() {
    if (options.isOn && !isInPlay()) {
        online::VoiceOptions quiet = options;
        quiet.talk = XL_TALK_NOT;
        online::setVoice(quiet);
    }
}

constexpr Setting settings[] = {
    {"voice_on", isOn, false},
    {"voice_way", way, ways::names, ways::speaking},
    {"voice_button", button, buttonNames, 0},
    {"voice_channel", channel, channelRange},
    {"voice_volume", volume, volumeRange},
};

} // namespace

const Page voicePage = {.title = "Voice chat", .items = items};

bool isTalking(int32_t player) {
    return options.isOn && (online::voice().players >> static_cast<uint32_t>(player) & 1U) != 0;
}

} // namespace lan

const Feature voiceFeature = {
    .settings = lan::settings,
    .init = [] { lan::hearsSelf = false; },
    .background = lan::background,
    .frame = lan::frame,
};
