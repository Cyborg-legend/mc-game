#ifndef BLOCKFORGE_C_GAMEPAD_H
#define BLOCKFORGE_C_GAMEPAD_H

#include <stdbool.h>

/* A gamepad, decoded once per frame into the things the game can act on:
 * movement, look, the two triggers, the face and shoulder buttons, the d-pad
 * and a hotbar step. GLFW's own state struct is copied into BgPadRaw first, so
 * the whole mapping and the stick deadzone can be checked without a device,
 * a window or the GLFW headers. */

#define BG_PAD_BUTTON_COUNT 15
#define BG_PAD_AXIS_COUNT 6

/* Same order as GLFW's gamepad buttons and axes (A, B, X, Y, bumpers, Back,
 * Start, Guide, sticks, d-pad; left x/y, right x/y, left trigger, right
 * trigger), so copying the state across is a straight array copy. */
typedef enum {
    BG_PAD_A = 0,
    BG_PAD_B,
    BG_PAD_X,
    BG_PAD_Y,
    BG_PAD_LB,
    BG_PAD_RB,
    BG_PAD_BACK,
    BG_PAD_START,
    BG_PAD_GUIDE,
    BG_PAD_LSTICK,
    BG_PAD_RSTICK,
    BG_PAD_UP,
    BG_PAD_RIGHT,
    BG_PAD_DOWN,
    BG_PAD_LEFT
} BgPadButton;

typedef enum {
    BG_PAD_LX = 0,
    BG_PAD_LY,
    BG_PAD_RX,
    BG_PAD_RY,
    BG_PAD_LT,
    BG_PAD_RT
} BgPadAxis;

typedef struct BgPadRaw {
    bool present; /* false when no gamepad is connected */
    bool buttons[BG_PAD_BUTTON_COUNT];
    float axes[BG_PAD_AXIS_COUNT]; /* sticks -1..1, triggers 0..1 */
} BgPadRaw;

/* Sticks rest a little off centre; below this the stick reads as still, and the
 * rest of its travel is stretched back over 0..1 so small pushes still steer. */
#define BG_PAD_DEADZONE 0.18f
/* How far a trigger has to travel before it counts as a press. */
#define BG_PAD_TRIGGER 0.35f
/* How far a stick must lean to be treated as a menu direction. */
#define BG_PAD_NAV 0.45f
/* How far a stick must lean to be treated as a movement key (the engine walks
 * at one speed, so movement is digital). */
#define BG_PAD_MOVE 0.45f
/* Radians of turn per second at a fully pushed right stick. */
#define BG_PAD_LOOK_RATE 2.8f

typedef struct BgPadFrame {
    float move_x; /* -1 left .. +1 right */
    float move_y; /* -1 back .. +1 forward (stick pushed away from you) */
    float look_x; /* -1 left .. +1 right, already deadzoned */
    float look_y; /* -1 down .. +1 up */
    bool mine;    /* left trigger held */
    bool place;   /* right trigger held */
    bool jump;
    bool sprint;
    bool eat;
    bool inventory;
    bool drop;
    bool pause;
    bool debug;
    bool help; /* the Guide button opens the controls panel */
    bool nav_up;
    bool nav_down;
    bool nav_left;
    bool nav_right;
    int hotbar_step; /* -1 previous slot, +1 next slot, 0 neither */
} BgPadFrame;

/* Applies the deadzone and rescales what is left, clamped to -1..1. */
float bg_pad_axis(float value);

/* Decodes one frame into out. Returns false (and zeroes out, hotbar step 0)
 * when there is no gamepad, so an unplugged pad cannot leave a button stuck. */
bool bg_pad_decode(const BgPadRaw *raw, BgPadFrame *out);

#endif /* BLOCKFORGE_C_GAMEPAD_H */
