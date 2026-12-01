/* The cooked-food loop end to end: a brazier is built in the field, it is what
 * turns meat into seared meat, and the cooked meal is genuinely better. All of
 * it is plain inventory arithmetic, so it runs without a world or a window. */

#include "bg.h"

#include <stdio.h>

static int failures = 0;

static void expect(int condition, const char *what) {
    if (!condition) {
        printf("FAIL %s\n", what);
        failures += 1;
    }
}

static const BgRecipe *recipe_for(uint16_t output) {
    for (int i = 0; i < recipe_count(); ++i) {
        const BgRecipe *recipe = recipe_at(i);
        if (recipe && recipe->output.item == output) {
            return recipe;
        }
    }
    return NULL;
}

int main(void) {
    BgStack pack[INVENTORY_SLOTS];

    const BgRecipe *brazier = recipe_for(BG_BRAZIER);
    expect(brazier != NULL, "a brazier has a recipe");
    expect(brazier && !brazier->needs_table && !brazier->needs_heat,
           "a brazier is built in the field");
    expect(brazier && brazier->output.count == 1, "one brazier per craft");

    const BgRecipe *cook = recipe_for(BG_ITEM_SEARED_MEAT);
    expect(cook != NULL, "seared meat has a recipe");
    expect(cook && cook->needs_heat, "cooking needs a heat source");
    expect(cook && !cook->needs_table, "cooking needs no crafting table");
    expect(cook && cook->input_count == 1 && cook->inputs[0].item == BG_ITEM_MEAT &&
               cook->inputs[0].count == 1,
           "cooking takes one raw meat");

    /* --- no fire, no cooking --- */
    inventory_clear(pack);
    inventory_add(pack, BG_ITEM_MEAT, 3);
    expect(!recipe_can_craft(pack, cook, true, false), "no fire means no cooking");
    expect(!recipe_craft(pack, cook, true, false), "the raw meat stays raw");
    expect(inventory_count(pack, BG_ITEM_MEAT) == 3, "a refused cook consumes nothing");
    expect(inventory_count(pack, BG_ITEM_SEARED_MEAT) == 0, "a refused cook makes nothing");

    /* --- a fire cooks one meat at a time --- */
    expect(recipe_craft(pack, cook, false, true), "a fire cooks the meat");
    expect(inventory_count(pack, BG_ITEM_MEAT) == 2, "one raw meat was spent");
    expect(inventory_count(pack, BG_ITEM_SEARED_MEAT) == 1, "one seared meat was made");
    while (recipe_craft(pack, cook, false, true)) {
    }
    expect(inventory_count(pack, BG_ITEM_MEAT) == 0, "cooking keeps going until the meat runs out");
    expect(inventory_count(pack, BG_ITEM_SEARED_MEAT) == 3, "every meat became a meal");
    expect(!recipe_craft(pack, cook, false, true), "an empty pack cannot cook");

    /* --- the brazier's own ingredients are spent whole --- */
    inventory_clear(pack);
    inventory_add(pack, BG_PLANKS, 2);
    inventory_add(pack, BG_ITEM_STICK, 2);
    inventory_add(pack, BG_ITEM_EMBER_SHARD, 1);
    expect(recipe_can_craft(pack, brazier, false, false), "the field recipe is affordable");
    expect(recipe_craft(pack, brazier, false, false), "the brazier is crafted");
    expect(inventory_count(pack, BG_BRAZIER) == 1, "the brazier lands in the pack");
    expect(inventory_count(pack, BG_PLANKS) == 0 && inventory_count(pack, BG_ITEM_STICK) == 0 &&
               inventory_count(pack, BG_ITEM_EMBER_SHARD) == 0,
           "the brazier's ingredients are consumed");
    expect(!recipe_craft(pack, brazier, false, false), "a second brazier needs more materials");

    /* --- table recipes still want their table --- */
    const BgRecipe *wood_pick = recipe_for(BG_ITEM_WOOD_PICK);
    expect(wood_pick != NULL && wood_pick->needs_table, "the wood pick wants a table");
    inventory_clear(pack);
    inventory_add(pack, BG_PLANKS, 3);
    inventory_add(pack, BG_ITEM_STICK, 2);
    expect(!recipe_can_craft(pack, wood_pick, false, true), "no table, no pick");
    expect(recipe_can_craft(pack, wood_pick, true, false), "a table is enough");

    /* --- and the cooked meal is better than the raw one --- */
    float raw_food = 0.0f, raw_buffer = 0.0f;
    float cooked_food = 0.0f, cooked_buffer = 0.0f;
    expect(bg_hunger_food(BG_ITEM_MEAT, &raw_food, &raw_buffer), "meat is food");
    expect(bg_hunger_food(BG_ITEM_SEARED_MEAT, &cooked_food, &cooked_buffer),
           "seared meat is food");
    expect(cooked_food > raw_food, "seared meat fills more of the bar");
    expect(cooked_food + cooked_buffer > raw_food + raw_buffer,
           "seared meat is worth more overall");
    expect(!bg_hunger_food(BG_BRAZIER, NULL, NULL), "a brazier is not a meal");

    BgHunger raw_meal;
    BgHunger cooked_meal;
    bg_hunger_init(&raw_meal);
    bg_hunger_init(&cooked_meal);
    raw_meal.level = 4.0f;
    cooked_meal.level = 4.0f;
    raw_meal.saturation = 0.0f;
    cooked_meal.saturation = 0.0f;
    expect(bg_hunger_eat(&raw_meal, BG_ITEM_MEAT), "raw meat can be eaten");
    expect(bg_hunger_eat(&cooked_meal, BG_ITEM_SEARED_MEAT), "seared meat can be eaten");
    expect(cooked_meal.level > raw_meal.level, "the cooked meal fills the bar further");

    /* --- the eat key spends the best meal in the pack first --- */
    BgStack mixed[INVENTORY_SLOTS];
    inventory_clear(mixed);
    inventory_add(mixed, BG_ITEM_MEAT, 4);
    inventory_add(mixed, BG_ITEM_SEARED_MEAT, 1);
    expect(bg_hunger_best_food(mixed, INVENTORY_SLOTS) == BG_ITEM_SEARED_MEAT,
           "the pack offers the cooked meal first");
    inventory_remove(mixed, BG_ITEM_SEARED_MEAT, 1);
    expect(bg_hunger_best_food(mixed, INVENTORY_SLOTS) == BG_ITEM_MEAT,
           "raw meat is next once the meal is gone");
    inventory_clear(mixed);
    expect(bg_hunger_best_food(mixed, INVENTORY_SLOTS) == BG_AIR,
           "an empty pack has nothing to eat");
    expect(bg_hunger_best_food(NULL, INVENTORY_SLOTS) == BG_AIR, "a null pack is safe");

    /* --- a full pack cannot eat the ingredients for nothing --- */
    BgStack full[INVENTORY_SLOTS];
    for (int i = 0; i < INVENTORY_SLOTS; ++i) {
        full[i].item = BG_STONE;
        full[i].count = MAX_STACK;
        full[i].damage = 0;
    }
    /* Two planks come out of a full stack that keeps its slot, so four sticks
     * have nowhere to land. The pack must keep the planks instead of
     * swallowing them. */
    full[0].item = BG_PLANKS;
    const BgRecipe *sticks = recipe_for(BG_ITEM_STICK);
    expect(sticks != NULL, "sticks have a recipe");
    expect(recipe_can_craft(full, sticks, false, false), "the ingredients are all there");
    expect(!recipe_craft(full, sticks, false, false), "a full pack refuses the craft");
    expect(inventory_count(full, BG_PLANKS) == MAX_STACK, "the refused craft eats no planks");
    expect(inventory_count(full, BG_ITEM_STICK) == 0, "the refused craft makes no sticks");

    /* A slot freed by hand makes the same craft possible. */
    full[INVENTORY_SLOTS - 1].item = BG_AIR;
    full[INVENTORY_SLOTS - 1].count = 0;
    expect(recipe_craft(full, sticks, false, false), "room for the output allows the craft");
    expect(inventory_count(full, BG_PLANKS) == MAX_STACK - 2, "the planks are spent");
    expect(inventory_count(full, BG_ITEM_STICK) == 4, "the sticks land in the free slot");

    /* Ingredients that empty their own slot still work in a full pack. */
    for (int i = 0; i < INVENTORY_SLOTS; ++i) {
        full[i].item = BG_STONE;
        full[i].count = MAX_STACK;
        full[i].damage = 0;
    }
    full[0].item = BG_ITEM_MEAT;
    full[0].count = 1;
    expect(recipe_craft(full, cook, false, true), "the freed slot takes the meal");
    expect(inventory_count(full, BG_ITEM_MEAT) == 0, "the meat was spent on the meal");
    expect(inventory_count(full, BG_ITEM_SEARED_MEAT) == 1, "the meal is in the pack");

    /* A failed craft with several inputs spends none of them. */
    for (int i = 0; i < INVENTORY_SLOTS; ++i) {
        full[i].item = BG_STONE;
        full[i].count = MAX_STACK;
        full[i].damage = 0;
    }
    full[0].item = BG_PLANKS;
    full[1].item = BG_ITEM_STICK;
    full[2].item = BG_ITEM_EMBER_SHARD;
    expect(!recipe_craft(full, brazier, false, false), "no room for the brazier");
    expect(inventory_count(full, BG_PLANKS) == MAX_STACK &&
               inventory_count(full, BG_ITEM_STICK) == MAX_STACK &&
               inventory_count(full, BG_ITEM_EMBER_SHARD) == MAX_STACK,
           "a refused brazier spends no ingredient");

    /* Bulk crafting: one request spends every set of ingredients the pack can
     * pay for, and stops on the same rules a single craft uses. */
    const BgRecipe *plank_recipe = recipe_for(BG_PLANKS);
    expect(plank_recipe != NULL, "planks have a recipe");
    BgStack bulk[INVENTORY_SLOTS];
    inventory_clear(bulk);
    inventory_add(bulk, BG_WOOD, 5);
    expect(recipe_craft_repeat(bulk, plank_recipe, false, false, BG_CRAFT_MAX_BATCHES) == 5,
           "bulk crafting spends every set of ingredients");
    expect(inventory_count(bulk, BG_WOOD) == 0, "the wood is gone");
    expect(inventory_count(bulk, BG_PLANKS) == 20, "and all four planks a wood arrived");

    inventory_clear(bulk);
    inventory_add(bulk, BG_WOOD, 5);
    expect(recipe_craft_repeat(bulk, plank_recipe, false, false, 2) == 2,
           "the batch count caps the craft");
    expect(inventory_count(bulk, BG_WOOD) == 3, "only the capped ingredients are spent");
    expect(inventory_count(bulk, BG_PLANKS) == 8, "and only the capped output arrives");

    inventory_clear(bulk);
    inventory_add(bulk, BG_WOOD, 5);
    expect(recipe_craft_repeat(bulk, plank_recipe, false, false, 0) == 0,
           "a batch count of zero crafts nothing");
    expect(recipe_craft_repeat(bulk, plank_recipe, false, false, -3) == 0,
           "a negative batch count crafts nothing");
    expect(inventory_count(bulk, BG_WOOD) == 5, "and neither spends a thing");

    inventory_clear(bulk);
    expect(recipe_craft_repeat(bulk, plank_recipe, false, false, BG_CRAFT_MAX_BATCHES) == 0,
           "an empty pack makes no batch");
    expect(recipe_craft_repeat(bulk, NULL, false, false, BG_CRAFT_MAX_BATCHES) == 0,
           "no recipe makes no batch");
    expect(recipe_craft_repeat(NULL, plank_recipe, false, false, BG_CRAFT_MAX_BATCHES) == 0,
           "no pack makes no batch");

    /* A recipe that needs a table is refused in bulk away from one, and the
     * ingredients stay in the pack. */
    const BgRecipe *pick_recipe = recipe_for(BG_ITEM_WOOD_PICK);
    expect(pick_recipe != NULL && pick_recipe->needs_table, "the wood pick needs a table");
    inventory_clear(bulk);
    inventory_add(bulk, BG_PLANKS, 30);
    inventory_add(bulk, BG_ITEM_STICK, 20);
    expect(recipe_craft_repeat(bulk, pick_recipe, false, false, BG_CRAFT_MAX_BATCHES) == 0,
           "bulk crafting away from a table is refused");
    expect(inventory_count(bulk, BG_PLANKS) == 30 &&
               inventory_count(bulk, BG_ITEM_STICK) == 20,
           "and spends nothing");
    expect(recipe_craft_repeat(bulk, pick_recipe, true, false, BG_CRAFT_MAX_BATCHES) == 10,
           "at a table the same pack makes as many as it can");
    expect(inventory_count(bulk, BG_ITEM_WOOD_PICK) == 10, "ten picks came out");
    expect(inventory_count(bulk, BG_PLANKS) == 0, "the planks are spent");
    expect(inventory_count(bulk, BG_ITEM_STICK) == 0, "and so are the sticks");

    /* A full pack stops the bulk craft where a single craft would fail, and
     * keeps whatever ingredients were left for it. */
    inventory_clear(bulk);
    inventory_add(bulk, BG_WOOD, 20);
    for (int i = 2; i < INVENTORY_SLOTS; ++i) {
        bulk[i].item = BG_STONE;
        bulk[i].count = MAX_STACK;
        bulk[i].damage = 0;
    }
    const int filled = recipe_craft_repeat(bulk, plank_recipe, false, false, BG_CRAFT_MAX_BATCHES);
    expect(filled == MAX_STACK / 4, "a full pack stops once the output stack is full");
    expect(inventory_count(bulk, BG_PLANKS) == MAX_STACK, "the pack holds one full stack of planks");
    expect(inventory_count(bulk, BG_WOOD) == 20 - filled, "the wood left over stays in the pack");
    expect(inventory_count(bulk, BG_STONE) == (INVENTORY_SLOTS - 2) * MAX_STACK,
           "nothing else in the pack was touched");

    if (failures == 0) {
        printf("recipes: all checks passed\n");
        return 0;
    }
    printf("recipes: %d check(s) failed\n", failures);
    return 1;
}
