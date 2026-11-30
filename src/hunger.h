#ifndef BLOCKFORGE_C_HUNGER_H
#define BLOCKFORGE_C_HUNGER_H

#include <stdbool.h>
#include <stdint.h>

/* bg.h defines the full type; the food scan only needs its name here. */
struct BgStack;

/* The hunger bar is ten drumsticks, two points each. Eating fills it, work
 * empties it: first the hidden saturation buffer, then the bar itself. Food
 * never heals directly any more; it pays for the slow regeneration that only
 * runs while the bar is nearly full. An empty bar starves the player instead.
 *
 * Everything here is plain arithmetic so the headless checks can drive the
 * whole economy without a window, a world or a clock. */

#define BG_HUNGER_MAX 20.0f
#define BG_HUNGER_ICONS 10
/* Eating is refused at (or within a rounding error of) a full bar. */
#define BG_HUNGER_FULL_EPSILON 0.01f
/* Regeneration only runs on the top tenth of the bar. */
#define BG_HUNGER_REGEN_MIN 18.0f
#define BG_HUNGER_REGEN_INTERVAL 3.0f
/* Each regenerated point of health costs this much work. */
#define BG_HUNGER_REGEN_COST 3.0f
/* Sprinting needs more than a sliver of the bar left. */
#define BG_HUNGER_SPRINT_MIN 6.0f
/* Work needed to spend one point of the bar. */
#define BG_HUNGER_EXHAUSTION_PER_POINT 4.0f
#define BG_HUNGER_STARVE_INTERVAL 4.0f

typedef struct BgHunger {
    /* 0 .. BG_HUNGER_MAX, the visible bar. */
    float level;
    /* Invisible buffer spent before the bar; never above level. */
    float saturation;
    /* Work done since the last point was spent. */
    float exhaustion;
    /* Seconds banked toward the next regenerated point. */
    float regen_timer;
    /* Seconds banked toward the next starvation wound. */
    float starve_timer;
} BgHunger;

/* What one hunger step asks the caller to do to the health pool. */
typedef struct BgHungerTick {
    int heal;
    int damage;
} BgHungerTick;

void bg_hunger_init(BgHunger *hunger);

/* Nutrition and saturation a food restores; false for anything inedible. */
bool bg_hunger_food(uint16_t item, float *nutrition, float *saturation);

/* The most filling food in the pack, BG_AIR when it holds none. Cooked meals
 * outrank raw ones so a single eat key always spends the better meal. */
uint16_t bg_hunger_best_food(const struct BgStack *slots, int slot_count);

bool bg_hunger_can_eat(const BgHunger *hunger);

/* Eats one item: fills the bar and the buffer, clamped. False when the item
 * is not food or the bar is already full. */
bool bg_hunger_eat(BgHunger *hunger, uint16_t item);

/* Adds work. Every BG_HUNGER_EXHAUSTION_PER_POINT spends one point, first from
 * the saturation buffer and then from the bar. */
void bg_hunger_exhaust(BgHunger *hunger, float points);

bool bg_hunger_sprint_allowed(const BgHunger *hunger);

/* Advances both timers and reports what health should change this step. The
 * caller applies it, so the hunger module never touches the player. */
BgHungerTick bg_hunger_tick(BgHunger *hunger, int health, int health_max, float dt);

/* How many of the icon's seven columns are lit, 0..7. Icon i covers the points
 * from 2i to 2i+2, so the last drumstick fills in halves on the bar. */
int bg_hunger_icon_columns(const BgHunger *hunger, int icon);

#endif /* BLOCKFORGE_C_HUNGER_H */
