#pragma once

#include "ol/ol.hpp"

/* How people walk with the player. */
enum class Formation : uint8_t {
    Loose, /* the game decides where they walk */
    Line,
    File,
    Wedge,
    Circle,
    Beside,
};

extern const char *const formationNames[];

/* Metres from the player. */
struct FormationPlace {
    float right = 0.0F;
    float ahead = 0.0F;
};

/* How fast to go to a place that many metres away. */
ol::Pace paceFor(float distance);

/* Where one of `count` people belongs. */
FormationPlace placeIn(Formation formation, int32_t index, int32_t count, float spacing);

/* Sends people to their places. */
class FormationOrders {
  public:
    static constexpr int32_t most = 16;

    /* Call it twice a second: an order is only given when something changed, or when somebody stands there. */
    void update(ol::List<const ol::Person> people, Formation formation, float spacing);

    /* Makes the next update give all orders again. */
    void forget();

  private:
    struct Order {
        ol::Person person;
        ol::Vec3 place;
        ol::Pace pace = ol::Pace::Walk;
        ol::Vec3 seenAt;
        int32_t stood = 0; /* updates in a row without a step */

        [[nodiscard]] bool isLike(const Order &other) const;

        /* Something made them stop on the way. */
        [[nodiscard]] bool isStuck();
    };

    Order orders_[most]; /* the last ones */
};

inline constexpr auto formationNeeds = ol::listOf<ol::natives::pedWalkTo, ol::natives::pedStopTasks>;
