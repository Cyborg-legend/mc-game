#include "gamepad.h"

#include <math.h>
#include <string.h>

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

    out->mine = raw->axes[BG_PAD_LT] > BG_PAD_TRIGGER;
    out->place = raw->axes[BG_PAD_RT] > BG_PAD_TRIGGER;

    out->jump = raw->buttons[BG_PAD_A];
    out->sprint = raw->buttons[BG_PAD_B];
    out->eat = raw->buttons[BG_PAD_X];
    out->inventory = raw->buttons[BG_PAD_Y];
    out->drop = raw->buttons[BG_PAD_LB];
    out->pause = raw->buttons[BG_PAD_START];
    out->debug = raw->buttons[BG_PAD_BACK];
    /* Guide is swallowed by Steam and some system overlays before the game sees
     * it, so either stick click opens the controls panel as well. */
    out->help = raw->buttons[BG_PAD_GUIDE] || raw->buttons[BG_PAD_LSTICK] ||
                raw->buttons[BG_PAD_RSTICK];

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
