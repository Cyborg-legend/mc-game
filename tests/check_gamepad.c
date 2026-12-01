/* Headless check: the gamepad mapping. A resting stick must read as still, a
 * fully pushed one as full, a trigger only counts past its travel, every button
 * lands on its own action, and an unplugged pad must leave nothing held. */
#include "gamepad.h"

#include <math.h>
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

static int nearly(float a, float b) {
    return fabsf(a - b) < 0.0005f;
}

static BgPadFrame decode(const BgPadRaw *raw) {
    BgPadFrame frame;
    bg_pad_decode(raw, &frame);
    return frame;
}

int main(void) {
    /* --- stick deadzone --- */
    expect(nearly(bg_pad_axis(0.0f), 0.0f), "a centred stick is still");
    expect(nearly(bg_pad_axis(BG_PAD_DEADZONE * 0.5f), 0.0f),
           "a small wobble is still off");
    expect(nearly(bg_pad_axis(BG_PAD_DEADZONE), 0.0f), "the edge of the deadzone is still");
    expect(bg_pad_axis(BG_PAD_DEADZONE + 0.01f) > 0.0f, "just past the deadzone starts to steer");
    expect(bg_pad_axis(BG_PAD_DEADZONE + 0.01f) < 0.05f,
           "the first movement past the deadzone is gentle");
    expect(nearly(bg_pad_axis(1.0f), 1.0f), "a full push reads full");
    expect(nearly(bg_pad_axis(-1.0f), -1.0f), "a full pull reads full the other way");
    expect(nearly(bg_pad_axis(-(BG_PAD_DEADZONE + 0.01f)), -bg_pad_axis(BG_PAD_DEADZONE + 0.01f)),
           "the deadzone is symmetric");
    expect(nearly(bg_pad_axis(2.5f), 1.0f), "an over-travelled axis is clamped");
    expect(nearly(bg_pad_axis(-9.0f), -1.0f), "an over-travelled axis is clamped the other way");
    expect(bg_pad_axis(0.6f) > bg_pad_axis(0.4f), "the stick answers continuously");
    expect(nearly(bg_pad_axis(NAN), -1.0f), "a nonsense axis value is treated as down");

    /* --- no pad: nothing is held --- */
    BgPadRaw raw;
    memset(&raw, 0, sizeof(raw));
    BgPadFrame off = decode(&raw);
    expect(nearly(off.move_x, 0.0f) && nearly(off.look_y, 0.0f), "no pad means no movement");
    expect(!off.jump && !off.mine && !off.place && !off.pause && !off.nav_up,
           "no pad means no buttons");
    expect(off.hotbar_step == 0, "no pad means no hotbar step");
    expect(!bg_pad_decode(NULL, &off), "no state decodes to nothing");

    raw.present = false;
    raw.buttons[BG_PAD_A] = true;
    raw.axes[BG_PAD_LX] = 1.0f;
    off = decode(&raw);
    expect(!off.jump && nearly(off.move_x, 0.0f), "a missing pad ignores the leftover state");
    expect(!bg_pad_decode(&raw, NULL), "nowhere to write decodes to nothing");

    /* --- movement and look, remembering GLFW's downward Y --- */
    memset(&raw, 0, sizeof(raw));
    raw.present = true;
    raw.axes[BG_PAD_LX] = 1.0f;
    BgPadFrame frame = decode(&raw);
    expect(nearly(frame.move_x, 1.0f), "the left stick right moves right");
    expect(nearly(frame.move_y, 0.0f), "no forward movement on a sideways push");

    raw.axes[BG_PAD_LX] = 0.0f;
    raw.axes[BG_PAD_LY] = -1.0f; /* stick pushed away from you */
    frame = decode(&raw);
    expect(nearly(frame.move_y, 1.0f), "pushing the stick forward walks forward");
    raw.axes[BG_PAD_LY] = 1.0f;
    expect(nearly(decode(&raw).move_y, -1.0f), "pulling the stick back walks back");

    raw.axes[BG_PAD_LY] = 0.0f;
    raw.axes[BG_PAD_RX] = 1.0f;
    raw.axes[BG_PAD_RY] = -1.0f;
    frame = decode(&raw);
    expect(nearly(frame.look_x, 1.0f), "the right stick turns right");
    expect(nearly(frame.look_y, 1.0f), "pushing the right stick up looks up");

    /* --- triggers --- */
    memset(&raw, 0, sizeof(raw));
    raw.present = true;
    raw.axes[BG_PAD_LT] = BG_PAD_TRIGGER * 0.5f;
    raw.axes[BG_PAD_RT] = BG_PAD_TRIGGER;
    frame = decode(&raw);
    expect(!frame.mine, "a half-pulled trigger does not mine");
    expect(!frame.place, "a trigger at exactly its threshold does not place");
    raw.axes[BG_PAD_LT] = BG_PAD_TRIGGER + 0.01f;
    raw.axes[BG_PAD_RT] = 1.0f;
    frame = decode(&raw);
    expect(frame.mine, "a squeezed trigger mines");
    expect(frame.place, "a squeezed trigger places");
    raw.axes[BG_PAD_LT] = 0.0f;
    raw.axes[BG_PAD_RT] = 0.0f;
    frame = decode(&raw);
    expect(!frame.mine && !frame.place, "released triggers do nothing");

    /* --- every button lands on its own action --- */
    struct {
        int button;
        const char *name;
    } buttons[] = {
        { BG_PAD_A, "jump" },   { BG_PAD_B, "sprint" },   { BG_PAD_X, "eat" },
        { BG_PAD_Y, "inventory" }, { BG_PAD_LB, "drop" }, { BG_PAD_START, "pause" },
        { BG_PAD_BACK, "debug" }, { BG_PAD_GUIDE, "help" }, { BG_PAD_LSTICK, "help" },
        { BG_PAD_RSTICK, "help" },
    };
    for (size_t i = 0; i < sizeof(buttons) / sizeof(buttons[0]); ++i) {
        memset(&raw, 0, sizeof(raw));
        raw.present = true;
        raw.buttons[buttons[i].button] = true;
        BgPadFrame one = decode(&raw);
        const bool *flags[] = { &one.jump, &one.sprint, &one.eat, &one.inventory,
                                &one.drop, &one.pause, &one.debug, &one.help };
        int raised = 0;
        for (size_t f = 0; f < sizeof(flags) / sizeof(flags[0]); ++f) {
            if (*flags[f]) {
                raised++;
            }
        }
        expect(raised == 1, buttons[i].name);
    }

    /* --- d-pad: hotbar step and menu direction --- */
    memset(&raw, 0, sizeof(raw));
    raw.present = true;
    raw.buttons[BG_PAD_LEFT] = true;
    frame = decode(&raw);
    expect(frame.hotbar_step == -1, "d-pad left steps to the previous slot");
    expect(frame.nav_left, "d-pad left also moves a menu cursor left");
    raw.buttons[BG_PAD_LEFT] = false;
    raw.buttons[BG_PAD_RIGHT] = true;
    frame = decode(&raw);
    expect(frame.hotbar_step == 1, "d-pad right steps to the next slot");
    expect(frame.nav_right, "d-pad right also moves a menu cursor right");
    raw.buttons[BG_PAD_LEFT] = true;
    expect(decode(&raw).hotbar_step == -1, "both directions resolve to one step");
    expect(!decode(&raw).nav_down, "left and right do not move up or down");

    memset(&raw, 0, sizeof(raw));
    raw.present = true;
    raw.buttons[BG_PAD_UP] = true;
    frame = decode(&raw);
    expect(frame.nav_up && !frame.nav_down, "d-pad up moves up");
    raw.buttons[BG_PAD_UP] = false;
    raw.buttons[BG_PAD_DOWN] = true;
    frame = decode(&raw);
    expect(frame.nav_down && !frame.nav_up, "d-pad down moves down");

    /* --- the stick steers menus too, but only past the nav threshold --- */
    memset(&raw, 0, sizeof(raw));
    raw.present = true;
    raw.axes[BG_PAD_LY] = -1.0f;
    frame = decode(&raw);
    expect(frame.nav_up, "a stick pushed forward moves up a menu");
    expect(frame.nav_down == false, "and not down at the same time");
    raw.axes[BG_PAD_LY] = -BG_PAD_NAV * 0.5f;
    frame = decode(&raw);
    expect(!frame.nav_up && !frame.nav_down, "a resting stick moves no menu");

    /* --- the d-pad wins over the stick, so the two cannot fight --- */
    memset(&raw, 0, sizeof(raw));
    raw.present = true;
    raw.buttons[BG_PAD_DOWN] = true;
    raw.axes[BG_PAD_LY] = -1.0f;
    frame = decode(&raw);
    expect(frame.nav_down && !frame.nav_up, "the d-pad is trusted over the stick");

    printf("%d checks, %d failures\n", checks, failures);
    return failures == 0 ? 0 : 1;
}
