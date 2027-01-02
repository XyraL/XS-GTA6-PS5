#include "online/chat.hpp"

#include "ol/box.hpp"

using namespace ol;

namespace lan {

namespace {

struct Line {
    char name[XL_NAME + 2] = {};
    char text[XL_TEXT] = {};
    uint32_t color = 0;
    uint32_t addedAt = 0;
    bool isUsed = false;
};

Line lines[5]; /* the newest one is the last */

/* As much as fits into a line on the screen. */
constexpr int32_t longest = 90;

Line announcement;

struct Said {
    char text[48] = {};
    uint32_t at = 0;
};

Said said[XL_MOST_PLAYERS];

void showAnnouncement() {
    constexpr uint32_t stays = 300; /* frames */
    constexpr uint32_t gold = 0xffe36e;
    constexpr int32_t size = 62;
    constexpr int32_t small = 44;
    constexpr int32_t manyLetters = 50;
    if (!announcement.isUsed) {
        return;
    }
    if (tickNumber() - announcement.addedAt > stays) {
        announcement.isUsed = false;
        return;
    }
    const TextSpan spans[] = {{.text = announcement.text,
                               .size = textLength(announcement.text) > manyLetters ? small : size,
                               .color = gold,
                               .font = TextFont::Bold}};
    showOverlayText({.x = 0.0F, .y = 420.0F, .width = stageWidth, .height = 90.0F, .align = Align::Center}, spans);
}

} // namespace

void addLine(const char *name, uint32_t color, const char *text) {
    for (int32_t i = 1; i < count(lines); i++) {
        lines[i - 1] = lines[i];
    }
    Line &line = lines[count(lines) - 1];
    line = {.color = color, .addedAt = tickNumber(), .isUsed = true};
    if (*name != '\0') {
        TextWriter(line.name).append(name, ": ");
    }
    copyText(line.text, sizeof line.text, text, clamp<size_t>(textLength(text), 0, longest));
}

void rememberSaid(int32_t player, const char *text) {
    if (player >= 0 && player < count(said)) {
        Said &now = said[player];
        now.at = tickNumber();
        TextWriter writer(now.text);
        constexpr int32_t most = 40;
        if (textLength(text) > most) {
            char start[most + 1];
            copyText(start, sizeof start, text, static_cast<size_t>(most));
            writer.append(start, "...");
        } else {
            writer.append(text);
        }
    }
}

const char *saidBy(int32_t player) {
    constexpr uint32_t stays = 210; /* frames */
    const bool isFresh =
        player >= 0 && player < count(said) && said[player].text[0] != '\0' && tickNumber() - said[player].at < stays;
    return isFresh ? said[player].text : "";
}

void announce(const char *text) {
    announcement = {.addedAt = tickNumber(), .isUsed = true};
    copyText(announcement.text, text);
}

void showChat() {
    constexpr uint32_t stays = 360; /* frames */
    constexpr uint32_t white = 0xf2f4f8;
    constexpr uint32_t gray = 0xa8adba;
    constexpr int32_t size = 32;
    constexpr float left = 90.0F;
    constexpr float bottom = 1380.0F;
    constexpr float height = 52.0F;
    for (int32_t i = 0; i < count(lines); i++) {
        Line &line = lines[i];
        if (!line.isUsed) {
            continue;
        }
        if (tickNumber() - line.addedAt > stays) {
            line.isUsed = false;
            continue;
        }
        const bool isNote = line.name[0] == '\0';
        const TextSpan spans[] = {
            {.text = line.name, .size = size, .color = line.color, .font = TextFont::Bold},
            {.text = line.text, .size = size, .color = isNote ? gray : white, .font = TextFont::Regular},
        };
        const float y = bottom - (static_cast<float>(count(lines) - i) * height);
        showOverlayText({.x = left, .y = y, .width = 2400.0F, .height = height}, spans);
    }
    showAnnouncement();
}

void clearChat() {
    announcement = {};
    for (Line &line : lines) {
        line = {};
    }
    for (Said &each : said) {
        each = {};
    }
}

void writeChat() {
    typeText("Write to everybody", "", [](const char *text) {
        if (*text != '\0') {
            online::chat(text);
        }
    });
}

} // namespace lan
