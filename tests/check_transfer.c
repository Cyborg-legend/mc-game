/* Headless check: chest and pack transfers. A whole-container move must use the
 * same rules as a single shift-click (stack onto equal items, one item per slot
 * for tools, never merge a worn tool with a fresh one), must never duplicate or
 * lose an item, and must report honestly when the destination fills up. */
#include "bg.h"

#include <stdio.h>
#include <string.h>

static int checks = 0;
static int failures = 0;

static void expect(int ok, const char *what) {
    ++checks;
    if (!ok) {
        ++failures;
        printf("FAIL: %s\n", what);
    }
}

static void fill(BgStack *table, int count, uint16_t item, int each) {
    memset(table, 0, sizeof(BgStack) * (size_t)count);
    for (int i = 0; i < count; ++i) {
        table[i].item = item;
        table[i].count = (uint8_t)each;
    }
}

static int total_items(const BgStack *table, int count) {
    int total = 0;
    for (int i = 0; i < count; ++i) {
        total += table[i].item == BG_AIR ? 0 : table[i].count;
    }
    return total;
}

int main(void) {
    BgStack pack[INVENTORY_SLOTS];
    BgStack chest[CHEST_SLOTS];

    /* --- one stack into empty slots splits across them --- */
    memset(pack, 0, sizeof(pack));
    BgStack source = { BG_STONE, 100, 0 };
    const int moved = inventory_give_stack(pack, INVENTORY_SLOTS, &source);
    expect(moved == 100, "a hundred stone moves");
    expect(source.count == 0 && source.item == BG_AIR, "the source empties and clears");
    expect(pack[0].item == BG_STONE && pack[0].count == MAX_STACK, "the first slot fills");
    expect(pack[1].item == BG_STONE && pack[1].count == 100 - MAX_STACK,
           "the rest goes into the next slot");
    expect(pack[2].count == 0, "and no further slot is touched");

    /* --- matching stacks are topped up before an empty slot is used --- */
    memset(pack, 0, sizeof(pack));
    pack[0].item = BG_STONE;
    pack[0].count = (uint8_t)(MAX_STACK - 10);
    source.item = BG_STONE;
    source.count = 25;
    source.damage = 0;
    expect(inventory_give_stack(pack, INVENTORY_SLOTS, &source) == 25, "twenty-five stone move");
    expect(pack[0].count == MAX_STACK, "the partial stack is topped up first");
    expect(pack[1].count == 15, "the remainder opens a new stack");
    expect(source.item == BG_AIR, "the source is emptied");

    /* --- different items never merge --- */
    memset(pack, 0, sizeof(pack));
    pack[0].item = BG_DIRT;
    pack[0].count = 32;
    source.item = BG_STONE;
    source.count = 8;
    expect(inventory_give_stack(pack, INVENTORY_SLOTS, &source) == 8, "stone moves");
    expect(pack[0].item == BG_DIRT && pack[0].count == 32, "the dirt stack is untouched");
    expect(pack[1].item == BG_STONE && pack[1].count == 8, "the stone takes its own slot");

    /* --- tools are one per slot, and wear keeps them apart --- */
    memset(pack, 0, sizeof(pack));
    pack[0].item = BG_ITEM_WOOD_PICK;
    pack[0].count = 1;
    pack[0].damage = 12;
    source.item = BG_ITEM_WOOD_PICK;
    source.count = 1;
    source.damage = 0;
    expect(item_max_stack(BG_ITEM_WOOD_PICK) == 1, "a pick stacks one deep");
    expect(inventory_give_stack(pack, INVENTORY_SLOTS, &source) == 1, "the fresh pick moves");
    expect(pack[0].damage == 12 && pack[0].count == 1, "the worn pick is not merged over");
    expect(pack[1].damage == 0 && pack[1].count == 1, "the fresh pick keeps its own slot");

    memset(pack, 0, sizeof(pack));
    pack[0].item = BG_ITEM_WOOD_PICK;
    pack[0].count = 1;
    source.item = BG_ITEM_WOOD_PICK;
    source.count = 1;
    expect(inventory_give_stack(pack, INVENTORY_SLOTS, &source) == 1, "an equal pick moves");
    expect(pack[1].count == 1, "onto its own slot, never onto the first");

    /* --- a full destination leaves the source alone --- */
    fill(pack, 2, BG_DIRT, 1);
    source.item = BG_STONE;
    source.count = 9;
    expect(inventory_give_stack(pack, 2, &source) == 0, "a full destination takes nothing");
    expect(source.count == 9 && source.item == BG_STONE, "the source keeps its stack");
    expect(total_items(pack, 2) == 2, "the destination is unchanged");

    /* --- nothing in, nothing out --- */
    BgStack empty = { BG_AIR, 0, 0 };
    expect(inventory_give_stack(pack, 2, &empty) == 0, "an empty source moves nothing");
    expect(inventory_give_stack(NULL, 2, &source) == 0, "no destination, no move");
    expect(inventory_give_stack(pack, 0, &source) == 0, "no slots, no move");
    expect(inventory_give_stack(pack, 2, NULL) == 0, "no source, no move");

    /* --- a whole chest into an empty pack --- */
    memset(chest, 0, sizeof(chest));
    chest[0].item = BG_STONE;
    chest[0].count = 40;
    chest[1].item = BG_WOOD;
    chest[1].count = 7;
    chest[2].item = BG_ITEM_WOOD_PICK;
    chest[2].count = 1;
    chest[2].damage = 3;
    memset(pack, 0, sizeof(pack));
    BgTransferReport report = inventory_transfer_all(chest, CHEST_SLOTS, pack, INVENTORY_SLOTS);
    expect(report.items_moved == 48, "every item in the chest moves");
    expect(report.stacks_moved == 3, "all three stacks leave the chest");
    expect(report.stacks_left == 0, "nothing is left behind");
    expect(total_items(chest, CHEST_SLOTS) == 0, "the chest is empty");
    expect(total_items(pack, INVENTORY_SLOTS) == 48, "and the pack holds exactly what it had");
    expect(pack[2].damage == 3, "wear travels with the tool");

    /* --- a destination that fills up reports what is left --- */
    memset(chest, 0, sizeof(chest));
    chest[0].item = BG_STONE;
    chest[0].count = 40;
    chest[1].item = BG_STONE;
    chest[1].count = 40;
    memset(pack, 0, sizeof(pack));
    pack[0].item = BG_DIRT;
    pack[0].count = MAX_STACK;
    report = inventory_transfer_all(chest, CHEST_SLOTS, pack, 1);
    expect(report.items_moved == 0, "a one-slot destination that is full takes nothing");
    expect(report.stacks_moved == 0, "so no stack leaves");
    expect(report.stacks_left == 2, "both stacks are reported as left");
    expect(total_items(chest, CHEST_SLOTS) == 80, "the chest keeps all eighty");

    /* --- a partly fitting move keeps the remainder --- */
    memset(chest, 0, sizeof(chest));
    chest[0].item = BG_STONE;
    chest[0].count = 40;
    chest[1].item = BG_STONE;
    chest[1].count = 40;
    memset(pack, 0, sizeof(pack));
    pack[0].item = BG_STONE;
    pack[0].count = 50; /* fourteen stone fit in this slot */
    report = inventory_transfer_all(chest, CHEST_SLOTS, pack, 1);
    expect(report.items_moved == 14, "the free space is filled");
    expect(report.stacks_left == 2, "both chest stacks still hold something");
    expect(total_items(chest, CHEST_SLOTS) == 80 - 14, "the chest keeps the rest");
    expect(total_items(pack, 1) == 64, "the destination slot is exactly full");

    /* --- packing everything into a chest works the same way --- */
    memset(pack, 0, sizeof(pack));
    pack[0].item = BG_STONE;
    pack[0].count = 30;
    pack[1].item = BG_STONE;
    pack[1].count = 30;
    memset(chest, 0, sizeof(chest));
    report = inventory_transfer_all(pack, INVENTORY_SLOTS, chest, CHEST_SLOTS);
    expect(report.items_moved == 60, "sixty stone move into the chest");
    expect(total_items(chest, CHEST_SLOTS) == 60, "the chest holds them");
    expect(total_items(pack, INVENTORY_SLOTS) == 0, "the pack is empty");
    expect(chest[0].count == 60 && chest[1].count == 0, "equal stacks merge into one");

    /* --- both ends of a move keep every item, whatever the room --- */
    int conserved = 1;
    for (int room = 0; room <= 3; ++room) {
        memset(chest, 0, sizeof(chest));
        chest[0].item = BG_STONE;
        chest[0].count = 50;
        chest[1].item = BG_DIRT;
        chest[1].count = 50;
        chest[2].item = BG_WOOD;
        chest[2].count = 50;
        memset(pack, 0, sizeof(pack));
        for (int i = 0; i < room; ++i) {
            pack[i].item = BG_DIRT;
            pack[i].count = 20;
        }
        const int before = total_items(chest, CHEST_SLOTS) + total_items(pack, INVENTORY_SLOTS);
        report = inventory_transfer_all(chest, CHEST_SLOTS, pack, INVENTORY_SLOTS);
        const int after = total_items(chest, CHEST_SLOTS) + total_items(pack, INVENTORY_SLOTS);
        if (before != after) {
            conserved = 0;
        }
        if (report.items_moved + total_items(chest, CHEST_SLOTS) != 150) {
            conserved = 0;
        }
    }
    expect(conserved, "no item is created or lost, whatever room is left");

    /* --- nonsense arguments --- */
    report = inventory_transfer_all(NULL, CHEST_SLOTS, pack, INVENTORY_SLOTS);
    expect(report.items_moved == 0 && report.stacks_moved == 0 && report.stacks_left == 0,
           "no source, no report");
    report = inventory_transfer_all(chest, 0, pack, INVENTORY_SLOTS);
    expect(report.items_moved == 0 && report.stacks_left == 0, "no source slots, no report");
    report = inventory_transfer_all(chest, CHEST_SLOTS, NULL, INVENTORY_SLOTS);
    expect(report.items_moved == 0, "no destination, no report");
    report = inventory_transfer_all(chest, CHEST_SLOTS, pack, 0);
    expect(report.items_moved == 0, "no destination slots, no report");

    printf("%d checks, %d failures\n", checks, failures);
    return failures == 0 ? 0 : 1;
}
