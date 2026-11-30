#include "hunger.h"

#include "bg.h"

#define BG_HUNGER_ICON_COLUMNS 7
#define BG_HUNGER_ICON_POINTS 2.0f

static float clampf(float value, float low, float high) {
    if (value < low) {
        return low;
    }
    if (value > high) {
        return high;
    }
    return value;
}

void bg_hunger_init(BgHunger *hunger) {
    if (!hunger) {
        return;
    }
    hunger->level = BG_HUNGER_MAX;
    hunger->saturation = 5.0f;
    hunger->exhaustion = 0.0f;
    hunger->regen_timer = 0.0f;
    hunger->starve_timer = 0.0f;
}

bool bg_hunger_food(uint16_t item, float *nutrition, float *saturation) {
    if (item != BG_ITEM_MEAT) {
        return false;
    }
    if (nutrition) {
        *nutrition = 6.0f;
    }
    if (saturation) {
        *saturation = 4.0f;
    }
    return true;
}

bool bg_hunger_can_eat(const BgHunger *hunger) {
    if (!hunger) {
        return false;
    }
    return hunger->level < BG_HUNGER_MAX - BG_HUNGER_FULL_EPSILON;
}

bool bg_hunger_eat(BgHunger *hunger, uint16_t item) {
    float nutrition = 0.0f;
    float saturation = 0.0f;
    if (!hunger || !bg_hunger_food(item, &nutrition, &saturation)) {
        return false;
    }
    if (!bg_hunger_can_eat(hunger)) {
        return false;
    }
    hunger->level = clampf(hunger->level + nutrition, 0.0f, BG_HUNGER_MAX);
    hunger->saturation = clampf(hunger->saturation + saturation, 0.0f, hunger->level);
    return true;
}

void bg_hunger_exhaust(BgHunger *hunger, float points) {
    if (!hunger || points <= 0.0f) {
        return;
    }
    hunger->exhaustion += points;
    if (hunger->level <= 0.0f) {
        hunger->level = 0.0f;
        hunger->saturation = 0.0f;
        /* An empty bar must not bank work: otherwise every later meal would
         * vanish the instant it was eaten. */
        if (hunger->exhaustion > BG_HUNGER_EXHAUSTION_PER_POINT) {
            hunger->exhaustion = BG_HUNGER_EXHAUSTION_PER_POINT;
        }
        return;
    }
    while (hunger->exhaustion >= BG_HUNGER_EXHAUSTION_PER_POINT && hunger->level > 0.0f) {
        hunger->exhaustion -= BG_HUNGER_EXHAUSTION_PER_POINT;
        if (hunger->saturation > 0.0f) {
            hunger->saturation -= 1.0f;
            if (hunger->saturation < 0.0f) {
                hunger->saturation = 0.0f;
            }
        } else {
            hunger->level -= 1.0f;
        }
    }
    if (hunger->level <= 0.0f) {
        hunger->level = 0.0f;
        hunger->saturation = 0.0f;
        if (hunger->exhaustion > BG_HUNGER_EXHAUSTION_PER_POINT) {
            hunger->exhaustion = BG_HUNGER_EXHAUSTION_PER_POINT;
        }
    }
    if (hunger->saturation > hunger->level) {
        hunger->saturation = hunger->level;
    }
}

bool bg_hunger_sprint_allowed(const BgHunger *hunger) {
    if (!hunger) {
        return false;
    }
    return hunger->level > BG_HUNGER_SPRINT_MIN;
}

BgHungerTick bg_hunger_tick(BgHunger *hunger, int health, int health_max, float dt) {
    BgHungerTick out;
    out.heal = 0;
    out.damage = 0;
    if (!hunger || dt <= 0.0f) {
        return out;
    }

    if (hunger->level >= BG_HUNGER_REGEN_MIN && health > 0 && health < health_max) {
        hunger->regen_timer += dt;
        while (hunger->regen_timer >= BG_HUNGER_REGEN_INTERVAL) {
            hunger->regen_timer -= BG_HUNGER_REGEN_INTERVAL;
            out.heal += 1;
            bg_hunger_exhaust(hunger, BG_HUNGER_REGEN_COST);
            if (hunger->level < BG_HUNGER_REGEN_MIN) {
                /* The last point of the buffer can drop the bar below the
                 * regeneration threshold; stop there instead of banking a
                 * timer that has nothing to spend. */
                hunger->regen_timer = 0.0f;
                break;
            }
        }
    } else {
        hunger->regen_timer = 0.0f;
    }

    if (hunger->level <= 0.0f && health > 0) {
        hunger->starve_timer += dt;
        while (hunger->starve_timer >= BG_HUNGER_STARVE_INTERVAL) {
            hunger->starve_timer -= BG_HUNGER_STARVE_INTERVAL;
            out.damage += 1;
        }
    } else {
        hunger->starve_timer = 0.0f;
    }

    return out;
}

int bg_hunger_icon_columns(const BgHunger *hunger, int icon) {
    if (!hunger || icon < 0 || icon >= BG_HUNGER_ICONS) {
        return 0;
    }
    const float points = hunger->level - (float)icon * BG_HUNGER_ICON_POINTS;
    if (points <= 0.0f) {
        return 0;
    }
    if (points >= BG_HUNGER_ICON_POINTS) {
        return BG_HUNGER_ICON_COLUMNS;
    }
    const float fraction = points / BG_HUNGER_ICON_POINTS;
    int columns = (int)(fraction * (float)BG_HUNGER_ICON_COLUMNS + 0.5f);
    if (columns < 1) {
        columns = 1;
    }
    if (columns > BG_HUNGER_ICON_COLUMNS) {
        columns = BG_HUNGER_ICON_COLUMNS;
    }
    return columns;
}
