#include "hunger.h"

#include "bg.h"

#include <math.h>
#include <stdio.h>

static int failures = 0;

static void expect(int condition, const char *what) {
    if (!condition) {
        printf("FAIL %s\n", what);
        failures += 1;
    }
}

static int nearly(float a, float b) {
    return fabsf(a - b) < 0.0005f;
}

int main(void) {
    BgHunger hunger;
    bg_hunger_init(&hunger);
    expect(nearly(hunger.level, BG_HUNGER_MAX), "a fresh bar is full");
    expect(hunger.saturation > 0.0f, "a fresh bar has saturation");
    expect(!bg_hunger_can_eat(&hunger), "a full bar refuses food");
    expect(!bg_hunger_eat(&hunger, BG_ITEM_MEAT), "eating at full is refused");

    bg_hunger_exhaust(&hunger, BG_HUNGER_EXHAUSTION_PER_POINT * 5.0f);
    expect(nearly(hunger.level, 20.0f), "saturation absorbs work before the bar");
    expect(nearly(hunger.saturation, 0.0f), "five points of work empty the buffer");
    bg_hunger_exhaust(&hunger, BG_HUNGER_EXHAUSTION_PER_POINT);
    expect(nearly(hunger.level, 19.0f), "the next point comes from the bar");
    expect(bg_hunger_can_eat(&hunger), "a damaged bar accepts food");

    bg_hunger_exhaust(&hunger, BG_HUNGER_EXHAUSTION_PER_POINT * 3.0f);
    expect(nearly(hunger.level, 16.0f),
           "work spends the bar once the buffer is gone");

    /* Drop to a known low point and eat. */
    hunger.level = 10.0f;
    hunger.saturation = 0.0f;
    hunger.exhaustion = 0.0f;
    expect(bg_hunger_eat(&hunger, BG_ITEM_MEAT), "meat is eaten");
    expect(nearly(hunger.level, 16.0f), "meat restores six points");
    expect(nearly(hunger.saturation, 4.0f), "meat adds its saturation buffer");

    /* Overeating clamps at the top instead of overflowing. */
    hunger.level = 18.0f;
    hunger.saturation = 0.0f;
    expect(bg_hunger_eat(&hunger, BG_ITEM_MEAT), "near-full bar still eats");
    expect(nearly(hunger.level, BG_HUNGER_MAX), "eating clamps at the maximum");
    expect(hunger.saturation <= hunger.level, "saturation never exceeds the bar");

    expect(!bg_hunger_eat(&hunger, BG_ITEM_STICK), "sticks are not food");
    expect(!bg_hunger_food(BG_STONE, NULL, NULL), "blocks are not food");

    float nutrition = 0.0f;
    float saturation = 0.0f;
    expect(bg_hunger_food(BG_ITEM_MEAT, &nutrition, &saturation), "meat is food");
    expect(nearly(nutrition, 6.0f) && nearly(saturation, 4.0f), "meat values match");
    expect(bg_hunger_food(BG_ITEM_SEARED_MEAT, &nutrition, &saturation), "seared meat is food");
    expect(nearly(nutrition, 9.0f) && nearly(saturation, 6.0f), "seared meat values match");

    hunger.level = 12.0f;
    expect(bg_hunger_sprint_allowed(&hunger), "a fed player can sprint");
    hunger.level = BG_HUNGER_SPRINT_MIN;
    expect(!bg_hunger_sprint_allowed(&hunger), "sprint stops at the threshold");
    hunger.level = 0.0f;
    hunger.saturation = 0.0f;
    hunger.exhaustion = 0.0f;
    bg_hunger_exhaust(&hunger, 100.0f);
    expect(nearly(hunger.level, 0.0f), "an empty bar stays empty");
    expect(hunger.exhaustion <= BG_HUNGER_EXHAUSTION_PER_POINT,
           "an empty bar banks no work");

    /* Regeneration: only near-full, one point every interval, costs work. */
    bg_hunger_init(&hunger);
    BgHungerTick tick = bg_hunger_tick(&hunger, 10, 20, 1.0f);
    expect(tick.heal == 0 && tick.damage == 0, "nothing happens in one second");
    tick = bg_hunger_tick(&hunger, 10, 20, 2.5f);
    expect(tick.heal == 1, "regeneration heals after the interval");
    expect(hunger.exhaustion > 0.0f, "regeneration spends work");

    hunger.level = 19.0f;
    hunger.saturation = 0.0f;
    hunger.exhaustion = 0.0f;
    hunger.regen_timer = 0.0f;
    tick = bg_hunger_tick(&hunger, 10, 20, BG_HUNGER_REGEN_INTERVAL * 2.0f);
    expect(tick.heal >= 1, "several intervals can heal at once");
    expect(hunger.level < 19.0f, "regeneration drains the bar");

    hunger.level = 17.0f;
    hunger.regen_timer = 0.0f;
    tick = bg_hunger_tick(&hunger, 10, 20, 10.0f);
    expect(tick.heal == 0, "a bar below the threshold does not heal");
    expect(nearly(hunger.regen_timer, 0.0f), "no timer banks while starved of food");

    hunger.level = 20.0f;
    tick = bg_hunger_tick(&hunger, 20, 20, 10.0f);
    expect(tick.heal == 0, "a full health pool does not spend food");

    /* Starvation: an empty bar wounds on a fixed interval. */
    bg_hunger_init(&hunger);
    hunger.level = 0.0f;
    hunger.saturation = 0.0f;
    tick = bg_hunger_tick(&hunger, 20, 20, BG_HUNGER_STARVE_INTERVAL - 0.5f);
    expect(tick.damage == 0, "starvation waits for the interval");
    tick = bg_hunger_tick(&hunger, 20, 20, 1.0f);
    expect(tick.damage == 1, "starvation wounds once per interval");
    tick = bg_hunger_tick(&hunger, 20, 20, BG_HUNGER_STARVE_INTERVAL * 3.0f);
    expect(tick.damage == 3, "a long step starves repeatedly");
    tick = bg_hunger_tick(&hunger, 0, 20, 10.0f);
    expect(tick.damage == 0, "a dead player does not starve further");

    /* Icon fill: two points per icon, halves fill part way. */
    bg_hunger_init(&hunger);
    expect(bg_hunger_icon_columns(&hunger, 0) == 7, "a full icon is seven columns");
    expect(bg_hunger_icon_columns(&hunger, 9) == 7, "the last icon fills too");
    hunger.level = 13.0f;
    expect(bg_hunger_icon_columns(&hunger, 0) == 7, "full icons stay full");
    expect(bg_hunger_icon_columns(&hunger, 6) == 4, "a half icon fills four columns");
    expect(bg_hunger_icon_columns(&hunger, 7) == 0, "empty icons stay empty");
    hunger.level = 0.5f;
    expect(bg_hunger_icon_columns(&hunger, 0) >= 1, "a sliver still shows");
    expect(bg_hunger_icon_columns(&hunger, -1) == 0, "no negative icons");
    expect(bg_hunger_icon_columns(&hunger, BG_HUNGER_ICONS) == 0, "no past-the-end icons");

    /* The pack hands out its most filling food, cooked before raw. */
    BgStack pack[3];
    pack[0].item = BG_ITEM_MEAT;
    pack[0].count = 2;
    pack[0].damage = 0;
    pack[1].item = BG_ITEM_SEARED_MEAT;
    pack[1].count = 1;
    pack[1].damage = 0;
    pack[2].item = BG_AIR;
    pack[2].count = 0;
    pack[2].damage = 0;
    expect(bg_hunger_best_food(pack, 3) == BG_ITEM_SEARED_MEAT, "cooked food comes first");
    pack[1].count = 0;
    expect(bg_hunger_best_food(pack, 3) == BG_ITEM_MEAT, "raw meat is the next choice");
    pack[0].count = 0;
    expect(bg_hunger_best_food(pack, 3) == BG_AIR, "an empty pack offers nothing");
    expect(bg_hunger_best_food(NULL, 3) == BG_AIR, "a null pack is safe");

    bg_hunger_exhaust(NULL, 5.0f);
    expect(!bg_hunger_eat(NULL, BG_ITEM_MEAT), "null hunger is safe");
    expect(!bg_hunger_sprint_allowed(NULL), "null hunger cannot sprint");

    if (failures == 0) {
        printf("hunger: all checks passed\n");
        return 0;
    }
    printf("hunger: %d check(s) failed\n", failures);
    return 1;
}
