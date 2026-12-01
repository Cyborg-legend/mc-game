#include "gamepad.h"

#include <math.h>
#include <string.h>

/* The one place a pad input is tied to an action or a fixed control. The
 * decoder reads these tables and the controls panel names its buttons from
 * them, so adding a button or moving one cannot leave the panel lying. */
static const BgPadInput kActionInputs[BG_ACTION_COUNT] = {
    BG_PAD_IN_LSTICK, /* forward, walked with the left stick */
    BG_PAD_IN_LSTICK, /* back */
    BG_PAD_IN_LSTICK, /* left */
    BG_PAD_IN_LSTICK, /* right */
    BG_PAD_IN_A,
    BG_PAD_IN_B,
    BG_PAD_IN_Y,
    BG_PAD_IN_LB,
    BG_PAD_IN_X
};

static const BgPadInput kControlInputs[BG_PAD_CTRL_COUNT] = {
    BG_PAD_IN_LT,              /* mine */
    BG_PAD_IN_RT,              /* place */
    BG_PAD_IN_DPAD,            /* hotbar */
    BG_PAD_IN_NONE,            /* sort, keyboard only */
    BG_PAD_IN_NONE,            /* screenshot, keyboard only */
    BG_PAD_IN_BACK,            /* debug overlay */
    BG_PAD_IN_GUIDE_OR_STICK,  /* controls panel */
    BG_PAD_IN_START            /* pause */
};

static const char *const kInputNames[BG_PAD_IN_COUNT] = {
    "A", "B", "X", "Y", "LB", "LT", "RT", "START", "BACK", "L STICK",
    "D-PAD", "GUIDE/L3"
};

BgPadInput bg_pad_action_input(int action) {
    if (action < 0 || action >= BG_ACTION_COUNT) {
        return BG_PAD_IN_NONE;
    }
    return kActionInputs[action];
}

BgPadInput bg_pad_control_input(int control) {
    if (control < 0 || control >= BG_PAD_CTRL_COUNT) {
        return BG_PAD_IN_NONE;
    }
    return kControlInputs[control];
}

const char *bg_pad_input_name(BgPadInput input) {
    if (input < 0 || input >= BG_PAD_IN_COUNT) {
        return "";
    }
    return kInputNames[input];
}

bool bg_pad_input_down(const BgPadRaw *raw, BgPadInput input) {
    if (!raw || !raw->present) {
        return false;
    }
    switch (input) {
    case BG_PAD_IN_A:
        return raw->buttons[BG_PAD_A];
    case BG_PAD_IN_B:
        return raw->buttons[BG_PAD_B];
    case BG_PAD_IN_X:
        return raw->buttons[BG_PAD_X];
    case BG_PAD_IN_Y:
        return raw->buttons[BG_PAD_Y];
    case BG_PAD_IN_LB:
        return raw->buttons[BG_PAD_LB];
    case BG_PAD_IN_LT:
        return raw->axes[BG_PAD_LT] > BG_PAD_TRIGGER;
    case BG_PAD_IN_RT:
        return raw->axes[BG_PAD_RT] > BG_PAD_TRIGGER;
    case BG_PAD_IN_START:
        return raw->buttons[BG_PAD_START];
    case BG_PAD_IN_BACK:
        return raw->buttons[BG_PAD_BACK];
    case BG_PAD_IN_LSTICK:
        /* Travel is movement, not a press; only the click counts here. */
        return raw->buttons[BG_PAD_LSTICK];
    case BG_PAD_IN_DPAD:
        return raw->buttons[BG_PAD_LEFT] || raw->buttons[BG_PAD_RIGHT];
    case BG_PAD_IN_GUIDE_OR_STICK:
        /* Steam and some overlays swallow Guide, so a stick click works too. */
        return raw->buttons[BG_PAD_GUIDE] || raw->buttons[BG_PAD_LSTICK] ||
               raw->buttons[BG_PAD_RSTICK];
    default:
        return false;
    }
}

float bg_pad_axis(float value) {
    /* Written this way so a NaN counts as "fully down" rather than slipping
     * through both comparisons. */
    if (!(value > -1.0f)) {
        value = -1.0f;
    }
    if (value > 1.0f) {
        value = 1.0f;
    }
    const float magnitude = fabsf(value);
    if (magnitude <= BG_PAD_DEADZONE) {
        return 0.0f;
    }
    const float scaled = (magnitude - BG_PAD_DEADZONE) / (1.0f - BG_PAD_DEADZONE);
    return value < 0.0f ? -scaled : scaled;
}

bool bg_pad_decode(const BgPadRaw *raw, BgPadFrame *out) {
    if (!out) {
        return false;
    }
    memset(out, 0, sizeof(*out));
    out->hotbar_step = 0;
    if (!raw || !raw->present) {
        return false;
    }

    /* GLFW's Y axes point down, so they are flipped here: pushing the left
     * stick away walks forward and pushing the right stick up looks up. */
    out->move_x = bg_pad_axis(raw->axes[BG_PAD_LX]);
    out->move_y = -bg_pad_axis(raw->axes[BG_PAD_LY]);
    out->look_x = bg_pad_axis(raw->axes[BG_PAD_RX]);
    out->look_y = -bg_pad_axis(raw->axes[BG_PAD_RY]);

    /* Every button comes through the shared tables, so the panel cannot
     * describe a mapping the decoder does not use. */
    out->mine = bg_pad_input_down(raw, bg_pad_control_input(BG_PAD_CTRL_MINE));
    out->place = bg_pad_input_down(raw, bg_pad_control_input(BG_PAD_CTRL_PLACE));
    out->pause = bg_pad_input_down(raw, bg_pad_control_input(BG_PAD_CTRL_PAUSE));
    out->debug = bg_pad_input_down(raw, bg_pad_control_input(BG_PAD_CTRL_DEBUG));
    /* Guide is swallowed by Steam and some system overlays before the game sees
     * it, so either stick click opens the controls panel as well. */
    out->help = bg_pad_input_down(raw, bg_pad_control_input(BG_PAD_CTRL_CONTROLS));

    out->jump = bg_pad_input_down(raw, bg_pad_action_input(BG_ACTION_JUMP));
    out->sprint = bg_pad_input_down(raw, bg_pad_action_input(BG_ACTION_SPRINT));
    out->eat = bg_pad_input_down(raw, bg_pad_action_input(BG_ACTION_EAT));
    out->inventory = bg_pad_input_down(raw, bg_pad_action_input(BG_ACTION_INVENTORY));
    out->drop = bg_pad_input_down(raw, bg_pad_action_input(BG_ACTION_DROP));

    if (raw->buttons[BG_PAD_LEFT]) {
        out->hotbar_step = -1;
    } else if (raw->buttons[BG_PAD_RIGHT]) {
        out->hotbar_step = 1;
    }

    /* The d-pad is a menu direction first; the sticks only count when the d-pad
     * is silent, so a resting thumb cannot fight the buttons. */
    if (raw->buttons[BG_PAD_UP]) {
        out->nav_up = true;
    } else if (raw->buttons[BG_PAD_DOWN]) {
        out->nav_down = true;
    } else if (out->move_y >= BG_PAD_NAV) {
        out->nav_up = true;
    } else if (out->move_y <= -BG_PAD_NAV) {
        out->nav_down = true;
    }
    if (raw->buttons[BG_PAD_LEFT]) {
        out->nav_left = true;
    } else if (raw->buttons[BG_PAD_RIGHT]) {
        out->nav_right = true;
    } else if (out->move_x >= BG_PAD_NAV) {
        out->nav_right = true;
    } else if (out->move_x <= -BG_PAD_NAV) {
        out->nav_left = true;
    }

    return true;
}
