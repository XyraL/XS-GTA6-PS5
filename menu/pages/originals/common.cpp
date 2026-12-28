#include "misc/photo.hpp"
#include "originals/originals.hpp"

using namespace ol;

namespace originals {

void showLine(const char *big, uint32_t color, const char *small) {
    constexpr float top = 330.0F; /* below the race and the roulette */
    constexpr float height = 110.0F;
    static uint32_t shownIn; /* frame */
    static int32_t lines;
    if (photoMode) {
        return;
    }
    if (shownIn != frameNumber()) {
        shownIn = frameNumber();
        lines = 0;
    }
    const TextBox box = {
        .x = 920.0F,
        .y = top + (height * static_cast<float>(lines++)),
        .width = 2000.0F,
        .height = height,
        .align = Align::Center,
    };
    const TextSpan spans[] = {
        {.text = big, .size = 66, .color = color, .font = TextFont::Headline},
        {.text = small, .size = 34, .color = gray},
    };
    showOverlayText(box, spans);
}

void writeClock(TextWriter &out, int32_t seconds) {
    out.append(seconds / 60, seconds % 60 < 10 ? ":0" : ":", seconds % 60);
}

void writePoints(TextWriter &out, int32_t points) {
    constexpr int32_t thousand = 1000;
    int32_t part = 1;
    while (points / part >= thousand) {
        part *= thousand;
    }
    out.append(points / part);
    while (part > 1) {
        part /= thousand;
        const int32_t three = points / part % thousand;
        out.append(three < 10 ? ",00" : (three < 100 ? ",0" : ","), three);
    }
}

bool isRoadVehicle(const Vehicle &vehicle) {
    const VehicleInfo *const info = infoOf(static_cast<VehicleModel>(vehicle.model()));
    return info && info->kind <= VehicleKind::Military && info->kind != VehicleKind::Bicycle;
}

void pay(int32_t cash) {
    const Player player = Player::current();
    const int64_t most = player.mostToAdd();
    const int64_t part = cash < most ? cash : most;
    if (part > 0 && player.addMoney(part)) {
        char text[48];
        TextWriter out(text);
        out.append("~g~+$");
        writePoints(out, static_cast<int32_t>(part));
        showHelp(out.text());
    }
}

} // namespace originals
