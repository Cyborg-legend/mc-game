#include "scrollwindow.h"

#include <stdio.h>

int bg_scrollwindow_fit(float top, float bottom, float pitch) {
    /* Written as "not in range" so a NaN measurement fits nothing. */
    if (!(pitch > 0.0f) || !(bottom > top)) {
        return 0;
    }
    const float span = bottom - top;
    const int rows = (int)(span / pitch);
    return rows > 0 ? rows : 0;
}

int bg_scrollwindow_rows_above(float top, float buttons_y, float gap, float pitch) {
    if (!(gap >= 0.0f)) {
        gap = 0.0f;
    }
    return bg_scrollwindow_fit(top, buttons_y - gap, pitch);
}

int bg_scrollwindow_first(int first, int selected, int total, int fits) {
    if (total <= 0) {
        return 0;
    }
    if (fits < 1) {
        fits = 1;
    }
    if (selected < 0) {
        selected = 0;
    }
    if (selected >= total) {
        selected = total - 1;
    }

    /* The window itself first, so a stale `first` from a longer list or a
     * bigger window cannot leave a gap below the last row. */
    const int last_first = total > fits ? total - fits : 0;
    if (first < 0) {
        first = 0;
    }
    if (first > last_first) {
        first = last_first;
    }

    if (selected < first) {
        first = selected;
    } else if (selected >= first + fits) {
        first = selected - fits + 1;
    }
    if (first > last_first) {
        first = last_first;
    }
    return first;
}

int bg_scrollwindow_scroll(int first, int steps, int total, int fits) {
    if (total <= 0) {
        return 0;
    }
    if (fits < 1) {
        fits = 1;
    }
    const int last_first = total > fits ? total - fits : 0;
    if (first < 0) {
        first = 0;
    }
    if (first > last_first) {
        first = last_first;
    }

    /* Compared against the room left rather than added first, so a huge wheel
     * delta cannot overflow the int before it is clamped. */
    if (steps > 0) {
        return steps > last_first - first ? last_first : first + steps;
    }
    if (steps < 0) {
        return steps < -first ? 0 : first + steps;
    }
    return first;
}

int bg_scrollwindow_pick(int first, int choice, int total, int fits) {
    if (total <= 0) {
        return 0;
    }
    if (fits < 1) {
        fits = 1;
    }
    const int last_first = total > fits ? total - fits : 0;
    if (first < 0) {
        first = 0;
    }
    if (first > last_first) {
        first = last_first;
    }
    if (choice < 0) {
        choice = 0;
    }
    if (choice >= total) {
        choice = total - 1;
    }
    if (choice < first) {
        return first;
    }
    if (choice >= first + fits) {
        return first + fits - 1;
    }
    return choice;
}

bool bg_scrollwindow_visible(int first, int index, int total, int fits) {
    if (total <= 0 || index < 0 || index >= total) {
        return false;
    }
    if (fits < 1) {
        fits = 1;
    }
    if (first < 0) {
        first = 0;
    }
    return index >= first && index < first + fits;
}

const char *bg_scrollwindow_label(int first, int total, int fits, char *out, size_t size) {
    if (!out || size == 0) {
        return "";
    }
    out[0] = '\0';
    if (total <= 0) {
        return out;
    }
    if (fits < 1) {
        fits = 1;
    }
    if (fits >= total) {
        return out; /* Every row is on screen: nothing to explain. */
    }
    if (first < 0) {
        first = 0;
    }
    const int last_first = total - fits;
    if (first > last_first) {
        first = last_first;
    }
    const int end = first + fits;
    snprintf(out, size, "%d-%d OF %d", first + 1, end < total ? end : total, total);
    return out;
}
