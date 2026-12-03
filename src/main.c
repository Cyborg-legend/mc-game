#include "bg.h"
#include "render.h"
#include "audio.h"
#include "crash.h"
#include "screenshot.h"
#include "timestep.h"
#include "interp.h"
#include "framecap.h"
#include "framestats.h"
#include "chunkbudget.h"
#include "framegovernor.h"
#include "streamqueue.h"
#include "scrollwindow.h"
#include "remesh.h"
#include "grave.h"
#include "recipebook.h"
#include "comfort.h"
#include "worldlist.h"
#include "gamepad.h"
#include "volume.h"
#include "backup.h"
#include "helppanel.h"
#include "brightness.h"
#include "uiscale.h"
#include "windowsize.h"
#include "worldmeta.h"
#include "worldscan.h"
#include "worldhealth.h"
#include "loadorder.h"
#include "savestatus.h"
#include "gltrace.h"
#include "chunkworker.h"
#include "texture.h"

#include <GLFW/glfw3.h>

#include <ctype.h>
#include <math.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#ifdef _WIN32
#include <direct.h>
#include <windows.h>
#else
#include <dirent.h>
#include <sys/stat.h>
#include <sys/types.h>
#endif

#define WORLD_DIR "worlds"
#define WORLD_INDEX "worlds/worlds.idx"
#define LEGACY_SAVE "blockforge.sav"
#define MAX_WORLDS 8
#define WORLD_NAME_MAX 24
#define DEFAULT_RENDER_RADIUS 5
#define MAX_TRACKED_COLUMNS 2048
#define EYE_HEIGHT 1.62f
#define DEFAULT_SENSITIVITY 0.0022f
#define DEFAULT_FOV 1.2217305f
#define DAY_LENGTH 600.0f
#define AUTOSAVE_SECONDS 120.0f
#define BFC_VERSION "1.0.0"
#define DEATH_SECONDS 2.6f
#define SETTINGS_PATH "worlds/settings.cfg"

/* bindings.c stays GLFW-free so it can be tested without a window; these
 * asserts keep the numeric codes it stores equal to GLFW's real ones. */
_Static_assert(GLFW_KEY_SPACE == BG_KEY_SPACE, "GLFW key code drift");
_Static_assert(GLFW_KEY_A == BG_KEY_A, "GLFW key code drift");
_Static_assert(GLFW_KEY_D == BG_KEY_D, "GLFW key code drift");
_Static_assert(GLFW_KEY_E == BG_KEY_E, "GLFW key code drift");
_Static_assert(GLFW_KEY_F == BG_KEY_F, "GLFW key code drift");
_Static_assert(GLFW_KEY_Q == BG_KEY_Q, "GLFW key code drift");
_Static_assert(GLFW_KEY_S == BG_KEY_S, "GLFW key code drift");
_Static_assert(GLFW_KEY_W == BG_KEY_W, "GLFW key code drift");
_Static_assert(GLFW_KEY_LEFT_SHIFT == BG_KEY_LEFT_SHIFT, "GLFW key code drift");

typedef enum {
    STATE_TITLE,
    STATE_WORLDS,
    STATE_CREATE,
    STATE_SETTINGS,
    STATE_LOADING,
    STATE_PLAYING,
    STATE_PAUSED,
    STATE_ENDING
} AppState;

/* One saved world, as listed on the world-select screen. */
typedef struct WorldEntry {
    int id;
    char name[WORLD_NAME_MAX];
    uint64_t seed;
    Dimension dimension; /* realm the player last stood in */
    uint64_t played;     /* Unix stamp of the last opening, 0 for never */
    const char *health; /* row warning, empty when the save reads */
} WorldEntry;

typedef struct App {
    World world;
    BgPlayer player;
    BgRenderer renderer;
    BgInput input;
    bool prev_keys[INPUT_KEY_COUNT];
    AppState state;
    int menu_choice;
    int pause_choice;
    int create_choice;
    char seed_text[20];
    char name_text[WORLD_NAME_MAX];
    Dimension create_dimension;
    bool loading;
    Dimension loading_dimension;
    int loading_center_x, loading_center_z;
    int loading_radius;
    int loading_cursor, loading_total;
    uint64_t tracked[MAX_TRACKED_COLUMNS];
    size_t tracked_count;
    int last_cx, last_cz;
    /* Chunks whose geometry went stale with the last edits; the pump below
     * meshes a few of them per frame instead of all in the edit's frame. */
    BgRemeshQueue remesh;
    /* Columns a border step made visible; the pump below meshes a few of them
     * per frame, nearest the player first. */
    BgStreamQueue stream_queue;
    bool travel_armed;
    BgMobWorld mobs;
    bool show_inventory;
    int craft_choice;
    /* The recipe book: which shelf is open and the rows it shows this frame. */
    BgBookFilter book_filter;
    int book_rows[BG_BOOK_MAX_ROWS];
    int book_count;
    WorldEntry worlds[MAX_WORLDS];
    int world_count;
    int world_choice;
    /* First world row on screen, so a long list keeps its selection in view
     * instead of running off the bottom of the window. */
    int world_scroll;
    /* Rows the mouse wheel has asked for but the list has not yet taken: whole
     * steps are spent each frame, the fraction waits for the next notch. */
    double world_wheel;
    int active_world;
    int world_delete_confirm; /* row whose DELETE was clicked once */
    int world_sort;          /* order the world list is shown in */
    int volume_step;         /* 0..10, the sound level */
    bool muted;              /* sound off, level kept for later */
    int brightness_step;     /* 0..10, the light multiplier */
    /* Gamepad: the decoded look, the held buttons, and the keys this frame's
     * pad presses were injected as (so they can be let go again). */
    float pad_look_x, pad_look_y;
    bool pad_mine, pad_place;
    int pad_hotbar;
    int pad_keys[16];
    int pad_key_count;
    float mouse_x, mouse_y;
    int mine_x, mine_y, mine_z;
    float mine_progress;
    float mine_hint_timer;
    char toast[96];
    float toast_timer;
    /* Layout pixels; the framebuffer stretches them, so scaling simply makes
     * these smaller. frame_width/height keep the real pixel size. */
    int width, height;
    int frame_width, frame_height;
    float time;
    /* Leftover time owed to the next fixed 60 Hz simulation step. */
    BgTimestep timestep;
    /* Feet position before the last fixed step, blended with the current one
     * when the frame rate is higher than the simulation rate. */
    float prev_x, prev_y, prev_z;

    /* Settings, persisted beside the worlds. */
    BgBindings bindings;
    /* Action waiting for a key press on the settings screen, -1 when idle. */
    int rebind_action;
    bool screenshot_pending;
    float sensitivity;
    float fov;
    int render_dist;
    bool invert_y;
    bool fullscreen;
    bool vsync;
    /* Slot in the frame cap table, used only while VSync is off. */
    int frame_cap;
    /* Windowed size and interface scale, both slots into small tables. */
    int window_slot;
    int ui_scale_slot;
    /* The chosen .zip pack, its neighbours for the settings stepper, and the
     * index 0 = automatic slot of that list. */
    char texture_pack[BG_TEXTURE_PACK_NAME_MAX];
    char packs[BG_TEXTURE_PACK_LIST_MAX][BG_TEXTURE_PACK_NAME_MAX];
    int pack_count;
    int pack_choice;
    bool show_debug;
    /* The controls panel, opened over the pause screen and paged when the
     * window is too short to show every row. */
    bool show_help;
    int help_page;
    float fps;
    /* Frame time against the budget, for the debug overlay. */
    BgFrameStats frame_stats;
    /* How much of that budget the chunk pumps may spend, learned from the
     * frames that actually happened. */
    BgGovernor governor;
    float autosave_timer;
    /* Whether the last write of this world worked, so a refused disk is
     * reported once and a recovery is mentioned instead of both every save. */
    BgSaveStatus save_status;
    /* Counts down while the death card is up; the world is frozen until it
     * reaches zero and the player comes back. */
    float death_timer;
    int settings_choice;
    /* Comfort switches and the effects they gate: the stride clock behind the
     * view bob, and the seconds left on a hurt jolt. */
    BgComfort comfort;
    float bob_phase;
    float shake_timer;

    /* Loose items, a stack held on the inventory cursor, and the open chest. */
    BgDrop drops[MAX_DROPS];
    int drop_count;
    BgStack cursor;
    int open_chest;

    /* Experimental: terrain generation on a worker thread, compiled in only
     * with BLOCKFORGE_ASYNC_CHUNKS. Null keeps the synchronous path. */
    BgChunkWorker *chunk_worker;
    /* Seed and realm snapshot the worker reads; refreshed on the main thread
     * at the start of each streaming pass. */
    uint64_t chunk_seed;
    Dimension chunk_dimension;

    /* The rift compass: nearest way through, refreshed a few times a second. */
    BgLandmark landmark;
    float landmark_timer;

    bool renaming;
    char rename_text[WORLD_NAME_MAX];
    float ending_timer;
    AppState settings_return;
} App;

static App g_app;

static void stream_around_player(App *app);
static void stream_drain(App *app);
static void quest_objective(const App *app, char *out, size_t size);
static bool save_active_world(App *app);
static void set_cursor_captured(GLFWwindow *window, bool captured);
static void ensure_world_dir(void);
static void set_toast(App *app, const char *text);
static void settings_save(const App *app);
static void worlds_recover_from_disk(App *app);

/* ------------------------------------------------------------- callbacks */

static void on_key(GLFWwindow *window, int key, int scancode, int action, int mods) {
    (void)window;
    (void)scancode;
    (void)mods;
    if (key < 0 || key >= INPUT_KEY_COUNT) {
        return;
    }

    /* The settings screen listens for one key here rather than in the frame
     * loop, so any key at all can be bound. */
    if (g_app.state == STATE_SETTINGS && g_app.rebind_action >= 0 &&
        action == GLFW_PRESS) {
        if (key == GLFW_KEY_ESCAPE) {
            g_app.rebind_action = -1;
            set_toast(&g_app, "Rebinding cancelled.");
            return;
        }
        if (bindings_assign(&g_app.bindings, g_app.rebind_action, key)) {
            char key_name[24];
            char message[96];
            bindings_key_name(key, key_name, sizeof(key_name));
            snprintf(message, sizeof(message), "%s is now %s.",
                     bindings_action_name(g_app.rebind_action), key_name);
            set_toast(&g_app, message);
            settings_save(&g_app);
        } else {
            set_toast(&g_app, "That key already does something else.");
        }
        g_app.rebind_action = -1;
        return;
    }

    if (action == GLFW_PRESS) {
        g_app.input.keys[key] = true;
    } else if (action == GLFW_RELEASE) {
        g_app.input.keys[key] = false;
    }
}

/* The wheel only means something on the world list, so it is only counted
 * there: a flick in another menu must not queue a jump in the list for when the
 * player next opens it. Scrolling up (a positive offset) walks toward the top. */
static void on_scroll(GLFWwindow *window, double xoff, double yoff) {
    (void)window;
    (void)xoff;
    if (g_app.state != STATE_WORLDS || g_app.renaming) {
        g_app.world_wheel = 0.0;
        return;
    }
    g_app.world_wheel -= yoff;
}

/* Losing the window must never cost the player a hit: the game pauses and
 * the world is written out, so an alt-tab is always a safe place to stop. */
static void on_focus(GLFWwindow *window, int focused) {
    if (focused || g_app.state != STATE_PLAYING) {
        return;
    }
    g_app.state = STATE_PAUSED;
    g_app.pause_choice = 0;
    g_app.show_inventory = false;
    g_app.open_chest = -1;
    g_app.mine_progress = 0.0f;
    g_app.autosave_timer = 0.0f;
    save_active_world(&g_app);
    set_cursor_captured(window, false);
}

/* A crash report nobody can read is a crash nobody can fix, so the state is
 * snapshotted ahead of time; the handler itself only writes bytes. */
static void crash_snapshot(void) {
    BgCrashContext context;
    context.version = BFC_VERSION;
    context.realm = dimension_name(g_app.world.dimension);
    context.world = (g_app.active_world >= 0 && g_app.active_world < g_app.world_count)
                        ? g_app.worlds[g_app.active_world].name
                        : "none";
    context.x = g_app.player.x;
    context.y = g_app.player.y;
    context.z = g_app.player.z;
    context.health = g_app.player.health;
    context.quest_stage = (unsigned)g_app.world.quest_stage;
    context.gate_open = g_app.world.cinder_open ? 1 : 0;
    /* Copied into the header now, so a fault elsewhere cannot walk the window. */
    char trace[BG_GLTRACE_SLOTS * (BG_GLTRACE_TEXT + 6) + 1];
    gltrace_append(trace, sizeof(trace));
    context.gl_trace = trace;
    crash_set_context(&context);
}

static void on_glfw_error(int code, const char *description) {
    fprintf(stderr, "GLFW error %d: %s\n", code, description ? description : "unknown");
}

static void on_char(GLFWwindow *window, unsigned int codepoint) {
    (void)window;
    if (g_app.state == STATE_WORLDS && g_app.renaming) {
        if (!(isalnum((int)codepoint) || codepoint == ' ' || codepoint == '-' ||
              codepoint == '_')) {
            return;
        }
        const size_t length = strlen(g_app.rename_text);
        if (length < sizeof(g_app.rename_text) - 1) {
            g_app.rename_text[length] = (char)codepoint;
            g_app.rename_text[length + 1] = '\0';
        }
        return;
    }
    if (g_app.state != STATE_CREATE) {
        return;
    }
    if (g_app.create_choice == 0) {
        if (!(isalnum((int)codepoint) || codepoint == ' ' || codepoint == '-' ||
              codepoint == '_')) {
            return;
        }
        const size_t length = strlen(g_app.name_text);
        if (length < sizeof(g_app.name_text) - 1) {
            g_app.name_text[length] = (char)codepoint;
            g_app.name_text[length + 1] = '\0';
        }
    } else if (g_app.create_choice == 1) {
        if (codepoint < '0' || codepoint > '9') {
            return;
        }
        const size_t length = strlen(g_app.seed_text);
        if (length < sizeof(g_app.seed_text) - 1) {
            g_app.seed_text[length] = (char)codepoint;
            g_app.seed_text[length + 1] = '\0';
        }
    }
}

static void on_mouse_button(GLFWwindow *window, int button, int action, int mods) {
    (void)window;
    (void)mods;
    if (button < 0 || button >= 5) {
        return;
    }
    g_app.input.mouse[button] = (action == GLFW_PRESS);
    g_app.input.mouse_held[button] = (action != GLFW_RELEASE);
}

/* Menus are laid out in layout pixels that the framebuffer stretches, so a
 * resize or an interface-scale change only recomputes these two numbers. */
static void app_layout(App *app, int frame_width, int frame_height) {
    if (frame_width <= 0) {
        frame_width = 1;
    }
    if (frame_height <= 0) {
        frame_height = 1;
    }
    app->frame_width = frame_width;
    app->frame_height = frame_height;
    bg_uiscale_layout(frame_width, frame_height, app->ui_scale_slot, &app->width,
                      &app->height);
    app->renderer.ui_width = app->width;
    app->renderer.ui_height = app->height;
}

/* Sizes the layout and the viewport from the window's real framebuffer. The
 * resize callback normally does this, but callbacks are only registered after
 * startup has applied the saved display mode, and a monitor change can arrive
 * a frame late, so the setup paths ask for the size themselves. */
static void app_refresh_layout(App *app, GLFWwindow *window) {
    int frame_w = 0;
    int frame_h = 0;
    glfwGetFramebufferSize(window, &frame_w, &frame_h);
    app_layout(app, frame_w, frame_h);
    glViewport(0, 0, app->frame_width, app->frame_height);
}

static void on_cursor(GLFWwindow *window, double x, double y) {
    static double last_x = 0.0;
    static double last_y = 0.0;
    static bool initialised = false;

    /* The cursor arrives in window pixels; the UI works in layout pixels, so
     * undo the framebuffer stretch and the interface scale. */
    int window_w = 0;
    int window_h = 0;
    int frame_w = 0;
    int frame_h = 0;
    const float ui_scale = bg_uiscale_value(g_app.ui_scale_slot);
    glfwGetWindowSize(window, &window_w, &window_h);
    glfwGetFramebufferSize(window, &frame_w, &frame_h);
    if (window_w > 0 && window_h > 0) {
        g_app.mouse_x = (float)(x * (double)frame_w / (double)window_w) / ui_scale;
        g_app.mouse_y = (float)(y * (double)frame_h / (double)window_h) / ui_scale;
    }

    if (!initialised) {
        last_x = x;
        last_y = y;
        initialised = true;
        return;
    }
    if (g_app.state == STATE_PLAYING) {
        g_app.input.mouse_dx = (int16_t)(x - last_x);
        g_app.input.mouse_dy = (int16_t)(y - last_y);
    }
    last_x = x;
    last_y = y;
}

static void on_framebuffer_size(GLFWwindow *window, int width, int height) {
    (void)window;
    app_layout(&g_app, width, height);
    glViewport(0, 0, g_app.frame_width, g_app.frame_height);
}

/* --------------------------------------------------------------- helpers */

static bool key_pressed(const App *app, int key) {
    if (key < 0 || key >= INPUT_KEY_COUNT) {
        return false;
    }
    return app->input.keys[key] && !app->prev_keys[key];
}

/* Whether a key is held right now. Held state comes from the same tracking
 * `key_pressed` reads, so a screen asks once and every gesture on it agrees. */
static bool key_held(const App *app, int key) {
    if (key < 0 || key >= INPUT_KEY_COUNT) {
        return false;
    }
    return app->input.keys[key];
}

/* Either shift counts, so a left-handed hand always works. */
static bool shift_held(const App *app) {
    return key_held(app, GLFW_KEY_LEFT_SHIFT) || key_held(app, GLFW_KEY_RIGHT_SHIFT);
}

/* A press of whatever key the player bound to this action. */
static bool action_pressed(const App *app, BgAction action) {
    return key_pressed(app, bindings_key(&app->bindings, action));
}

/* -------------------------------------------------------------- gamepad */

/* Holds a key down for the pad. The keys are recorded so the next frame can let
 * them go: the keyboard callback never fires for an injected key, so one would
 * otherwise stay down for good. */
static void pad_key(App *app, int key, bool down) {
    if (!down || key <= 0 || key >= INPUT_KEY_COUNT) {
        return;
    }
    app->input.keys[key] = true;
    for (int i = 0; i < app->pad_key_count; ++i) {
        if (app->pad_keys[i] == key) {
            return;
        }
    }
    if (app->pad_key_count < (int)(sizeof(app->pad_keys) / sizeof(app->pad_keys[0]))) {
        app->pad_keys[app->pad_key_count++] = key;
    }
}

/* One gamepad, read and folded into the input the rest of the game already
 * understands: keys for walking and actions (so rebindings are honoured),
 * mouse buttons for mining and building, and the right stick for looking.
 * Menus hear the pad as arrows, Enter and Escape, which is all they need. */
static void update_gamepad(App *app) {
    for (int i = 0; i < app->pad_key_count; ++i) {
        app->input.keys[app->pad_keys[i]] = false;
    }
    app->pad_key_count = 0;

    BgPadRaw raw;
    memset(&raw, 0, sizeof(raw));
    GLFWgamepadstate state;
    if (glfwJoystickIsGamepad(GLFW_JOYSTICK_1) &&
        glfwGetGamepadState(GLFW_JOYSTICK_1, &state)) {
        raw.present = true;
        for (int i = 0; i < BG_PAD_BUTTON_COUNT; ++i) {
            raw.buttons[i] = state.buttons[i] == GLFW_PRESS;
        }
        for (int i = 0; i < BG_PAD_AXIS_COUNT; ++i) {
            raw.axes[i] = state.axes[i];
        }
    }

    BgPadFrame pad;
    bg_pad_decode(&raw, &pad);
    app->pad_look_x = pad.look_x;
    app->pad_look_y = pad.look_y;

    if (!raw.present || app->state != STATE_PLAYING) {
        /* Leaving play, or unplugging, must not leave a mouse button held. */
        if (app->pad_mine) {
            app->input.mouse_held[0] = false;
        }
        if (app->pad_place) {
            app->input.mouse_held[1] = false;
        }
        app->pad_mine = false;
        app->pad_place = false;
        app->pad_hotbar = 0;
        if (!raw.present) {
            return;
        }
        pad_key(app, GLFW_KEY_UP, pad.nav_up);
        pad_key(app, GLFW_KEY_DOWN, pad.nav_down);
        pad_key(app, GLFW_KEY_LEFT, pad.nav_left);
        pad_key(app, GLFW_KEY_RIGHT, pad.nav_right);
        pad_key(app, GLFW_KEY_ENTER, pad.jump);
        pad_key(app, GLFW_KEY_ESCAPE, pad.sprint);
        /* Guide opens and closes the controls panel from any menu, so a pad
         * player can read the keys they are looking at. */
        pad_key(app, GLFW_KEY_H, pad.help);
        return;
    }

    pad_key(app, bindings_key(&app->bindings, BG_ACTION_FORWARD), pad.move_y >= BG_PAD_MOVE);
    pad_key(app, bindings_key(&app->bindings, BG_ACTION_BACK), pad.move_y <= -BG_PAD_MOVE);
    pad_key(app, bindings_key(&app->bindings, BG_ACTION_RIGHT), pad.move_x >= BG_PAD_MOVE);
    pad_key(app, bindings_key(&app->bindings, BG_ACTION_LEFT), pad.move_x <= -BG_PAD_MOVE);
    pad_key(app, bindings_key(&app->bindings, BG_ACTION_JUMP), pad.jump);
    pad_key(app, bindings_key(&app->bindings, BG_ACTION_SPRINT), pad.sprint);
    pad_key(app, bindings_key(&app->bindings, BG_ACTION_INVENTORY), pad.inventory);
    pad_key(app, bindings_key(&app->bindings, BG_ACTION_DROP), pad.drop);
    pad_key(app, bindings_key(&app->bindings, BG_ACTION_EAT), pad.eat);
    pad_key(app, GLFW_KEY_ESCAPE, pad.pause);
    pad_key(app, GLFW_KEY_F3, pad.debug);
    pad_key(app, GLFW_KEY_H, pad.help);

    /* A trigger that has just gone down is a mouse press; one still down keeps
     * mining or building, exactly like the buttons. */
    if (pad.mine) {
        app->input.mouse_held[0] = true;
        if (!app->pad_mine) {
            app->input.mouse[0] = true;
        }
    } else if (app->pad_mine) {
        app->input.mouse_held[0] = false;
    }
    if (pad.place) {
        app->input.mouse_held[1] = true;
        if (!app->pad_place) {
            app->input.mouse[1] = true;
        }
    } else if (app->pad_place) {
        app->input.mouse_held[1] = false;
    }

    if (pad.hotbar_step != 0 && app->pad_hotbar == 0) {
        app->player.selected = (app->player.selected + pad.hotbar_step + 9) % 9;
    }

    app->pad_mine = pad.mine;
    app->pad_place = pad.place;
    app->pad_hotbar = pad.hotbar_step;
}

static uint64_t column_key(int cx, int cz) {
    return ((uint64_t)(uint32_t)cx << 32) | (uint64_t)(uint32_t)cz;
}

static bool column_tracked(const App *app, uint64_t key) {
    for (size_t i = 0; i < app->tracked_count; ++i) {
        if (app->tracked[i] == key) {
            return true;
        }
    }
    return false;
}

static void track_column(App *app, uint64_t key) {
    if (app->tracked_count < MAX_TRACKED_COLUMNS) {
        app->tracked[app->tracked_count++] = key;
    }
}

static float clampf(float value, float low, float high) {
    return value < low ? low : (value > high ? high : value);
}

/* A frame draws between the last simulation step and the next one. */
static float render_alpha(const App *app) {
    return bg_interp_alpha(app->timestep.accum, BG_PHYSICS_STEP);
}

/* Teleports must not be blended: the camera would slide across the world. */
static void snap_render_history(App *app) {
    app->prev_x = app->player.x;
    app->prev_y = app->player.y;
    app->prev_z = app->player.z;
    app->timestep.accum = 0.0;
}

static void set_toast(App *app, const char *text) {
    snprintf(app->toast, sizeof(app->toast), "%s", text);
    app->toast_timer = 2.6f;
}

/* -------------------------------------------------------------- settings */

static void settings_defaults(App *app) {
    bindings_default(&app->bindings);
    app->rebind_action = -1;
    app->sensitivity = DEFAULT_SENSITIVITY;
    app->fov = DEFAULT_FOV;
    app->render_dist = DEFAULT_RENDER_RADIUS;
    app->invert_y = false;
    app->fullscreen = false;
    app->vsync = true;
    app->frame_cap = 3; /* 144 FPS when VSync is off */
    framestats_init(&app->frame_stats, 0);
    bg_governor_reset(&app->governor);
    bg_streamq_clear(&app->stream_queue);
    app->window_slot = bg_windowsize_find(1280, 720);
    if (app->window_slot < 0) {
        app->window_slot = 0;
    }
    app->ui_scale_slot = bg_uiscale_default();
    app->texture_pack[0] = '\0';
    app->pack_choice = 0;
    app->pack_count = 0;
    app->show_debug = false;
    app->settings_choice = 0;
    app->world_sort = BG_WORLD_SORT_RECENT;
    app->world_scroll = 0;
    app->volume_step = 7; /* 70%, loud enough to hear and quiet enough to keep */
    app->muted = false;
    app->brightness_step = BG_BRIGHTNESS_DEFAULT;
    bg_comfort_defaults(&app->comfort);
    app->bob_phase = 0.0f;
    app->shake_timer = 0.0f;
}

static void settings_load(App *app) {
    settings_defaults(app);
    FILE *file = fopen(SETTINGS_PATH, "rb");
    if (!file) {
        return;
    }
    char line[160];
    while (fgets(line, sizeof(line), file)) {
        char key[32];
        char token[32];
        float value = 0.0f;
        if (sscanf(line, "%31s %31s %f", key, token, &value) == 3 &&
            strcmp(key, "bind") == 0) {
            bindings_apply_setting(&app->bindings, token, (int)value);
            continue;
        }
        char pack[BG_TEXTURE_PACK_NAME_MAX];
        if (sscanf(line, "%31s %63s", key, pack) == 2 && strcmp(key, "texture_pack") == 0) {
            if (strcmp(pack, "-") == 0) {
                app->texture_pack[0] = '\0';
            } else {
                snprintf(app->texture_pack, sizeof(app->texture_pack), "%s", pack);
            }
            continue;
        }
        if (sscanf(line, "%31s %f", key, &value) != 2) {
            continue;
        }
        if (strcmp(key, "sensitivity") == 0 && value > 0.0003f && value < 0.02f) {
            app->sensitivity = value;
        } else if (strcmp(key, "fov") == 0 && value > 0.6f && value < 1.9f) {
            app->fov = value;
        } else if (strcmp(key, "render_dist") == 0 && value >= 2.0f && value <= 12.0f) {
            app->render_dist = (int)(value + 0.5f);
        } else if (strcmp(key, "invert_y") == 0) {
            app->invert_y = value != 0.0f;
        } else if (strcmp(key, "fullscreen") == 0) {
            app->fullscreen = value != 0.0f;
        } else if (strcmp(key, "vsync") == 0) {
            app->vsync = value != 0.0f;
        } else if (strcmp(key, "frame_cap") == 0) {
            app->frame_cap = bg_framecap_clamp((int)(value + 0.5f));
        } else if (strcmp(key, "window_slot") == 0) {
            app->window_slot = bg_windowsize_clamp((int)(value + 0.5f));
        } else if (strcmp(key, "ui_scale") == 0) {
            app->ui_scale_slot = bg_uiscale_clamp((int)(value + 0.5f));
        } else if (strcmp(key, "bob") == 0) {
            app->comfort.bob = value != 0.0f;
        } else if (strcmp(key, "shake") == 0) {
            app->comfort.shake = value != 0.0f;
        } else if (strcmp(key, "flash") == 0) {
            app->comfort.flash = value != 0.0f;
        } else if (strcmp(key, "world_sort") == 0) {
            app->world_sort = bg_world_sort_clamp((int)(value + 0.5f));
        } else if (strcmp(key, "volume") == 0) {
            app->volume_step = bg_volume_clamp((int)(value + 0.5f));
        } else if (strcmp(key, "muted") == 0) {
            app->muted = value != 0.0f;
        } else if (strcmp(key, "brightness") == 0) {
            app->brightness_step = bg_brightness_clamp((int)(value + 0.5f));
        }
    }
    fclose(file);
}

static void settings_save(const App *app) {
    FILE *file = fopen(SETTINGS_PATH, "wb");
    if (!file) {
        return;
    }
    fprintf(file,
            "sensitivity %.6f\nfov %.5f\nrender_dist %d\ninvert_y %d\nfullscreen %d\n"
            "vsync %d\nframe_cap %d\nwindow_slot %d\nui_scale %d\ntexture_pack %s\n"
            "bob %d\nshake %d\nflash %d\nworld_sort %d\nvolume %d\nmuted %d\n"
            "brightness %d\n",
            (double)app->sensitivity, (double)app->fov, app->render_dist,
            app->invert_y ? 1 : 0, app->fullscreen ? 1 : 0, app->vsync ? 1 : 0,
            app->frame_cap, app->window_slot, app->ui_scale_slot,
            app->texture_pack[0] ? app->texture_pack : "-",
            app->comfort.bob ? 1 : 0, app->comfort.shake ? 1 : 0,
            app->comfort.flash ? 1 : 0, bg_world_sort_clamp(app->world_sort),
            bg_volume_clamp(app->volume_step), app->muted ? 1 : 0,
            bg_brightness_clamp(app->brightness_step));
    bindings_write(&app->bindings, file);
    fclose(file);
}

/* The usable part of the primary monitor. A window bigger than this hangs off
 * the screen, so the size list stops at the largest entry that fits. */
static void window_work_area(int *width, int *height) {
    *width = bg_windowsize_width(BG_WINDOWSIZE_COUNT - 1);
    *height = bg_windowsize_height(BG_WINDOWSIZE_COUNT - 1);
    GLFWmonitor *monitor = glfwGetPrimaryMonitor();
    if (!monitor) {
        return;
    }
    int x = 0;
    int y = 0;
    int area_w = 0;
    int area_h = 0;
    glfwGetMonitorWorkarea(monitor, &x, &y, &area_w, &area_h);
    if (area_w > 0 && area_h > 0) {
        *width = area_w;
        *height = area_h;
    }
}

/* Windowed size for the chosen slot, shrunk to the monitor in the rare case
 * where even the smallest table entry is larger than the display. */
static void app_window_size(const App *app, int *width, int *height) {
    int area_w = 0;
    int area_h = 0;
    window_work_area(&area_w, &area_h);
    if (bg_windowsize_largest_fitting(area_w, area_h) < 0) {
        *width = area_w;
        *height = area_h;
        return;
    }
    *width = bg_windowsize_width(app->window_slot);
    *height = bg_windowsize_height(app->window_slot);
}

static void settings_apply_fullscreen(App *app, GLFWwindow *window) {
    GLFWmonitor *monitor = glfwGetPrimaryMonitor();
    if (!monitor) {
        return;
    }
    if (app->fullscreen) {
        const GLFWvidmode *mode = glfwGetVideoMode(monitor);
        if (mode) {
            glfwSetWindowMonitor(window, monitor, 0, 0, mode->width, mode->height,
                                 mode->refreshRate);
        }
    } else {
        int width = 0;
        int height = 0;
        app_window_size(app, &width, &height);
        glfwSetWindowMonitor(window, NULL, 80, 60, width, height, GLFW_DONT_CARE);
    }
}

/* The .zip files the settings screen offers, and the pack currently pinned.
 * Index 0 of the list is "automatic": the selected.txt / pack.zip search. */
static void texture_packs_refresh(App *app) {
    app->pack_count = texture_pack_list(app->packs, BG_TEXTURE_PACK_LIST_MAX);
    app->pack_choice = 0;
    if (app->texture_pack[0]) {
        for (int i = 0; i < app->pack_count; ++i) {
            if (strcmp(app->packs[i], app->texture_pack) == 0) {
                app->pack_choice = i + 1;
                break;
            }
        }
    }
}

static void texture_pack_apply(App *app, bool reload) {
    char path[128];
    if (app->pack_choice <= 0 || app->pack_choice > app->pack_count) {
        app->pack_choice = 0;
        app->texture_pack[0] = '\0';
        texture_pack_select(NULL);
    } else {
        snprintf(app->texture_pack, sizeof(app->texture_pack), "%s",
                 app->packs[app->pack_choice - 1]);
        snprintf(path, sizeof(path), "texturepacks/%s", app->texture_pack);
        texture_pack_select(path);
    }
    if (reload) {
        renderer_reload_atlas(&app->renderer);
    }
}

/* ---------------------------------------------------------------- layout */

/* Menus share these rectangles between drawing and hit testing so a click
 * always lands on the control it looks like it should. */
typedef struct UiRect {
    float x, y, w, h;
} UiRect;

static bool ui_hit(UiRect r, float x, float y) {
    return x >= r.x && x <= r.x + r.w && y >= r.y && y <= r.y + r.h;
}

static UiRect button_rect(float center_x, float start_y, float w, float h, float gap,
                          int index) {
    UiRect r;
    r.x = center_x - w * 0.5f;
    r.y = start_y + (float)index * (h + gap);
    r.w = w;
    r.h = h;
    return r;
}

static UiRect title_button_rect(const App *app, int index) {
    return button_rect((float)app->width * 0.5f, (float)app->height * 0.41f, 420.0f, 44.0f,
                       10.0f, index);
}

static UiRect pause_button_rect(const App *app, int index) {
    return button_rect((float)app->width * 0.5f, (float)app->height * 0.28f, 470.0f, 44.0f,
                       10.0f, index);
}

static UiRect create_field_rect(const App *app, int index) {
    UiRect r;
    r.w = 560.0f;
    r.h = 50.0f;
    r.x = (float)app->width * 0.5f - r.w * 0.5f;
    r.y = (float)app->height * (0.28f + 0.105f * (float)index);
    return r;
}

static UiRect create_button_rect(const App *app) {
    UiRect r;
    r.x = (float)app->width * 0.5f - 200.0f;
    r.y = (float)app->height * 0.65f;
    r.w = 400.0f;
    r.h = 50.0f;
    return r;
}

/* The list's rows are this tall and spaced this far apart. */
#define WORLDS_ROW_PITCH 50.0f
/* Clear space kept between the last row and the button row under the list. */
#define WORLDS_LIST_GAP 16.0f

/* Where the first row of the list starts. */
static float worlds_list_top(const App *app) {
    return (float)app->height * 0.235f;
}

static UiRect worlds_row_rect(const App *app, int index) {
    UiRect r;
    r.x = (float)app->width * 0.5f - 330.0f;
    r.y = worlds_list_top(app) + (float)(index - app->world_scroll) * WORLDS_ROW_PITCH;
    r.w = 660.0f;
    r.h = 42.0f;
    return r;
}

static UiRect worlds_delete_rect(const App *app, int index) {
    const UiRect row = worlds_row_rect(app, index);
    UiRect r;
    r.w = 64.0f;
    r.h = 26.0f;
    r.x = row.x + row.w - r.w - 9.0f;
    r.y = row.y + (row.h - r.h) * 0.5f;
    return r;
}

static UiRect worlds_button_rect(const App *app, int index) {
    const float w = 210.0f;
    const float gap = 18.0f;
    const float total = w * 3.0f + gap * 2.0f;
    UiRect r;
    r.x = (float)app->width * 0.5f - total * 0.5f + (float)index * (w + gap);
    r.y = (float)app->height * 0.865f;
    r.w = w;
    r.h = 44.0f;
    return r;
}

/* Rows the list has room for above the buttons at this window height. The
 * bottom of the list is the button row itself, not a height of its own, so the
 * two cannot drift apart and overlap. */
static int worlds_visible_rows(const App *app) {
    const int fits = bg_scrollwindow_rows_above(worlds_list_top(app),
                                                worlds_button_rect(app, 0).y,
                                                WORLDS_LIST_GAP, WORLDS_ROW_PITCH);
    return fits > 0 ? fits : 1;
}

/* One selection, one window: stepping down past the last visible row scrolls
 * it, and so does stepping back up past the first. */
static void worlds_keep_choice_visible(App *app) {
    app->world_scroll = bg_scrollwindow_first(app->world_scroll, app->world_choice,
                                              app->world_count, worlds_visible_rows(app));
}

/* Whether row `index` is one of the rows this frame draws, and so one the mouse
 * can reach. */
static bool worlds_row_shown(const App *app, int index) {
    return bg_scrollwindow_visible(app->world_scroll, index, app->world_count,
                                  worlds_visible_rows(app));
}

static UiRect inventory_panel_rect(const App *app) {
    UiRect r;
    r.w = (float)app->width - 80.0f;
    if (r.w > 900.0f) {
        r.w = 900.0f;
    }
    r.h = (float)app->height - 80.0f;
    if (r.h > 600.0f) {
        r.h = 600.0f;
    }
    r.x = ((float)app->width - r.w) * 0.5f;
    r.y = ((float)app->height - r.h) * 0.5f;
    return r;
}

static UiRect inventory_sort_rect(const App *app) {
    const UiRect panel = inventory_panel_rect(app);
    UiRect r;
    r.w = 116.0f;
    r.h = 28.0f;
    r.x = panel.x + panel.w - r.w - 16.0f;
    r.y = panel.y + 13.0f;
    return r;
}

static UiRect inventory_slot_rect(const App *app, int index) {
    const float slot = 46.0f;
    const float gap = 6.0f;
    const float total = (float)HOTBAR_SLOTS * slot + (float)(HOTBAR_SLOTS - 1) * gap;
    const UiRect panel = inventory_panel_rect(app);
    const int row = index / HOTBAR_SLOTS;
    const int column = index % HOTBAR_SLOTS;
    UiRect r;
    r.x = (float)app->width * 0.5f - total * 0.5f + (float)column * (slot + gap);
    r.y = panel.y + 64.0f + (float)row * (slot + gap);
    r.w = slot;
    r.h = slot;
    return r;
}

/* The shelf chips sit under the CRAFTING heading. */
static UiRect inventory_filter_rect(const App *app, int filter) {
    const UiRect panel = inventory_panel_rect(app);
    const float gap = 8.0f;
    const float chips = (float)BG_BOOK_FILTER_COUNT;
    UiRect r;
    r.w = (panel.w - 36.0f - gap * (chips - 1.0f)) / chips;
    r.h = 22.0f;
    r.x = panel.x + 18.0f + (float)filter * (r.w + gap);
    r.y = panel.y + 248.0f;
    return r;
}

/* The visible recipe rows share the space left under the pack, so a full shelf
 * only gets tighter instead of running into the hint lines. */
static float inventory_row_pitch(const App *app) {
    const float space = inventory_panel_rect(app).h - 276.0f - 60.0f;
    const int count = app->book_count;
    if (count <= 0) {
        return 21.0f;
    }
    float pitch = space / (float)count;
    if (pitch > 21.0f) {
        pitch = 21.0f;
    }
    if (pitch < 14.0f) {
        pitch = 14.0f;
    }
    return pitch;
}

static UiRect inventory_row_rect(const App *app, int index) {
    const UiRect panel = inventory_panel_rect(app);
    const float pitch = inventory_row_pitch(app);
    UiRect r;
    r.x = panel.x + 18.0f;
    r.y = panel.y + 276.0f + (float)index * pitch;
    r.w = panel.w - 36.0f;
    r.h = pitch - 2.0f;
    return r;
}

/* The chest screen: six rows of chest storage above the player's hotbar. */
static UiRect chest_panel_rect(const App *app) {
    UiRect r;
    r.w = 620.0f;
    r.h = 520.0f;
    r.x = ((float)app->width - r.w) * 0.5f;
    r.y = ((float)app->height - r.h) * 0.5f;
    return r;
}

static UiRect chest_slot_rect(const App *app, int index) {
    const float slot = 44.0f;
    const float gap = 5.0f;
    const float total = (float)HOTBAR_SLOTS * slot + (float)(HOTBAR_SLOTS - 1) * gap;
    const UiRect panel = chest_panel_rect(app);
    const int row = index / HOTBAR_SLOTS;
    const int column = index % HOTBAR_SLOTS;
    UiRect r;
    r.x = (float)app->width * 0.5f - total * 0.5f + (float)column * (slot + gap);
    r.y = panel.y + 70.0f + (float)row * (slot + gap);
    r.w = slot;
    r.h = slot;
    return r;
}

static UiRect chest_player_slot_rect(const App *app, int index) {
    UiRect r = chest_slot_rect(app, 0);
    r.x += (float)index * (r.w + 5.0f);
    r.y = chest_panel_rect(app).y + 300.0f;
    return r;
}

#define SETTINGS_VALUE_ROWS 16

static int settings_row_count(void) {
    return SETTINGS_VALUE_ROWS + BG_ACTION_COUNT;
}

/* The value rows and one row per rebindable action share the screen, so the
 * pitch shrinks on short windows instead of running off the bottom edge. */
static float settings_row_pitch(const App *app) {
    const float available = (float)app->height * 0.66f;
    float pitch = available / (float)settings_row_count();
    if (pitch > 40.0f) {
        pitch = 40.0f;
    }
    if (pitch < 18.0f) {
        pitch = 18.0f;
    }
    return pitch;
}

static UiRect settings_row_rect(const App *app, int index) {
    const float pitch = settings_row_pitch(app);
    UiRect r;
    r.x = (float)app->width * 0.5f - 300.0f;
    r.y = (float)app->height * 0.14f + (float)index * pitch;
    r.w = 600.0f;
    r.h = pitch - 6.0f;
    return r;
}

static UiRect settings_step_rect(const App *app, int index, bool plus) {
    const UiRect row = settings_row_rect(app, index);
    UiRect r;
    r.w = 38.0f;
    r.h = row.h - 10.0f;
    if (r.h > 30.0f) r.h = 30.0f;
    r.x = plus ? row.x + row.w - r.w - 10.0f : row.x + row.w - r.w * 2.0f - 28.0f;
    r.y = row.y + (row.h - r.h) * 0.5f;
    return r;
}

/* Opening the screen picks up any pack dropped into texturepacks/ while the
 * game was running. */
static void settings_open(App *app) {
    /* A monitor change since the last visit may have made the saved size too
     * big to show, so the row opens on a size that fits. */
    int area_w = 0;
    int area_h = 0;
    window_work_area(&area_w, &area_h);
    app->window_slot = bg_windowsize_fitting(app->window_slot, area_w, area_h);
    texture_packs_refresh(app);
    if (app->settings_choice >= settings_row_count()) {
        app->settings_choice = 0;
    }
}

/* --------------------------------------------------------------- worlds */

static void world_save_path(int id, char *out, size_t size) {
    snprintf(out, size, "%s/slot_%d.sav", WORLD_DIR, id);
}

static uint64_t world_now(void) {
    const time_t stamp = time(NULL);
    return stamp > 0 ? (uint64_t)stamp : 0;
}

static void ensure_world_dir(void) {
    FILE *probe = fopen(WORLD_INDEX, "rb");
    if (probe) {
        fclose(probe);
        return;
    }
#ifdef _WIN32
    _mkdir(WORLD_DIR);
#else
    mkdir(WORLD_DIR, 0755);
#endif
}

/* The realms the game keeps saves for, from the count the world list format
 * shares, so the list and the save paths cannot disagree about how many there
 * are. */
#define REALM_COUNT BG_WORLD_REALMS
static const Dimension kRealms[REALM_COUNT] = { BG_UPPERWORLD, BG_UNDERWORLD, BG_CINDERHOLD };

static int dimension_top(Dimension dimension) {
    switch (dimension) {
        case BG_UPPERWORLD: return UPPERWORLD_TOP;
        case BG_CINDERHOLD: return CINDERHOLD_TOP;
        default:            return UNDERWORLD_TOP;
    }
}

static const char *dimension_title(Dimension dimension) {
    switch (dimension) {
        case BG_UNDERWORLD: return "UNDERWORLD";
        case BG_CINDERHOLD: return "CINDERHOLD";
        default:            return "UPPERWORLD";
    }
}

/* Each world keeps one save per realm, so anything built on the far side of a
 * rift is still standing when the player comes back through. */
static void world_realm_path(int id, Dimension dimension, char *out, size_t size) {
    switch (dimension) {
        case BG_UNDERWORLD:
            snprintf(out, size, "%s/slot_%d_under.sav", WORLD_DIR, id);
            break;
        case BG_CINDERHOLD:
            snprintf(out, size, "%s/slot_%d_cinder.sav", WORLD_DIR, id);
            break;
        default:
            world_save_path(id, out, size);
            break;
    }
}

/* Whether a realm still has something to open: the save itself, or one of the
 * backups beside it. A world whose save was lost but whose chain survives stays
 * listed, so the restore key can put a generation back instead of the world
 * quietly disappearing from the menu. */
static bool world_file_exists(int id, Dimension dimension) {
    char path[96];
    world_realm_path(id, dimension, path, sizeof(path));
    FILE *probe = fopen(path, "rb");
    if (probe) {
        fclose(probe);
        return true;
    }
    for (int slot = 0; slot < BG_BACKUP_SLOTS; ++slot) {
        char backup[144];
        if (bg_backup_path(path, slot, backup, sizeof(backup)) != 0) {
            continue;
        }
        probe = fopen(backup, "rb");
        if (probe) {
            fclose(probe);
            return true;
        }
    }
    return false;
}

/* The list of worlds is the only thing naming them, so it is swapped in the
 * same way as a save: written aside, then renamed over the old copy. */
static void worlds_write_index(const App *app) {
    char temporary[128];
    char backup[128];
    snprintf(temporary, sizeof(temporary), "%s.tmp", WORLD_INDEX);
    snprintf(backup, sizeof(backup), "%s.bak", WORLD_INDEX);
    FILE *file = fopen(temporary, "wb");
    if (!file) {
        return;
    }
    fprintf(file, BG_WORLD_META_HEADER " %d\n", BG_WORLD_META_VERSION);
    for (int i = 0; i < app->world_count; ++i) {
        BgWorldMeta meta;
        meta.id = app->worlds[i].id;
        snprintf(meta.name, sizeof(meta.name), "%s", app->worlds[i].name);
        meta.seed = app->worlds[i].seed;
        meta.dimension = (int)app->worlds[i].dimension;
        meta.played = app->worlds[i].played;
        char record[160];
        if (worldmeta_format(&meta, record, sizeof(record))) {
            fputs(record, file);
        }
    }
    const bool ok = ferror(file) == 0;
    if (fclose(file) != 0 || !ok) {
        remove(temporary);
        return;
    }
    remove(backup);
    const bool preserved = rename(WORLD_INDEX, backup) == 0;
    if (rename(temporary, WORLD_INDEX) != 0) {
        if (preserved) {
            rename(backup, WORLD_INDEX);
        }
        remove(temporary);
    }
}

static void worlds_read_index_file(App *app, const char *path) {
    FILE *file = fopen(path, "rb");
    if (!file) {
        return;
    }

    char line[160];
    bool header = true;
    while (fgets(line, sizeof(line), file) && app->world_count < MAX_WORLDS) {
        if (header) {
            header = false;
            if (strncmp(line, "BLOCKFORGE-WORLDS", 17) == 0) {
                continue;
            }
        }
        BgWorldMeta meta;
        if (!worldmeta_parse(line, &meta)) {
            continue;
        }
        /* A world whose realm saves all went missing is not offered any more. */
        bool any_save = false;
        for (int realm = 0; realm < REALM_COUNT; ++realm) {
            if (world_file_exists(meta.id, kRealms[realm])) {
                any_save = true;
                break;
            }
        }
        if (!any_save) {
            continue;
        }

        WorldEntry *entry = &app->worlds[app->world_count++];
        entry->id = meta.id;
        snprintf(entry->name, sizeof(entry->name), "%s", meta.name);
        entry->seed = meta.seed;
        /* Filled in by the rescan below, which sees every file on disk; until
         * then the row warns rather than promise a save. */
        entry->health = bg_world_health_label(0u, 0u);
        entry->dimension = (meta.dimension >= 0 && meta.dimension < REALM_COUNT)
                               ? (Dimension)meta.dimension
                               : BG_UPPERWORLD;
        entry->played = meta.played;
    }
    fclose(file);
}

static void worlds_read_index(App *app) {
    app->world_count = 0;
    worlds_read_index_file(app, WORLD_INDEX);
    if (app->world_count == 0) {
        /* Nothing usable was listed: the previous generation may still name the
         * worlds the player has on disk. */
        char backup[128];
        snprintf(backup, sizeof(backup), "%s.bak", WORLD_INDEX);
        worlds_read_index_file(app, backup);
    }
    /* Both copies can go missing, and a damaged one can forget a world. The
     * saves are the record that cannot lose the list, so every world they or
     * their backups name is listed even when the index never mentioned it. */
    worlds_recover_from_disk(app);
}

/* The list as the pure ordering tools see it, without the app's own types. */
static void worlds_meta(const App *app, BgWorldMeta *out) {
    for (int i = 0; i < app->world_count; ++i) {
        out[i].id = app->worlds[i].id;
        snprintf(out[i].name, sizeof(out[i].name), "%s", app->worlds[i].name);
        out[i].seed = app->worlds[i].seed;
        out[i].dimension = (int)app->worlds[i].dimension;
        out[i].played = app->worlds[i].played;
    }
}

/* When a save was last written, as a Unix stamp; 0 when the filesystem will not
 * say. A rebuilt world has no listed play time, so the file's own time stands in
 * for it and the RECENT order still means something. */
static uint64_t world_file_stamp(const char *path) {
#ifdef _WIN32
    WIN32_FILE_ATTRIBUTE_DATA data;
    if (!GetFileAttributesExA(path, GetFileExInfoStandard, &data)) {
        return 0;
    }
    ULARGE_INTEGER ticks;
    ticks.LowPart = data.ftLastWriteTime.dwLowDateTime;
    ticks.HighPart = data.ftLastWriteTime.dwHighDateTime;
    /* FILETIME steps in 100ns from 1601; the list stamps Unix seconds. */
    const uint64_t whole = ticks.QuadPart / 10000000ull;
    return whole > 11644473600ull ? whole - 11644473600ull : 0;
#else
    struct stat info;
    if (stat(path, &info) != 0 || info.st_mtime <= 0) {
        return 0;
    }
    return (uint64_t)info.st_mtime;
#endif
}

/* Adds one directory name to the scan if it is a save or a backup this build
 * understands. The name identifies the file; the path is rebuilt from the slot
 * and realm, so a backup is peeked for its own seed and time even when the save
 * it belongs to is gone. */
static void worlds_scan_name(BgWorldScan *scan, const char *name) {
    int id = 0;
    int realm = 0;
    int backup = -1;
    if (!bg_worldscan_name(name, &id, &realm, &backup)) {
        return;
    }
    char save[96];
    world_realm_path(id, (Dimension)realm, save, sizeof(save));
    char path[144];
    if (backup < 0) {
        snprintf(path, sizeof(path), "%s", save);
    } else if (bg_backup_path(save, backup, path, sizeof(path)) != 0) {
        return;
    }
    uint64_t seed = 0;
    int dimension = 0;
    const bool has_seed = save_peek(path, &seed, &dimension);
    bg_worldscan_add(scan, id, realm, backup, has_seed, seed, world_file_stamp(path));
}

/* Lists the worlds the saves and their backups on disk name but the index does
 * not, so a lost or damaged `worlds.idx` cannot make the player's worlds
 * disappear, and neither can losing a save while its backup chain remains. The
 * names the index held are gone with it, so a recovered world is named after its
 * slot and kept clear of the names already shown. */
static void worlds_recover_from_disk(App *app) {
    BgWorldScan scan;
    bg_worldscan_init(&scan);
#ifdef _WIN32
    WIN32_FIND_DATAA data;
    HANDLE handle = FindFirstFileA(WORLD_DIR "/*.sav", &data);
    if (handle != INVALID_HANDLE_VALUE) {
        do {
            worlds_scan_name(&scan, data.cFileName);
        } while (FindNextFileA(handle, &data));
        FindClose(handle);
    }
#else
    DIR *dir = opendir(WORLD_DIR);
    if (dir) {
        struct dirent *found = NULL;
        while ((found = readdir(dir)) != NULL) {
            worlds_scan_name(&scan, found->d_name);
        }
        closedir(dir);
    }
#endif
    bg_worldscan_sort(&scan);

    int added = 0;
    int from_backups = 0;
    for (int i = 0; i < scan.count && app->world_count < MAX_WORLDS; ++i) {
        const BgWorldScanEntry *found = &scan.entries[i];
        /* The scan is the one place that sees every file, so it settles how each
         * row warns: saved, backup only, or nothing readable. */
        const char *health = bg_world_health_label(found->realms, found->backups);
        WorldEntry *listed = NULL;
        for (int w = 0; w < app->world_count; ++w) {
            if (app->worlds[w].id == found->id) {
                listed = &app->worlds[w];
                break;
            }
        }
        if (listed) {
            listed->health = health;
            continue;
        }
        BgWorldMeta metas[MAX_WORLDS];
        worlds_meta(app, metas);
        char base[WORLD_NAME_MAX];
        snprintf(base, sizeof(base), "World %d", found->id);

        WorldEntry *entry = &app->worlds[app->world_count++];
        entry->id = found->id;
        entry->seed = found->seed;
        entry->dimension = (Dimension)bg_worldscan_realm(found);
        entry->played = found->played;
        entry->health = health;
        snprintf(entry->name, sizeof(entry->name), "%s", base);
        bg_world_unique_name(metas, app->world_count - 1, base, entry->name, sizeof(entry->name));
        ++added;
        if (!found->live) {
            ++from_backups;
        }
    }
    if (added > 0) {
        /* Keep the rebuilt list on disk, so the next launch reads it back with
         * the names it just handed out. */
        worlds_write_index(app);
        fprintf(stderr, "Recovered %d world%s from their saves%s\n", added, added == 1 ? "" : "s",
                from_backups > 0 ? " (some only from backups)" : "");
    }
}

/* Puts the list in the chosen order. The entries themselves move, so every
 * index in the app (the selection, the open world, an armed DELETE) is carried
 * across to the new position rather than being left pointing at another world. */
static void worlds_apply_sort(App *app) {
    if (app->world_count <= 0) {
        return;
    }
    BgWorldMeta metas[MAX_WORLDS];
    worlds_meta(app, metas);
    int order[MAX_WORLDS];
    int moved[MAX_WORLDS];
    if (bg_world_order(metas, app->world_count, app->world_sort, order) != app->world_count) {
        return;
    }
    WorldEntry sorted[MAX_WORLDS];
    for (int i = 0; i < app->world_count; ++i) {
        sorted[i] = app->worlds[order[i]];
        moved[order[i]] = i;
    }
    memcpy(app->worlds, sorted, sizeof(sorted[0]) * (size_t)app->world_count);
    if (app->active_world >= 0 && app->active_world < app->world_count) {
        app->active_world = moved[app->active_world];
    }
    if (app->world_choice >= 0 && app->world_choice < app->world_count) {
        app->world_choice = moved[app->world_choice];
    }
    app->world_delete_confirm = -1;
}

static int worlds_next_id(const App *app) {
    int id = 1;
    for (int i = 0; i < app->world_count; ++i) {
        if (app->worlds[i].id >= id) {
            id = app->worlds[i].id + 1;
        }
    }
    return id;
}

/* Builds before this one kept a single save beside the executable, so adopt
 * it as the first world instead of losing somebody's build. */
static void worlds_import_legacy(App *app) {
    if (app->world_count > 0) {
        return;
    }
    FILE *legacy = fopen(LEGACY_SAVE, "rb");
    if (!legacy) {
        return;
    }
    fclose(legacy);

    char path[96];
    world_save_path(1, path, sizeof(path));
    FILE *existing = fopen(path, "rb");
    if (existing) {
        fclose(existing);
        return;
    }

    if (rename(LEGACY_SAVE, path) != 0) {
        FILE *src = fopen(LEGACY_SAVE, "rb");
        FILE *dst = fopen(path, "wb");
        if (!src || !dst) {
            if (src) {
                fclose(src);
            }
            if (dst) {
                fclose(dst);
            }
            return;
        }
        char buffer[8192];
        size_t read = 0;
        while ((read = fread(buffer, 1, sizeof(buffer), src)) > 0) {
            fwrite(buffer, 1, read, dst);
        }
        fclose(src);
        fclose(dst);
        remove(LEGACY_SAVE);
    }

    WorldEntry *entry = &app->worlds[app->world_count++];
    entry->id = 1;
    snprintf(entry->name, sizeof(entry->name), "Old World");
    entry->seed = 0;
    entry->dimension = BG_UPPERWORLD;
    entry->played = 0;
    entry->health = BG_WORLD_HEALTH_OK;
    worlds_write_index(app);
}

static int active_world_id(const App *app) {
    if (app->active_world < 0 || app->active_world >= app->world_count) {
        return -1;
    }
    return app->worlds[app->active_world].id;
}

/* Writes the realm the player is standing in; the other realm keeps whatever
 * its own file last saw. Returns false when the disk refused the write.
 *
 * A refused save is not fatal: the previous generation is still on disk and
 * the next autosave, focus change or gate tries again. What it must not do is
 * pass silently, so the first refusal of a run is toasted and so is the save
 * that works again. The world list is left describing the files the disk
 * actually holds, rather than the realm and seed the write failed to reach. */
static bool save_active_world(App *app) {
    if (app->active_world < 0 || app->active_world >= app->world_count) {
        return true; /* No world open: nothing was lost. */
    }
    WorldEntry *entry = &app->worlds[app->active_world];
    char path[96];
    world_realm_path(entry->id, app->world.dimension, path, sizeof(path));
    const bool saved = save_world(path, &app->world, &app->player);

    char message[96];
    switch (bg_savestatus_record(&app->save_status, saved)) {
    case BG_SAVE_NOTE_FAILED:
        snprintf(message, sizeof(message),
                 "Could not save %s. Your last save is still on disk.", entry->name);
        set_toast(app, message);
        break;
    case BG_SAVE_NOTE_RECOVERED:
        snprintf(message, sizeof(message), "%s is saving again.", entry->name);
        set_toast(app, message);
        break;
    case BG_SAVE_NOTE_NONE:
        break;
    }
    if (!saved) {
        return false;
    }

    entry->seed = app->world.seed;
    entry->dimension = app->world.dimension;
    worlds_write_index(app);
    return true;
}

/* Erases a world from the list and deletes both of its realm saves. */
static void delete_world(App *app, int index) {
    if (index < 0 || index >= app->world_count) {
        return;
    }
    char name[WORLD_NAME_MAX];
    snprintf(name, sizeof(name), "%s", app->worlds[index].name);

    char path[96];
    for (int realm = 0; realm < REALM_COUNT; ++realm) {
        world_realm_path(app->worlds[index].id, kRealms[realm], path, sizeof(path));
        remove(path);
        /* Erasing a world erases its whole backup chain, not just one file. */
        for (int slot = 0; slot < BG_BACKUP_SLOTS; ++slot) {
            char backup[144];
            if (bg_backup_path(path, slot, backup, sizeof(backup)) == 0) {
                remove(backup);
            }
        }
    }

    for (int i = index; i + 1 < app->world_count; ++i) {
        app->worlds[i] = app->worlds[i + 1];
    }
    app->world_count--;
    if (app->active_world == index) {
        app->active_world = -1;
    } else if (app->active_world > index) {
        app->active_world--;
    }
    if (app->world_choice >= app->world_count) {
        app->world_choice = app->world_count > 0 ? app->world_count - 1 : 0;
    }
    app->world_delete_confirm = -1;
    worlds_write_index(app);
    worlds_apply_sort(app);

    char message[96];
    snprintf(message, sizeof(message), "Erased %s.", name);
    set_toast(app, message);
}

/* ------------------------------------------------------------ world tools */

static bool copy_file_bytes(const char *source, const char *target) {
    FILE *in = fopen(source, "rb");
    if (!in) {
        return false;
    }
    FILE *out = fopen(target, "wb");
    if (!out) {
        fclose(in);
        return false;
    }
    char buffer[8192];
    size_t read = 0;
    bool ok = true;
    while ((read = fread(buffer, 1, sizeof(buffer), in)) > 0) {
        if (fwrite(buffer, 1, read, out) != read) {
            ok = false;
            break;
        }
    }
    fclose(in);
    if (fclose(out) != 0) {
        ok = false;
    }
    return ok;
}

/* Puts the newest readable backup of the selected world back in place. The
 * realm the world was last played in is tried first, then the others, so a
 * restore still works when it was that realm's save that broke. */
static void restore_world_backup(App *app, int index) {
    if (index < 0 || index >= app->world_count) {
        return;
    }
    const int id = app->worlds[index].id;
    const Dimension listed = app->worlds[index].dimension;
    char name[WORLD_NAME_MAX];
    snprintf(name, sizeof(name), "%s", app->worlds[index].name);

    Dimension order[REALM_COUNT];
    int realms = 0;
    order[realms++] = listed;
    for (int i = 0; i < REALM_COUNT; ++i) {
        if (kRealms[i] != listed) {
            order[realms++] = kRealms[i];
        }
    }

    for (int realm = 0; realm < realms; ++realm) {
        char save[96];
        world_realm_path(id, order[realm], save, sizeof(save));
        for (int slot = 0; slot < BG_BACKUP_SLOTS; ++slot) {
            char backup[144];
            if (bg_backup_path(save, slot, backup, sizeof(backup)) != 0) {
                continue;
            }
            if (!save_probe(backup)) {
                continue;
            }
            if (!copy_file_bytes(backup, save)) {
                set_toast(app, "The backup could not be restored.");
                return;
            }
            app->worlds[index].health = BG_WORLD_HEALTH_OK;
            char message[80];
            snprintf(message, sizeof(message), "Restored %s from a backup.", name);
            set_toast(app, message);
            return;
        }
    }
    set_toast(app, "That world has no usable backup.");
}

static void finish_rename(App *app) {
    if (!app->renaming) {
        return;
    }
    app->renaming = false;
    if (app->world_choice < 0 || app->world_choice >= app->world_count ||
        app->rename_text[0] == '\0') {
        return;
    }
    /* Two rows with the same name would be impossible to tell apart, so a clash
     * is refused instead of silently creating a twin. */
    BgWorldMeta metas[MAX_WORLDS];
    worlds_meta(app, metas);
    if (bg_world_find_name(metas, app->world_count, app->rename_text,
                           app->world_choice) >= 0) {
        set_toast(app, "Another world already has that name.");
        return;
    }
    snprintf(app->worlds[app->world_choice].name, WORLD_NAME_MAX, "%s", app->rename_text);
    worlds_write_index(app);
    worlds_apply_sort(app);
    set_toast(app, "World renamed.");
}

static void world_copy(App *app, int index) {
    if (index < 0 || index >= app->world_count) {
        return;
    }
    if (app->world_count >= MAX_WORLDS) {
        set_toast(app, "World list full. Delete one to make room.");
        return;
    }

    const int source_id = app->worlds[index].id;
    const int new_id = worlds_next_id(app);
    int copied = 0;
    for (int realm = 0; realm < REALM_COUNT; ++realm) {
        const Dimension dimension = kRealms[realm];
        char source[96];
        char target[96];
        world_realm_path(source_id, dimension, source, sizeof(source));
        world_realm_path(new_id, dimension, target, sizeof(target));
        FILE *probe = fopen(source, "rb");
        if (!probe) {
            continue;
        }
        fclose(probe);
        if (copy_file_bytes(source, target)) {
            copied++;
        }
    }
    if (copied == 0) {
        set_toast(app, "That world has no save to copy.");
        return;
    }

    WorldEntry *entry = &app->worlds[app->world_count];
    entry->id = new_id;
    /* A copy of a copy must not end up with a name already in the list. */
    char copy_base[WORLD_NAME_MAX];
    char copy_name[WORLD_NAME_MAX];
    snprintf(copy_base, sizeof(copy_base), "%.14s copy", app->worlds[index].name);
    BgWorldMeta metas[MAX_WORLDS];
    worlds_meta(app, metas);
    bg_world_unique_name(metas, app->world_count, copy_base, copy_name, sizeof(copy_name));
    snprintf(entry->name, WORLD_NAME_MAX, "%s", copy_name);
    entry->seed = app->worlds[index].seed;
    entry->dimension = app->worlds[index].dimension;
    entry->played = 0; /* a copy is a new world until it is opened */
    /* Only worlds with a save to copy get here, so the copy is saved. */
    entry->health = BG_WORLD_HEALTH_OK;
    app->world_count++;
    app->world_choice = app->world_count - 1;
    worlds_write_index(app);
    worlds_apply_sort(app);
    set_toast(app, "World copied.");
}

/* One file holding both realms, so a world can leave this machine in one
 * piece and come back as a new slot. */
static void world_export(App *app, int index) {
    if (index < 0 || index >= app->world_count) {
        return;
    }
    char path[96];
    snprintf(path, sizeof(path), "%s/export_%d.bfw", WORLD_DIR, app->worlds[index].id);
    FILE *out = fopen(path, "wb");
    if (!out) {
        set_toast(app, "The export could not be written.");
        return;
    }

    const char magic[8] = { 'B', 'F', 'B', 'U', 'N', 'D', 'L', '2' };
    char name[24] = { 0 };
    snprintf(name, sizeof(name), "%s", app->worlds[index].name);
    const uint64_t seed = app->worlds[index].seed;
    const uint8_t dimension = (uint8_t)app->worlds[index].dimension;
    fwrite(magic, 1, sizeof(magic), out);
    fwrite(name, 1, sizeof(name), out);
    fwrite(&seed, sizeof(seed), 1, out);
    fwrite(&dimension, sizeof(dimension), 1, out);

    for (int realm = 0; realm < REALM_COUNT; ++realm) {
        char realm_path[96];
        world_realm_path(app->worlds[index].id, kRealms[realm], realm_path,
                         sizeof(realm_path));
        FILE *in = fopen(realm_path, "rb");
        const uint8_t present = in ? 1u : 0u;
        fwrite(&present, 1, 1, out);
        if (!in) {
            continue;
        }
        fseek(in, 0, SEEK_END);
        long size = ftell(in);
        fseek(in, 0, SEEK_SET);
        if (size < 0) {
            size = 0;
        }
        const uint32_t length = (uint32_t)size;
        fwrite(&length, sizeof(length), 1, out);
        char buffer[8192];
        size_t read = 0;
        while ((read = fread(buffer, 1, sizeof(buffer), in)) > 0) {
            fwrite(buffer, 1, read, out);
        }
        fclose(in);
    }
    const bool ok = ferror(out) == 0;
    fclose(out);
    if (!ok) {
        remove(path);
        set_toast(app, "The export could not be written.");
        return;
    }
    char message[128];
    snprintf(message, sizeof(message), "Exported to %s", path);
    set_toast(app, message);
}

static bool world_import_bundle(App *app, const char *path) {
    if (app->world_count >= MAX_WORLDS) {
        return false;
    }
    FILE *in = fopen(path, "rb");
    if (!in) {
        return false;
    }

    char magic[8];
    char name[24];
    uint64_t seed = 0;
    uint8_t dimension = 0;
    if (fread(magic, 1, sizeof(magic), in) != sizeof(magic) ||
        (memcmp(magic, "BFBUNDL1", 8) != 0 && memcmp(magic, "BFBUNDL2", 8) != 0) ||
        fread(name, 1, sizeof(name), in) != sizeof(name) ||
        fread(&seed, sizeof(seed), 1, in) != 1 ||
        fread(&dimension, sizeof(dimension), 1, in) != 1) {
        fclose(in);
        return false;
    }
    name[sizeof(name) - 1] = '\0';
    if (dimension > (uint8_t)BG_CINDERHOLD) {
        dimension = (uint8_t)BG_UPPERWORLD;
    }
    /* Older bundles hold two realms; the current format holds all three. */
    const int realm_count = memcmp(magic, "BFBUNDL2", 8) == 0 ? 3 : 2;

    /* Every realm is staged beside its target first, so a bundle that turns
     * out to be truncated leaves nothing half-written behind. */
    const int new_id = worlds_next_id(app);
    char staged[REALM_COUNT][128];
    char final_paths[REALM_COUNT][104];
    int staged_count = 0;
    bool failed = false;

    for (int realm = 0; realm < realm_count; ++realm) {
        uint8_t present = 0;
        if (fread(&present, 1, 1, in) != 1) {
            failed = true;
            break;
        }
        if (!present) {
            continue;
        }
        uint32_t length = 0;
        if (fread(&length, sizeof(length), 1, in) != 1 || length > 200u * 1024u * 1024u) {
            failed = true;
            break;
        }
        world_realm_path(new_id, kRealms[realm], final_paths[staged_count],
                         sizeof(final_paths[staged_count]));
        snprintf(staged[staged_count], sizeof(staged[staged_count]), "%s.tmp",
                 final_paths[staged_count]);
        FILE *out = fopen(staged[staged_count], "wb");
        if (!out) {
            failed = true;
            break;
        }
        char buffer[8192];
        uint32_t remaining = length;
        while (remaining > 0) {
            const size_t want = remaining < sizeof(buffer) ? remaining : sizeof(buffer);
            const size_t got = fread(buffer, 1, want, in);
            if (got == 0) {
                break;
            }
            fwrite(buffer, 1, got, out);
            remaining -= (uint32_t)got;
        }
        const bool short_read = remaining != 0 || ferror(out) != 0;
        if (fclose(out) != 0 || short_read) {
            remove(staged[staged_count]);
            failed = true;
            break;
        }
        staged_count++;
    }
    fclose(in);

    if (failed || staged_count == 0) {
        for (int i = 0; i < staged_count; ++i) {
            remove(staged[i]);
        }
        return false;
    }

    for (int i = 0; i < staged_count; ++i) {
        remove(final_paths[i]);
        if (rename(staged[i], final_paths[i]) != 0) {
            remove(staged[i]);
        }
    }

    WorldEntry *entry = &app->worlds[app->world_count++];
    entry->id = new_id;
    snprintf(entry->name, WORLD_NAME_MAX, "%s", name[0] ? name : "Imported");
    entry->seed = seed;
    entry->dimension = (Dimension)dimension;
    entry->played = 0;
    entry->health = BG_WORLD_HEALTH_OK;
    app->world_choice = app->world_count - 1;
    worlds_write_index(app);
    worlds_apply_sort(app);
    return true;
}

static void world_import_scan(App *app) {
    int imported = 0;
#ifdef _WIN32
    WIN32_FIND_DATAA data;
    HANDLE handle = FindFirstFileA(WORLD_DIR "/*.bfw", &data);
    if (handle == INVALID_HANDLE_VALUE) {
        set_toast(app, "No .bfw exports found.");
        return;
    }
    do {
        char path[160];
        snprintf(path, sizeof(path), "%s/%s", WORLD_DIR, data.cFileName);
        if (world_import_bundle(app, path)) {
            char archived[192];
            snprintf(archived, sizeof(archived), "%s.imported", path);
            remove(archived);
            rename(path, archived);
            imported++;
        }
    } while (imported < MAX_WORLDS && FindNextFileA(handle, &data));
    FindClose(handle);
#else
    DIR *dir = opendir(WORLD_DIR);
    if (!dir) {
        set_toast(app, "No .bfw exports found.");
        return;
    }
    struct dirent *entry = NULL;
    while (imported < MAX_WORLDS && (entry = readdir(dir)) != NULL) {
        const size_t length = strlen(entry->d_name);
        if (length < 5 || strcmp(entry->d_name + length - 4, ".bfw") != 0) {
            continue;
        }
        char path[288];
        snprintf(path, sizeof(path), "%s/%s", WORLD_DIR, entry->d_name);
        if (world_import_bundle(app, path)) {
            char archived[304];
            snprintf(archived, sizeof(archived), "%s.imported", path);
            remove(archived);
            rename(path, archived);
            imported++;
        }
    }
    closedir(dir);
#endif
    char message[96];
    if (imported > 0) {
        snprintf(message, sizeof(message), "Imported %d world%s.", imported,
                 imported == 1 ? "" : "s");
    } else {
        snprintf(message, sizeof(message), "No .bfw exports found.");
    }
    set_toast(app, message);
}

/* Fills the create screen with sensible defaults for the next world. */
static void begin_create(App *app) {
    app->state = STATE_CREATE;
    app->create_choice = 0;
    app->create_dimension = BG_UPPERWORLD;
    snprintf(app->name_text, sizeof(app->name_text), "World %d", app->world_count + 1);
    snprintf(app->seed_text, sizeof(app->seed_text), "%d", 1337 + app->world_count * 101);
}


static void reset_streaming(App *app) {
    app->tracked_count = 0;
    renderer_clear_chunks(&app->renderer);
    /* The queued chunks belong to the world that just left the screen. */
    bg_remesh_clear(&app->remesh);
    bg_streamq_clear(&app->stream_queue);
    /* The slice was learned on a different scene, so it starts full again. */
    bg_governor_reset(&app->governor);
    app->last_cx = 0x7FFFFFF;
    app->last_cz = 0x7FFFFFF;
}

/* Clears everything that belongs to one visit to a world rather than to the
 * world itself: loose items, the stack on the cursor, an open chest and the
 * half-dug block. */
static void reset_transient(App *app) {
    memset(app->drops, 0, sizeof(app->drops));
    app->drop_count = 0;
    app->cursor.item = BG_AIR;
    app->cursor.count = 0;
    app->cursor.damage = 0;
    app->open_chest = -1;
    app->show_inventory = false;
    app->mine_progress = 0.0f;
    app->mine_hint_timer = 0.0f;
    app->toast_timer = 0.0f;
    app->toast[0] = '\0';
    /* A disk that refused the last world gets to be reported again rather than
     * stay quiet from a visit that is over. */
    bg_savestatus_reset(&app->save_status);
}

/* Stands the player just outside a rift's opening, facing the frame. */
static void place_at_rift(App *app, int cx, int cy, int cz, int axis) {
    app->player.vx = app->player.vy = app->player.vz = 0.0f;
    if (axis == 0) {
        app->player.x = (float)cx + 1.5f;
        app->player.z = (float)cz - 2.5f;
        app->player.yaw = 1.5707963f;
    } else {
        app->player.x = (float)cx - 2.5f;
        app->player.z = (float)cz + 1.5f;
        app->player.yaw = 0.0f;
    }
    app->player.y = (float)cy;
    app->player.pitch = 0.0f;
    snap_render_history(app);
}

/* The Cinderhold's gate is fixed in the arena's south wall, so the player
 * always lands just inside the arena facing the middle of it. */
static void place_at_cinder_gate(App *app) {
    app->player.vx = app->player.vy = app->player.vz = 0.0f;
    app->player.x = 0.0f;
    app->player.y = (float)CINDERHOLD_FLOOR;
    app->player.z = (float)CINDERHOLD_ARENA_HALF - 2.5f;
    app->player.yaw = -1.5707963f;
    app->player.pitch = 0.0f;
    snap_render_history(app);
}

/* The pack, the hotbar choice and the health bar are what a realm change
 * carries; where the player stands belongs to the realm being entered. */
static void carry_pack(BgPlayer *to, const BgPlayer *from) {
    memcpy(to->inventory, from->inventory, sizeof(to->inventory));
    to->selected = from->selected;
    to->health = from->health;
    to->hunger = from->hunger;
}

/* Defined beside the meshing helpers, which the grave block needs. */
static void bury_pack(App *app);

/* The world stops for a moment so a death reads as an event rather than a
 * teleport; respawn does the actual recovery when the card expires. */
static void begin_death(App *app) {
    if (app->death_timer > 0.0f || app->player.health > 0) {
        return;
    }
    app->death_timer = DEATH_SECONDS;
    app->show_inventory = false;
    app->open_chest = -1;
    app->mine_progress = 0.0f;
    app->autosave_timer = 0.0f;
    /* The pack stays where the body fell; only the player comes back. */
    bury_pack(app);
    audio_play(BG_SOUND_HURT);
}

static void respawn(App *app) {
    app->death_timer = 0.0f;
    app->player.last_harm = BG_HARM_NONE;
    app->player.last_harm_mob = 0;
    app->player.health = 20;
    app->player.invuln = 1.5f;
    bg_hunger_init(&app->player.hunger);
    app->player.vx = app->player.vy = app->player.vz = 0.0f;
    app->player.fall_distance = 0.0f;
    app->player.drown_timer = 0.0f;
    app->show_inventory = false;
    app->open_chest = -1;
    app->mine_progress = 0.0f;
    /* Anything carried on the cursor goes back in the pack, not into the void. */
    if (app->cursor.count > 0) {
        bg_pickup_give(app->drops, &app->drop_count, &app->player, app->cursor.item,
                       app->cursor.count);
        app->cursor.item = BG_AIR;
        app->cursor.count = 0;
        app->cursor.damage = 0;
    }
    if (app->world.dimension == BG_CINDERHOLD) {
        place_at_cinder_gate(app);
        set_toast(app, "The Cinderhold spits you back to its gate.");
        mobs_clear(&app->mobs);
        reset_streaming(app);
        stream_around_player(app);
        snap_render_history(app);
        return;
    }
    if (app->world.dimension == BG_UNDERWORLD) {
        /* There is no camp in the rift realm, so the player comes to on the spot
         * where they fell instead of being pushed inside solid rock. */
        /* Their own grave now fills the cell they fell in, so step out of it. */
        for (int i = 0; i < 3; ++i) {
            const BlockId feet = world_get_block(&app->world, (int)floorf(app->player.x),
                                                 (int)floorf(app->player.y + 0.5f),
                                                 (int)floorf(app->player.z));
            if (!block_collidable(feet)) {
                break;
            }
            app->player.y += 1.0f;
        }
        set_toast(app, "You come to where you fell.");
        mobs_clear(&app->mobs);
        return;
    }
    int spawn_x = 0;
    int spawn_z = 0;
    world_spawn_site(&app->world, &spawn_x, &spawn_z);
    if (!world_chunk(&app->world, spawn_x / CHUNK_SIZE, 0, spawn_z / CHUNK_SIZE, false)) {
        world_generate_around(&app->world, spawn_x / CHUNK_SIZE, spawn_z / CHUNK_SIZE, 0);
    }
    app->player.x = (float)spawn_x + 0.5f;
    app->player.z = (float)spawn_z + 0.5f;
    app->player.y = (float)world_surface_y(&app->world, spawn_x, spawn_z);
    if (app->player.y < 2.0f) {
        app->player.y = 40.0f;
    }
    app->player.yaw = 1.5707963f;
    app->player.pitch = 0.0f;
    set_toast(app, "You wake at the spawn. Your grave waits where you fell.");
    mobs_clear(&app->mobs);
    reset_streaming(app);
    stream_around_player(app);
    snap_render_history(app);
}

static void set_cursor_captured(GLFWwindow *window, bool captured) {
    glfwSetInputMode(window, GLFW_CURSOR, captured ? GLFW_CURSOR_DISABLED : GLFW_CURSOR_NORMAL);
    g_app.input.mouse_dx = 0;
    g_app.input.mouse_dy = 0;
}

#ifdef BG_ASYNC_CHUNKS
/* Runs on the worker thread: it reads the seed and realm only and writes into
 * the block array it is handed. Nothing here may touch the World, GL or the
 * player. */
static void generate_chunk_offthread(void *user, const BgChunkJob *job, BlockId *out) {
    const App *app = (const App *)user;
    world_generate_chunk_blocks(app->chunk_seed, app->chunk_dimension, job->cx, job->cy,
                                job->cz, out);
}
#endif

static void ensure_column(App *app, int cx, int cz) {
#ifdef BG_ASYNC_CHUNKS
    if (app->chunk_worker) {
        const int rows = dimension_top(app->world.dimension) / CHUNK_SIZE;
        for (int cy = 0; cy < rows; ++cy) {
            if (world_chunk(&app->world, cx, cy, cz, false)) {
                continue;
            }
            BgChunkJob job;
            job.cx = cx;
            job.cy = cy;
            job.cz = cz;
            /* Duplicates already waiting are refused by the queue. */
            chunkworker_submit(app->chunk_worker, job);
        }
        return;
    }
#endif
    if (!world_chunk(&app->world, cx, 0, cz, false)) {
        world_generate_around(&app->world, cx, cz, 0);
    }
}

/* Installs whatever the worker has finished. Lighting and tree decoration stay
 * here, on the main thread, because both read their neighbours. */
static void pump_generated_chunks(App *app) {
#ifdef BG_ASYNC_CHUNKS
    if (!app->chunk_worker) {
        return;
    }
    /* Only a slice of this frame goes to adopting terrain. Taking every ready
     * chunk at once turns one walking step into a visible hitch, so the rest
     * waits for the next frame. */
    const int hz = app->vsync ? 0 : bg_framecap_hz(app->frame_cap);
    const double target = hz > 0 ? 1.0 / (double)hz : 1.0 / 60.0;
    const double limit = bg_governor_limit(&app->governor, target);
    const double start = glfwGetTime();
    BgChunkResult result;
    int adopted = 0;
    while (bg_chunkbudget_allow(glfwGetTime() - start, limit, adopted) &&
           chunkworker_take(app->chunk_worker, &result)) {
        /* Counted even when the chunk is refused, so a run of rejects cannot
         * ignore the budget. */
        ++adopted;
        if (!world_adopt_chunk(&app->world, result.cx, result.cy, result.cz, result.blocks)) {
            continue;
        }
        if (result.cy == 0) {
            const int x0 = result.cx * CHUNK_SIZE;
            const int z0 = result.cz * CHUNK_SIZE;
            world_decorate_region(&app->world, x0, z0, x0 + CHUNK_SIZE - 1,
                                  z0 + CHUNK_SIZE - 1);
        }
    }
#else
    (void)app;
#endif
}

/* Mesh one chunk and hand it to the renderer, replacing its old geometry. */
static void upload_chunk_mesh(App *app, int cx, int cy, int cz) {
    Chunk *chunk = world_chunk(&app->world, cx, cy, cz, false);
    if (!chunk) {
        return;
    }
    BgMesh mesh;
    mesh_chunk(&app->world, chunk, &mesh);
    renderer_upload_chunk(&app->renderer, chunk_key_of(cx, cy, cz), &mesh);
    mesh_free(&mesh);
}

static void mesh_column(App *app, int cx, int cz) {
    const int rows = dimension_top(app->world.dimension) / CHUNK_SIZE;
    for (int cy = 0; cy < rows; ++cy) {
        upload_chunk_mesh(app, cx, cy, cz);
    }
}

static void stream_around_player(App *app) {
    const int cx = (int)floorf(app->player.x) >> 4;
    const int cz = (int)floorf(app->player.z) >> 4;
    bool late_results = false;
#ifdef BG_ASYNC_CHUNKS
    /* A finished chunk still has to be installed and meshed even when the
     * player has not crossed a chunk border. */
    late_results = app->chunk_worker && chunkworker_ready(app->chunk_worker) > 0;
#endif
    if (app->tracked_count > 0 && cx == app->last_cx && cz == app->last_cz &&
        !late_results) {
        return;
    }
    app->last_cx = cx;
    app->last_cz = cz;
#ifdef BG_ASYNC_CHUNKS
    app->chunk_seed = app->world.seed;
    app->chunk_dimension = app->world.dimension;
#endif

    const int radius = app->render_dist;
    const size_t span = (size_t)(radius * 2 + 3);
    if (app->tracked_count + span * span > MAX_TRACKED_COLUMNS) {
        reset_streaming(app);
        app->last_cx = cx;
        app->last_cz = cz;
    }
    /* Nothing is rendered around a ring that was just cleared, so there is no
     * picture to protect and no reason to spread its meshing over frames. */
    const bool fresh_ring = app->tracked_count == 0;

    for (int dz = -radius - 1; dz <= radius + 1; ++dz) {
        for (int dx = -radius - 1; dx <= radius + 1; ++dx) {
            ensure_column(app, cx + dx, cz + dz);
        }
    }

    pump_generated_chunks(app);

    for (int dz = -radius; dz <= radius; ++dz) {
        for (int dx = -radius; dx <= radius; ++dx) {
            const uint64_t key = column_key(cx + dx, cz + dz);
            if (column_tracked(app, key)) {
                continue;
            }
#ifdef BG_ASYNC_CHUNKS
            /* Leave the column untracked until its terrain has arrived, so the
             * next frame meshes it instead of showing an empty hole. */
            if (app->chunk_worker && !world_chunk(&app->world, cx + dx, 0, cz + dz, false)) {
                continue;
            }
#endif
            /* The meshing is the expensive part, so it goes in the queue and
             * the pump below spends only a slice of a frame on it. */
            if (!bg_streamq_add(&app->stream_queue, cx + dx, cz + dz)) {
                /* Nowhere to wait: mesh it now rather than leave a hole. */
                track_column(app, key);
                mesh_column(app, cx + dx, cz + dz);
            }
        }
    }

    if (fresh_ring) {
        stream_drain(app);
    }
}

/* Meshes every queued column at once, for the moments where there is no next
 * frame to spread the work over: a load, a teleport or a new view distance. */
static void stream_drain(App *app) {
    const int pcx = (int)floorf(app->player.x) >> 4;
    const int pcz = (int)floorf(app->player.z) >> 4;
    BgStreamColumn column;
    while (bg_streamq_take_nearest(&app->stream_queue, pcx, pcz, &column)) {
        track_column(app, column_key(column.cx, column.cz));
        mesh_column(app, column.cx, column.cz);
    }
}

/* Meshes the queued columns nearest the player first, inside the same slice of
 * the frame the chunk pumps use. A step across a border therefore costs a few
 * columns rather than the whole ring, and the terrain the player is walking
 * into arrives before the terrain behind them. */
static void pump_stream(App *app) {
    if (bg_streamq_count(&app->stream_queue) <= 0) {
        return;
    }
    const int pcx = (int)floorf(app->player.x) >> 4;
    const int pcz = (int)floorf(app->player.z) >> 4;
    /* What a sprint left behind is no longer on screen. */
    bg_streamq_prune(&app->stream_queue, pcx, pcz, app->render_dist + 1);

    const int hz = app->vsync ? 0 : bg_framecap_hz(app->frame_cap);
    const double target = hz > 0 ? 1.0 / (double)hz : 1.0 / 60.0;
    const double limit = bg_governor_limit(&app->governor, target);
    const double start = glfwGetTime();
    BgStreamColumn column;
    int meshed = 0;
    while (bg_streamq_allow(glfwGetTime() - start, limit, meshed) &&
           bg_streamq_take_nearest(&app->stream_queue, pcx, pcz, &column)) {
        track_column(app, column_key(column.cx, column.cz));
        mesh_column(app, column.cx, column.cz);
        ++meshed;
    }
}

/* Queues one chunk; a full queue meshes it right away rather than leaving the
 * edit invisible. */
static void remesh_chunk(App *app, int cx, int cy, int cz) {
    const BgRemeshKey key = { cx, cy, cz };
    if (bg_remesh_add(&app->remesh, key) == BG_REMESH_FULL) {
        upload_chunk_mesh(app, cx, cy, cz);
    }
}

/* A block only changes faces in its own chunk and the neighbours touching it,
 * which is at most eight chunks rather than a full 3x3x3 sweep. They are
 * queued rather than meshed here, so the edit costs one frame's slice. */
static void remesh_near(App *app, int x, int y, int z) {
    for (int dy = -1; dy <= 1; ++dy) {
        const int by = y + dy;
        if (by < 0 || by >= UNDERWORLD_TOP) {
            continue;
        }
        const int cy = by >> 4;
        for (int dz = -1; dz <= 1; ++dz) {
            const int cz = (z + dz) >> 4;
            for (int dx = -1; dx <= 1; ++dx) {
                remesh_chunk(app, (x + dx) >> 4, cy, cz);
            }
        }
    }
}

/* Spends a slice of this frame on the dirty chunks, oldest first. The first one
 * always goes, so the block just edited shows up in the same frame. */
static void pump_remesh(App *app) {
    if (bg_remesh_count(&app->remesh) <= 0) {
        return;
    }
    const int hz = app->vsync ? 0 : bg_framecap_hz(app->frame_cap);
    const double target = hz > 0 ? 1.0 / (double)hz : 1.0 / 60.0;
    const double limit = bg_governor_limit(&app->governor, target);
    const double start = glfwGetTime();
    BgRemeshKey key;
    int meshed = 0;
    while (bg_remesh_allow(glfwGetTime() - start, limit, meshed) &&
           bg_remesh_take(&app->remesh, &key)) {
        upload_chunk_mesh(app, key.cx, key.cy, key.cz);
        ++meshed;
    }
}

/* The block lookup the grave search walks through. Below the world is bedrock,
 * so a grave at the bottom of a realm still has something to stand on. */
static BlockId grave_block_at(void *user, int x, int y, int z) {
    const World *world = (const World *)user;
    if (y < 0) {
        return BG_BEDROCK;
    }
    return world_get_block(world, x, y, z);
}

/* Death rule: the pack goes into a chest where the player fell. Anything the
 * chest cannot hold is thrown beside it, so a death never deletes an item. */
static void bury_pack(App *app) {
    /* A stack carried on the cursor is part of the pack at the moment of death.
     * It merges into the pack when it fits and is buried on its own otherwise. */
    BgStack extra = app->cursor;
    app->cursor.item = BG_AIR;
    app->cursor.count = 0;
    app->cursor.damage = 0;
    if (extra.count > 0) {
        inventory_add_stack(app->player.inventory, &extra);
    }

    bool carrying = extra.count > 0;
    for (int i = 0; i < INVENTORY_SLOTS && !carrying; ++i) {
        if (app->player.inventory[i].count > 0) {
            carrying = true;
        }
    }
    if (!carrying) {
        return;
    }

    const int death_x = (int)floorf(app->player.x);
    const int death_y = (int)floorf(app->player.y + 0.5f);
    const int death_z = (int)floorf(app->player.z);
    int gx = death_x;
    int gy = death_y;
    int gz = death_z;

    BgContainer *grave = NULL;
    const int top = dimension_top(app->world.dimension) - 1;
    int grave_x = 0, grave_y = 0, grave_z = 0;
    if (bg_grave_site(grave_block_at, &app->world, death_x, death_y, death_z, 0, top,
                      &grave_x, &grave_y, &grave_z)) {
        /* An existing chest — a previous death on the same spot — is the grave,
         * so two packs share one marker instead of stacking chests. */
        if (world_get_block(&app->world, grave_x, grave_y, grave_z) != BG_CHEST) {
            world_set_block(&app->world, grave_x, grave_y, grave_z, BG_CHEST);
        }
        grave = world_container_at(&app->world, grave_x, grave_y, grave_z, true);
        if (grave) {
            bg_grave_fill(app->player.inventory, grave->slots, CHEST_SLOTS);
            if (extra.count > 0) {
                for (int j = 0; j < CHEST_SLOTS; ++j) {
                    if (grave->slots[j].count == 0) {
                        grave->slots[j] = extra;
                        extra.item = BG_AIR;
                        extra.count = 0;
                        extra.damage = 0;
                        break;
                    }
                }
            }
        }
        remesh_near(app, grave_x, grave_y, grave_z);
        gx = grave_x;
        gy = grave_y;
        gz = grave_z;
    }

    /* Whatever the grave could not take lands on the ground beside it, so a
     * death never deletes an item. */
    BgPlayer spot = app->player;
    spot.x = (float)gx + 0.5f;
    spot.y = (float)gy + 0.1f;
    spot.z = (float)gz + 0.5f;
    spot.vx = spot.vy = spot.vz = 0.0f;
    for (int i = 0; i < INVENTORY_SLOTS; ++i) {
        BgStack *slot = &app->player.inventory[i];
        if (slot->count == 0) {
            continue;
        }
        if (world_drop_item(app->drops, &app->drop_count, &spot, slot->item, slot->count)) {
            slot->item = BG_AIR;
            slot->count = 0;
            slot->damage = 0;
        }
    }
    if (extra.count > 0 &&
        world_drop_item(app->drops, &app->drop_count, &spot, extra.item, extra.count)) {
        extra.item = BG_AIR;
        extra.count = 0;
        extra.damage = 0;
    }
}

/* Starts a brand-new world but leaves the generation to update_loading, which
 * spreads it over frames behind a loading screen. */

static void begin_loading(App *app, Dimension dimension) {
    world_clear(&app->world);
    world_set_dimension(&app->world, dimension);
    renderer_set_environment(&app->renderer, dimension);
    player_init(&app->player);
    reset_streaming(app);
    reset_transient(app);

    if (dimension == BG_UPPERWORLD) {
        world_spawn_site(&app->world, &app->loading_center_x, &app->loading_center_z);
    } else {
        app->loading_center_x = 0;
        app->loading_center_z = 0;
    }
    app->loading_dimension = dimension;
    app->loading_radius = app->render_dist + 1;
    const int span = app->loading_radius * 2 + 1;
    app->loading_total = span * span;
    app->loading_cursor = 0;
    app->loading = true;
    app->state = STATE_LOADING;
}

static void update_loading(App *app, GLFWwindow *window) {
    if (!app->loading) {
        return;
    }

    const int span = app->loading_radius * 2 + 1;
    const int cx0 = app->loading_center_x / CHUNK_SIZE - app->loading_radius;
    const int cz0 = app->loading_center_z / CHUNK_SIZE - app->loading_radius;
    int budget = 4;
    while (budget-- > 0 && app->loading_cursor < app->loading_total) {
        const int cx = cx0 + app->loading_cursor % span;
        const int cz = cz0 + app->loading_cursor / span;
        world_generate_around(&app->world, cx, cz, 0);
        app->loading_cursor++;
    }
    if (app->loading_cursor < app->loading_total) {
        return;
    }

    app->loading = false;
    if (app->loading_dimension == BG_UPPERWORLD) {
        app->player.x = (float)app->loading_center_x + 0.5f;
        app->player.z = (float)app->loading_center_z + 0.5f;
        app->player.y = (float)world_surface_y(&app->world, app->loading_center_x,
                                               app->loading_center_z);
        if (app->player.y < 2.0f) {
            app->player.y = 40.0f;
        }
        app->player.yaw = 1.5707963f;
        app->player.pitch = 0.0f;
    } else if (app->loading_dimension == BG_CINDERHOLD) {
        cinderhold_build_arena(&app->world);
        app->world.cinder_open = true;
        place_at_cinder_gate(app);
    } else {
        /* Arriving in the rift realm means the twin gate came along; it is also
         * the only way back out of a world that starts here. */
        int surface = world_surface_y(&app->world, 0, 0);
        if (surface < 2) {
            surface = 60;
        }
        rift_build(&app->world, 0, surface, 0, 0);
        place_at_rift(app, 0, surface, 0, 0);
    }
    snap_render_history(app);
    app->travel_armed = false;
    mobs_clear(&app->mobs);

    stream_around_player(app);
    /* A world exists on disk from the moment it is playable. */
    save_active_world(app);
    app->state = STATE_PLAYING;
    set_cursor_captured(window, true);
}

static void start_new_world(App *app, GLFWwindow *window) {
    (void)window;
    if (app->world_count >= MAX_WORLDS) {
        set_toast(app, "World list full. Delete one to make room.");
        app->state = STATE_WORLDS;
        return;
    }

    const uint64_t typed = (uint64_t)strtoull(app->seed_text, NULL, 10);
    const uint64_t seed = typed ? typed : 1337u;

    WorldEntry *entry = &app->worlds[app->world_count];
    entry->id = worlds_next_id(app);
    snprintf(entry->name, sizeof(entry->name), "%s",
             app->name_text[0] != '\0' ? app->name_text : "New World");
    entry->seed = seed;
    entry->dimension = app->create_dimension;
    entry->played = world_now();
    entry->health = BG_WORLD_HEALTH_OK;
    app->active_world = app->world_count;
    app->world_count++;
    worlds_write_index(app);
    worlds_apply_sort(app);

    world_set_seed(&app->world, seed);
    begin_loading(app, app->create_dimension);
}

static bool load_game(App *app, GLFWwindow *window) {
    if (app->world_choice < 0 || app->world_choice >= app->world_count) {
        return false;
    }

    const int index = app->world_choice;
    const int realm_id = app->worlds[index].id;
    const Dimension listed = app->worlds[index].dimension;
    char name[WORLD_NAME_MAX];
    snprintf(name, sizeof(name), "%s", app->worlds[index].name);

    /* Which backups are readable, per realm. The plan tries the save itself
     * first, then the backups newest first, so a world whose main save was lost
     * still opens from its best surviving copy instead of refusing to load.
     * Another realm may be the only one saved, so it comes after the listed one. */
    unsigned backups[REALM_COUNT] = {0};
    for (int realm = 0; realm < REALM_COUNT; ++realm) {
        char save[96];
        world_realm_path(realm_id, kRealms[realm], save, sizeof(save));
        for (int slot = 0; slot < BG_BACKUP_SLOTS; ++slot) {
            char backup[144];
            if (bg_backup_path(save, slot, backup, sizeof(backup)) == 0 && save_probe(backup)) {
                backups[realm] |= 1u << slot;
            }
        }
    }
    BgLoadCandidate plan[BG_LOADORDER_MAX];
    const int candidates =
        bg_loadorder_plan((int)listed, REALM_COUNT, backups, plan, BG_LOADORDER_MAX);

    bool restored = false;
    bool from_backup = false;
    for (int i = 0; i < candidates && !restored; ++i) {
        char save[96];
        world_realm_path(realm_id, kRealms[plan[i].realm], save, sizeof(save));
        char path[144];
        if (plan[i].backup < 0) {
            snprintf(path, sizeof(path), "%s", save);
        } else if (bg_backup_path(save, plan[i].backup, path, sizeof(path)) != 0) {
            continue;
        }
        if (!load_world(path, &app->world, &app->player) ||
            app->world.dimension != kRealms[plan[i].realm]) {
            continue;
        }
        restored = true;
        if (plan[i].backup >= 0) {
            /* The missing save is where the game keeps writing, so the
             * generation just opened goes back in its place. A failed copy is
             * not fatal: the world is loaded and the next save writes the file. */
            from_backup = true;
            copy_file_bytes(path, save);
        }
    }
    if (!restored) {
        return false;
    }
    if (from_backup) {
        char message[80];
        snprintf(message, sizeof(message), "Opened %s from a backup.", name);
        set_toast(app, message);
    }
    /* Whatever generation it came from, the world opened and will be saved from
     * here, so the list no longer has to warn about it. */
    app->worlds[index].health = BG_WORLD_HEALTH_OK;

    app->active_world = index;
    app->worlds[index].seed = app->world.seed;
    app->worlds[index].dimension = app->world.dimension;
    app->worlds[index].played = world_now();
    worlds_write_index(app);

    renderer_set_environment(&app->renderer, app->world.dimension);
    reset_streaming(app);
    reset_transient(app);
    stream_around_player(app);
    app->travel_armed = false;
    mobs_clear(&app->mobs);
    app->state = STATE_PLAYING;
    set_cursor_captured(window, true);
    return true;
}

static void travel(App *app) {
    const Dimension next = app->world.dimension == BG_UPPERWORLD ? BG_UNDERWORLD : BG_UPPERWORLD;
    const int px = (int)floorf(app->player.x);
    const int py = (int)floorf(app->player.y);
    const int pz = (int)floorf(app->player.z);

    /* The frame is wherever the player is standing in the portal; rebuilding the
     * twin from it keeps both sides of a hand-built rift in the same place. */
    int cx = 0;
    int cy = 0;
    int cz = 0;
    int axis = 0;
    if (!rift_frame_at(&app->world, px, py, pz, &cx, &cy, &cz, &axis) &&
        !rift_frame_at(&app->world, px, py + 1, pz, &cx, &cy, &cz, &axis)) {
        return;
    }

    /* Both realms keep their own save, so the far side is restored instead of
     * being generated over: bases, bridges and tunnels are all still there. */
    const BgPlayer carried = app->player;
    const uint64_t seed = app->world.seed;
    save_active_world(app);

    bool restored = false;
    const int id = active_world_id(app);
    if (id >= 0) {
        char path[96];
        world_realm_path(id, next, path, sizeof(path));
        restored = load_world(path, &app->world, &app->player) &&
                   app->world.dimension == next;
    }
    if (restored) {
        /* Terrain comes from the file, but the pack on your back is the one
         * you just carried through the gate. */
        app->player = carried;
    } else {
        /* A realm is being seen for the first time: keep the quest and the
         * clock, which belong to the world rather than to one side of it. */
        const uint8_t quest = app->world.quest_stage;
        const bool boss = app->world.boss_defeated;
        const float clock = app->world.time_of_day;
        world_clear(&app->world);
        world_set_dimension(&app->world, next);
        world_set_seed(&app->world, seed);
        app->world.quest_stage = quest;
        app->world.boss_defeated = boss;
        app->world.time_of_day = clock;
        world_generate_around(&app->world, cx / CHUNK_SIZE, cz / CHUNK_SIZE,
                              app->render_dist + 1);
    }
    renderer_set_environment(&app->renderer, next);
    reset_streaming(app);
    reset_transient(app);

    rift_build(&app->world, cx, cy, cz, axis);
    place_at_rift(app, cx, cy, cz, axis);
    app->travel_armed = false;
    mobs_clear(&app->mobs);

    stream_around_player(app);
    save_active_world(app);
    set_toast(app, next == BG_UNDERWORLD ? "The Underworld swallows you."
                                        : "You step back into the open.");
}

/* The Emberheart's gate always opens onto the arena's own gate, so a fresh
 * Cinderhold is built around it and a saved one is restored as it was. */
static void travel_to_cinderhold(App *app) {
    const BgPlayer carried = app->player;
    const uint64_t seed = app->world.seed;
    save_active_world(app);

    bool restored = false;
    const int id = active_world_id(app);
    if (id >= 0) {
        char path[96];
        world_realm_path(id, BG_CINDERHOLD, path, sizeof(path));
        restored = load_world(path, &app->world, &app->player) &&
                   app->world.dimension == BG_CINDERHOLD;
    }
    if (restored) {
        carry_pack(&app->player, &carried);
    } else {
        const uint8_t quest = app->world.quest_stage;
        const bool boss = app->world.boss_defeated;
        const float clock = app->world.time_of_day;
        world_clear(&app->world);
        world_set_dimension(&app->world, BG_CINDERHOLD);
        world_set_seed(&app->world, seed);
        app->world.quest_stage = quest;
        app->world.boss_defeated = boss;
        app->world.time_of_day = clock;
        app->world.cinder_open = true;
        world_generate_around(&app->world, 0, 0, app->render_dist + 1);
        cinderhold_build_arena(&app->world);
    }

    renderer_set_environment(&app->renderer, BG_CINDERHOLD);
    reset_streaming(app);
    reset_transient(app);
    place_at_cinder_gate(app);
    app->world.cinder_open = true;
    app->travel_armed = false;
    mobs_clear(&app->mobs);
    stream_around_player(app);
    save_active_world(app);
    set_toast(app, "The Cinderhold closes around you.");
}

/* Stepping back through the arena gate returns to the Underworld, landing
 * beside the frame the Emberheart was struck against. */
/* True when the frame in front of the player already burns with the
 * Emberheart's own fire, which must not be paved over with a rift portal. */
static bool frame_has_cinder_gate(const World *world, int cx, int cy, int cz, int axis) {
    for (int iy = 1; iy <= 3; ++iy) {
        for (int id = 1; id <= 2; ++id) {
            const int bx = axis == 0 ? cx + id : cx;
            const int bz = axis == 0 ? cz : cz + id;
            if (block_cinder_gate(world_get_block(world, bx, cy + iy, bz))) {
                return true;
            }
        }
    }
    return false;
}

static void travel_from_cinderhold(App *app) {
    const BgPlayer carried = app->player;
    const uint64_t seed = app->world.seed;
    const uint8_t quest = app->world.quest_stage;
    const bool boss = app->world.boss_defeated;
    const float clock = app->world.time_of_day;
    save_active_world(app);

    bool restored = false;
    const int id = active_world_id(app);
    if (id >= 0) {
        char path[96];
        world_realm_path(id, BG_UNDERWORLD, path, sizeof(path));
        restored = load_world(path, &app->world, &app->player) &&
                   app->world.dimension == BG_UNDERWORLD;
    }
    if (restored) {
        carry_pack(&app->player, &carried);
        /* The save holds the spot on the gate they left from. */
        int cx = 0;
        int cy = 0;
        int cz = 0;
        int axis = 0;
        const int px = (int)floorf(app->player.x);
        const int py = (int)floorf(app->player.y);
        const int pz = (int)floorf(app->player.z);
        if (rift_frame_at(&app->world, px, py, pz, &cx, &cy, &cz, &axis) ||
            rift_frame_at(&app->world, px, py + 1, pz, &cx, &cy, &cz, &axis)) {
            /* The gate they made is left burning; only an ordinary rift frame
             * is rebuilt, which also clears a landing space beside it. */
            if (!frame_has_cinder_gate(&app->world, cx, cy, cz, axis)) {
                rift_build(&app->world, cx, cy, cz, axis);
            }
            place_at_rift(app, cx, cy, cz, axis);
        }
    } else {
        world_clear(&app->world);
        world_set_dimension(&app->world, BG_UNDERWORLD);
        world_set_seed(&app->world, seed);
        app->world.quest_stage = quest;
        app->world.boss_defeated = boss;
        app->world.time_of_day = clock;
        world_generate_around(&app->world, 0, 0, app->render_dist + 1);
        int surface = world_surface_y(&app->world, 0, 0);
        if (surface < 2) {
            surface = 60;
        }
        rift_build(&app->world, 0, surface, 0, 0);
        place_at_rift(app, 0, surface, 0, 0);
    }

    renderer_set_environment(&app->renderer, BG_UNDERWORLD);
    reset_streaming(app);
    reset_transient(app);
    app->travel_armed = false;
    mobs_clear(&app->mobs);
    stream_around_player(app);
    save_active_world(app);
    set_toast(app, "You step back into the Underworld.");
}

static void save_and_title(App *app, GLFWwindow *window) {
    save_active_world(app);
    app->show_inventory = false;
    app->show_help = false;
    app->open_chest = -1;
    app->mine_progress = 0.0f;
    app->state = STATE_TITLE;
    app->menu_choice = 0;
    set_cursor_captured(window, false);
}

/* ----------------------------------------------------------------- menus */

/* The dirt backdrop the classic menus always use, tinted down a little. */
static void menu_background(BgUi *ui, float width, float height) {
    ui_tile_texture(ui, 0.0f, 0.0f, width, height, 2, 64.0f, 0.74f, 1.0f);
    const float dim[4] = { 0.02f, 0.02f, 0.03f, 0.30f };
    ui_rect(ui, 0.0f, 0.0f, width, height, dim);
}

static void draw_shadowed_centered(BgUi *ui, float cx, float y, float scale, const char *text,
                                   const float color[4]) {
    const float shadow[4] = { 0.05f, 0.05f, 0.06f, 0.92f };
    ui_text_centered(ui, cx + 2.0f, y + 2.0f, scale, text, shadow);
    ui_text_centered(ui, cx, y, scale, text, color);
}

static void draw_logo(BgUi *ui, float cx, float y, float scale) {
    const float shadow[4] = { 0.09f, 0.09f, 0.11f, 1.0f };
    const float bevel[4] = { 0.30f, 0.26f, 0.20f, 1.0f };
    const float face[4] = { 0.95f, 0.93f, 0.88f, 1.0f };
    ui_text_centered(ui, cx + 6.0f, y + 6.0f, scale, "BLOCKFORGE", shadow);
    ui_text_centered(ui, cx + 3.0f, y + 3.0f, scale, "BLOCKFORGE", bevel);
    ui_text_centered(ui, cx, y, scale, "BLOCKFORGE", face);
}

/* Stone-grey button with a bevel, a black outline and a shadowed label. */
static void draw_button(BgUi *ui, float x, float y, float w, float h, float scale,
                        const char *label, bool selected, bool enabled) {
    const float border[4] = { 0.05f, 0.05f, 0.06f, 0.95f };
    ui_rect(ui, x - 3.0f, y - 3.0f, w + 6.0f, h + 6.0f, border);

    const float fill[4] = {
        enabled ? (selected ? 0.48f : 0.33f) : 0.22f,
        enabled ? (selected ? 0.49f : 0.34f) : 0.22f,
        enabled ? (selected ? 0.52f : 0.37f) : 0.24f,
        1.0f
    };
    ui_rect(ui, x, y, w, h, fill);

    const float light[4] = { 0.66f, 0.67f, 0.70f, selected ? 1.0f : 0.60f };
    ui_rect(ui, x, y, w, 3.0f, light);
    ui_rect(ui, x, y, 3.0f, h, light);
    const float dark[4] = { 0.11f, 0.11f, 0.13f, 0.92f };
    ui_rect(ui, x, y + h - 3.0f, w, 3.0f, dark);
    ui_rect(ui, x + w - 3.0f, y, 3.0f, h, dark);

    const float text_y = y + (h - 7.0f * scale) * 0.5f;
    const float text_shadow[4] = { 0.08f, 0.08f, 0.09f, 1.0f };
    ui_text_centered(ui, x + w * 0.5f + 2.0f, text_y + 2.0f, scale, label, text_shadow);
    const float color[4] = {
        enabled ? (selected ? 1.0f : 0.90f) : 0.42f,
        enabled ? (selected ? 0.95f : 0.91f) : 0.43f,
        enabled ? (selected ? 0.60f : 0.92f) : 0.47f,
        1.0f
    };
    ui_text_centered(ui, x + w * 0.5f, text_y, scale, label, color);
}

/* Sunken black field with a light border, as used for text input. */
static void draw_field(BgUi *ui, float x, float y, float w, float h, float scale,
                       const char *label, bool selected) {
    const float back[4] = { 0.0f, 0.0f, 0.0f, 0.78f };
    ui_rect(ui, x, y, w, h, back);
    const float edge[4] = { selected ? 0.88f : 0.36f, selected ? 0.89f : 0.37f,
                            selected ? 0.86f : 0.40f, 1.0f };
    ui_rect(ui, x, y, w, 2.0f, edge);
    ui_rect(ui, x, y + h - 2.0f, w, 2.0f, edge);
    ui_rect(ui, x, y, 2.0f, h, edge);
    ui_rect(ui, x + w - 2.0f, y, 2.0f, h, edge);

    const float text_y = y + (h - 7.0f * scale) * 0.5f;
    const float shadow[4] = { 0.05f, 0.05f, 0.06f, 1.0f };
    ui_text(ui, x + 16.0f, text_y + 2.0f, scale, label, shadow);
    const float color[4] = { 0.93f, 0.93f, 0.90f, 1.0f };
    ui_text(ui, x + 14.0f, text_y, scale, label, color);
}

static void draw_splash(BgUi *ui, float cx, float y, float time) {
    const float bob = sinf(time * 2.8f) * 5.0f;
    const float shadow[4] = { 0.16f, 0.13f, 0.02f, 0.95f };
    const float color[4] = { 1.0f, 0.98f, 0.22f, 1.0f };
    ui_text_centered(ui, cx + 2.0f, y + bob + 2.0f, 2.0f, "Now with rifts!", shadow);
    ui_text_centered(ui, cx, y + bob, 2.0f, "Now with rifts!", color);
}

static void render_title(App *app) {
    BgUi ui;
    memset(&ui, 0, sizeof(ui));

    const float width = (float)app->width;
    const float height = (float)app->height;
    menu_background(&ui, width, height);

    draw_logo(&ui, width * 0.5f, height * 0.10f, 8.0f);
    const float soft[4] = { 0.88f, 0.90f, 0.94f, 0.92f };
    draw_shadowed_centered(&ui, width * 0.5f, height * 0.255f, 2.0f,
                           "TWO REALMS. ONE RIFT.", soft);
    draw_splash(&ui, width * 0.5f + 300.0f, height * 0.185f, app->time);

    const char *labels[4] = { "PLAY", "NEW WORLD", "SETTINGS", "QUIT GAME" };
    for (int i = 0; i < 4; ++i) {
        const UiRect r = title_button_rect(app, i);
        const bool enabled = !(i == 0 && app->world_count == 0);
        draw_button(&ui, r.x, r.y, r.w, r.h, 2.4f, labels[i],
                    app->menu_choice == i && enabled, enabled);
    }

    if (app->world_count > 0) {
        char line[64];
        snprintf(line, sizeof(line), "%d WORLD%s SAVED", app->world_count,
                 app->world_count == 1 ? "" : "S");
        const float count_color[4] = { 0.80f, 0.84f, 0.90f, 0.85f };
        ui_text_centered(&ui, width * 0.5f, height * 0.41f + 4.0f * 54.0f + 10.0f, 1.5f, line,
                         count_color);
    }

    ui_text_centered(&ui, width * 0.5f, height - 40.0f, 1.5f,
                     "WASD MOVE   SPACE JUMP   LMB MINE   RMB BUILD   E INVENTORY   F EAT   Q THROW",
                     soft);

    renderer_draw_ui(&app->renderer, &ui);
    ui_free(&ui);
}

/* A seed sampled into a few flat cells: enough to tell two worlds apart at a
 * glance without reading either save or drawing real terrain in the menu. */
static const float kWorldTones[BG_WORLD_PREVIEW_TONES][3] = {
    { 0.15f, 0.28f, 0.47f }, /* deep water */
    { 0.24f, 0.42f, 0.58f }, /* shallows */
    { 0.60f, 0.56f, 0.34f }, /* sand */
    { 0.30f, 0.47f, 0.24f }, /* grass */
    { 0.19f, 0.33f, 0.21f }, /* forest */
    { 0.58f, 0.60f, 0.63f }  /* stone */
};

static void draw_world_preview(BgUi *ui, const WorldEntry *entry, float x, float y) {
    const float cell = 8.0f;
    for (int gz = 0; gz < BG_WORLD_PREVIEW_H; ++gz) {
        for (int gx = 0; gx < BG_WORLD_PREVIEW_W; ++gx) {
            const int tone = worldmeta_preview_tone(entry->seed, gx, gz);
            const float color[4] = { kWorldTones[tone][0], kWorldTones[tone][1],
                                     kWorldTones[tone][2], 1.0f };
            ui_rect(ui, x + (float)gx * cell, y + (float)gz * cell, cell, cell, color);
        }
    }
}

static void render_worlds(App *app) {
    BgUi ui;
    memset(&ui, 0, sizeof(ui));

    const float width = (float)app->width;
    const float height = (float)app->height;
    menu_background(&ui, width, height);

    draw_logo(&ui, width * 0.5f, height * 0.055f, 5.0f);
    const float title[4] = { 0.98f, 0.90f, 0.62f, 1.0f };
    const float text_color[4] = { 0.92f, 0.94f, 0.98f, 1.0f };
    const float muted[4] = { 0.62f, 0.66f, 0.74f, 1.0f };
    draw_shadowed_centered(&ui, width * 0.5f, height * 0.16f, 3.0f, "SELECT WORLD", title);

    if (app->world_count == 0) {
        draw_shadowed_centered(&ui, width * 0.5f, height * 0.36f, 2.2f, "NO WORLDS YET",
                               text_color);
        ui_text_centered(&ui, width * 0.5f, height * 0.44f, 1.8f,
                         "MAKE ONE AND START BUILDING.", muted);
    }

    worlds_keep_choice_visible(app);
    for (int i = app->world_scroll; i < app->world_count; ++i) {
        if (!worlds_row_shown(app, i)) {
            break;
        }
        const UiRect r = worlds_row_rect(app, i);
        const bool selected = (i == app->world_choice);

        const float border[4] = { 0.05f, 0.05f, 0.06f, 0.95f };
        ui_rect(&ui, r.x - 3.0f, r.y - 3.0f, r.w + 6.0f, r.h + 6.0f, border);
        const float fill[4] = { selected ? 0.44f : 0.30f, selected ? 0.45f : 0.31f,
                                selected ? 0.48f : 0.33f, 1.0f };
        ui_rect(&ui, r.x, r.y, r.w, r.h, fill);
        const float light[4] = { 0.64f, 0.65f, 0.68f, selected ? 1.0f : 0.55f };
        ui_rect(&ui, r.x, r.y, r.w, 2.0f, light);
        ui_rect(&ui, r.x, r.y, 2.0f, r.h, light);
        const float dark[4] = { 0.11f, 0.11f, 0.13f, 0.90f };
        ui_rect(&ui, r.x, r.y + r.h - 2.0f, r.w, 2.0f, dark);
        ui_rect(&ui, r.x + r.w - 2.0f, r.y, 2.0f, r.h, dark);

        char seed[48];
        if (app->worlds[i].seed != 0) {
            snprintf(seed, sizeof(seed), "SEED %llu",
                     (unsigned long long)app->worlds[i].seed);
        } else {
            snprintf(seed, sizeof(seed), "SEED UNKNOWN");
        }
        draw_world_preview(&ui, &app->worlds[i], r.x + 18.0f, r.y + 9.0f);

        const float name_shadow[4] = { 0.06f, 0.06f, 0.07f, 0.92f };
        ui_text(&ui, r.x + 70.0f, r.y + 10.0f, 2.0f, app->worlds[i].name, name_shadow);
        ui_text(&ui, r.x + 68.0f, r.y + 8.0f, 2.0f, app->worlds[i].name,
                selected ? title : text_color);

        if (app->worlds[i].health[0] != '\0') {
            /* A world running on backups, or on nothing readable, says so where
             * the play time would be: that is why it opens older terrain or does
             * not open at all, and the player should not have to guess. */
            const float warn[4] = { 0.98f, 0.78f, 0.42f, 1.0f };
            ui_text(&ui, r.x + 68.0f, r.y + 26.0f, 1.3f, app->worlds[i].health, warn);
        } else {
            char ago[32];
            char played_line[64];
            if (app->worlds[i].played == 0) {
                snprintf(played_line, sizeof(played_line), "NEVER PLAYED");
            } else {
                worldmeta_ago(app->worlds[i].played, world_now(), ago, sizeof(ago));
                snprintf(played_line, sizeof(played_line), "PLAYED %s", ago);
            }
            ui_text(&ui, r.x + 68.0f, r.y + 26.0f, 1.3f, played_line,
                    selected ? text_color : muted);
        }

        ui_text(&ui, r.x + r.w - 86.0f - ui_text_width(seed, 1.5f), r.y + 9.0f, 1.5f, seed,
                muted);

        /* First click arms the button, the second one erases the world. */
        const UiRect del = worlds_delete_rect(app, i);
        const bool armed = (app->world_delete_confirm == i);
        const float del_back[4] = { armed ? 0.62f : 0.22f, armed ? 0.15f : 0.23f,
                                    armed ? 0.16f : 0.26f, 1.0f };
        ui_rect(&ui, del.x, del.y, del.w, del.h, del_back);
        const float del_edge[4] = { armed ? 0.98f : 0.52f, armed ? 0.44f : 0.54f,
                                    armed ? 0.40f : 0.58f, 1.0f };
        ui_rect(&ui, del.x, del.y, del.w, 2.0f, del_edge);
        ui_rect(&ui, del.x, del.y + del.h - 2.0f, del.w, 2.0f, del_edge);
        const float del_text[4] = { armed ? 1.0f : 0.84f, armed ? 0.64f : 0.86f,
                                    armed ? 0.60f : 0.90f, 1.0f };
        ui_text_centered(&ui, del.x + del.w * 0.5f, del.y + (del.h - 7.0f * 1.4f) * 0.5f, 1.4f,
                         armed ? "SURE?" : "DELETE", del_text);
    }

    for (int i = 0; i < 3; ++i) {
        const UiRect r = worlds_button_rect(app, i);
        draw_button(&ui, r.x, r.y, r.w, r.h, 2.0f,
                    i == 0 ? "NEW WORLD" : (i == 1 ? "IMPORT .BFW" : "BACK"), false, true);
    }

    if (app->renaming) {
        char line[64];
        snprintf(line, sizeof(line), "NAME  %s_", app->rename_text);
        const UiRect field = create_field_rect(app, 0);
        draw_field(&ui, field.x, field.y, field.w, field.h, 2.0f, line, true);
    }

    ui_text_centered(&ui, width * 0.5f, height - 52.0f, 1.5f,
                     "CLICK A WORLD TO PLAY IT   DELETE ERASES IT (TWO CLICKS)   "
                     "B RESTORES ITS LATEST BACKUP",
                     muted);
    char sort_line[48];
    snprintf(sort_line, sizeof(sort_line), "ORDER: %s", bg_world_sort_name(app->world_sort));
    const float sort_x = width - ui_text_width(sort_line, 1.5f) - 24.0f;
    ui_text(&ui, sort_x, height * 0.16f, 1.5f, sort_line, muted);

    /* Which rows the window shows, so a list longer than the screen says so. */
    char range_line[32];
    if (bg_scrollwindow_label(app->world_scroll, app->world_count,
                              worlds_visible_rows(app), range_line,
                              sizeof(range_line))[0] != '\0') {
        const float range_x = width - ui_text_width(range_line, 1.4f) - 24.0f;
        ui_text(&ui, range_x, height * 0.16f + 22.0f, 1.4f, range_line, muted);
    }

    ui_text_centered(&ui, width * 0.5f, height - 30.0f, 1.5f,
                     "N RENAME   C COPY   X EXPORT .BFW   B RESTORE   I IMPORT   "
                     "O ORDER   ESC BACK",
                     muted);

    if (app->toast_timer > 0.0f) {
        ui_text_centered(&ui, width * 0.5f, height - 78.0f, 1.7f, app->toast, title);
    }

    renderer_draw_ui(&app->renderer, &ui);
    ui_free(&ui);
}

static void render_create(App *app) {
    BgUi ui;
    memset(&ui, 0, sizeof(ui));

    const float width = (float)app->width;
    const float height = (float)app->height;
    menu_background(&ui, width, height);

    draw_logo(&ui, width * 0.5f, height * 0.045f, 4.5f);
    const float title[4] = { 0.98f, 0.90f, 0.62f, 1.0f };
    draw_shadowed_centered(&ui, width * 0.5f, height * 0.165f, 2.8f, "NEW WORLD", title);

    char name_line[64];
    snprintf(name_line, sizeof(name_line), "NAME  %s%s", app->name_text,
             app->create_choice == 0 ? "_" : "");
    const UiRect name_field = create_field_rect(app, 0);
    draw_field(&ui, name_field.x, name_field.y, name_field.w, name_field.h, 2.0f, name_line,
               app->create_choice == 0);

    char seed_line[64];
    snprintf(seed_line, sizeof(seed_line), "SEED  %s%s", app->seed_text,
             app->create_choice == 1 ? "_" : "");
    const UiRect seed_field = create_field_rect(app, 1);
    draw_field(&ui, seed_field.x, seed_field.y, seed_field.w, seed_field.h, 2.0f, seed_line,
               app->create_choice == 1);

    char realm_line[64];
    snprintf(realm_line, sizeof(realm_line), "REALM  %s%s%s",
             app->create_choice == 2 ? "< " : "",
             app->create_dimension == BG_UPPERWORLD ? "UPPERWORLD" : "UNDERWORLD",
             app->create_choice == 2 ? " >" : "");
    const UiRect realm_field = create_field_rect(app, 2);
    draw_field(&ui, realm_field.x, realm_field.y, realm_field.w, realm_field.h, 2.0f,
               realm_line, app->create_choice == 2);

    const UiRect button = create_button_rect(app);
    draw_button(&ui, button.x, button.y, button.w, button.h, 2.4f, "CREATE WORLD",
                app->create_choice == 3, true);

    const float hint[4] = { 0.82f, 0.84f, 0.88f, 0.85f };
    ui_text_centered(&ui, width * 0.5f, height * 0.80f, 1.6f,
                     "TYPE A NAME AND SEED   LEFT/RIGHT CHANGES REALM   ENTER CREATES   ESC BACK",
                     hint);

    renderer_draw_ui(&app->renderer, &ui);
    ui_free(&ui);
}

/* ------------------------------------------------------- controls panel */

/* The panel takes the middle of the screen; the row count follows from how
 * much of it is left once the header and the footer have their space. */
static float help_panel_height(const App *app) {
    return (float)app->height * 0.60f;
}

static int help_rows_per_column(const App *app) {
    return bg_help_rows_per_column((int)help_panel_height(app) - 104);
}

static int help_row_count(const App *app) {
    BgHelpRow rows[BG_HELP_MAX_ROWS];
    return bg_help_rows(&app->bindings, rows, BG_HELP_MAX_ROWS);
}

static int help_page_count(const App *app) {
    return bg_help_pages(help_row_count(app), help_rows_per_column(app));
}

/* Two columns of label and current key, built from the live bindings so a key
 * the player changed in Settings shows up here without another table to keep
 * in step. */
static void render_help_panel(BgUi *ui, App *app, float width, float height) {
    BgHelpRow rows[BG_HELP_MAX_ROWS];
    const int count = bg_help_rows(&app->bindings, rows, BG_HELP_MAX_ROWS);
    const int per_column = help_rows_per_column(app);
    const int pages = bg_help_pages(count, per_column);
    const int page = bg_help_clamp_page(app->help_page, pages);
    const int page_rows = bg_help_page_rows(per_column);

    float panel_w = width - 120.0f;
    if (panel_w > 760.0f) {
        panel_w = 760.0f;
    }
    if (panel_w < 320.0f) {
        panel_w = 320.0f;
    }
    const float x = (width - panel_w) * 0.5f;
    const float y = height * 0.20f;
    const float h = help_panel_height(app);

    const float frame[4] = { 0.04f, 0.04f, 0.05f, 0.96f };
    const float fill[4] = { 0.16f, 0.17f, 0.20f, 1.0f };
    const float rule[4] = { 0.42f, 0.44f, 0.50f, 0.85f };
    const float title_color[4] = { 0.98f, 0.90f, 0.62f, 1.0f };
    const float text_color[4] = { 0.92f, 0.94f, 0.98f, 1.0f };
    const float muted[4] = { 0.68f, 0.71f, 0.78f, 1.0f };

    ui_rect(ui, x - 3.0f, y - 3.0f, panel_w + 6.0f, h + 6.0f, frame);
    ui_rect(ui, x, y, panel_w, h, fill);
    ui_text(ui, x + 24.0f, y + 12.0f, 2.4f, "CONTROLS", title_color);
    if (pages > 1) {
        char indicator[24];
        snprintf(indicator, sizeof(indicator), "PAGE %d / %d", page + 1, pages);
        ui_text(ui, x + panel_w - 24.0f - ui_text_width(indicator, 1.4f), y + 18.0f, 1.4f,
                indicator, muted);
    }
    ui_rect(ui, x + 20.0f, y + 44.0f, panel_w - 40.0f, 2.0f, rule);

    const float column_w = panel_w / (float)BG_HELP_COLUMNS;
    const float scale = 1.6f;
    for (int i = 0; i < page_rows; ++i) {
        const int index = page * page_rows + i;
        if (index >= count) {
            break;
        }
        const int column = bg_help_row_column(index, per_column);
        const int line = bg_help_row_line(index, per_column);
        const float row_x = x + 20.0f + (float)column * column_w;
        const float row_y = y + 60.0f + (float)line * (float)BG_HELP_PITCH;
        ui_text(ui, row_x, row_y, scale, rows[index].label, text_color);
        /* The pad button sits at the far right in the muted colour, with the key
         * to its left, so a pad player can read both without a third column. */
        float right = row_x + column_w - 40.0f;
        const float pad_scale = 1.3f;
        if (rows[index].pad[0] != '\0') {
            const float pad_w = ui_text_width(rows[index].pad, pad_scale);
            ui_text(ui, right - pad_w, row_y + 2.0f, pad_scale, rows[index].pad, muted);
            right -= pad_w + 10.0f;
        }
        ui_text(ui, right - ui_text_width(rows[index].key, scale), row_y, scale,
                rows[index].key, title_color);
    }

    ui_text_centered(ui, width * 0.5f, y + h - 26.0f, 1.4f,
                     pages > 1 ? "LEFT / RIGHT PAGES   H OR ESC CLOSES" : "H OR ESC CLOSES",
                     muted);
}

static void render_pause(App *app) {
    BgUi ui;
    memset(&ui, 0, sizeof(ui));

    const float width = (float)app->width;
    const float height = (float)app->height;
    const float dim[4] = { 0.02f, 0.02f, 0.03f, 0.62f };
    ui_rect(&ui, 0.0f, 0.0f, width, height, dim);

    const float title[4] = { 0.98f, 0.92f, 0.72f, 1.0f };
    draw_shadowed_centered(&ui, width * 0.5f, height * 0.14f, 5.0f, "GAME PAUSED", title);

    if (app->show_help) {
        render_help_panel(&ui, app, width, height);
    } else {
        const char *labels[4] = { "BACK TO GAME", "SAVE AND QUIT TO TITLE", "SETTINGS",
                                  "QUIT TO DESKTOP" };
        for (int i = 0; i < 4; ++i) {
            const UiRect r = pause_button_rect(app, i);
            draw_button(&ui, r.x, r.y, r.w, r.h, 2.4f, labels[i], i == app->pause_choice, true);
        }

        char where[128];
        snprintf(where, sizeof(where), "%s   X %.1f   Y %.1f   Z %.1f",
                 dimension_name(app->world.dimension), app->player.x, app->player.y,
                 app->player.z);
        const float soft[4] = { 0.78f, 0.82f, 0.90f, 0.85f };
        ui_text_centered(&ui, width * 0.5f, height - 52.0f, 1.6f, where, soft);
        ui_text_centered(&ui, width * 0.5f, height - 30.0f, 1.5f,
                         "H SHOWS ALL CONTROLS   ESC RESUMES", soft);
    }

    renderer_draw_ui(&app->renderer, &ui);
    ui_free(&ui);
}

static void render_settings(App *app) {
    BgUi ui;
    memset(&ui, 0, sizeof(ui));

    const float width = (float)app->width;
    const float height = (float)app->height;
    menu_background(&ui, width, height);

    const float title[4] = { 0.98f, 0.90f, 0.62f, 1.0f };
    const float text_color[4] = { 0.92f, 0.94f, 0.98f, 1.0f };
    const float muted[4] = { 0.62f, 0.66f, 0.74f, 1.0f };
    draw_shadowed_centered(&ui, width * 0.5f, height * 0.13f, 4.0f, "SETTINGS", title);

    char values[SETTINGS_VALUE_ROWS][40];
    snprintf(values[0], sizeof(values[0]), "%.4f", (double)app->sensitivity);
    snprintf(values[1], sizeof(values[1]), "%d DEGREES", (int)(app->fov * 57.2958f + 0.5f));
    snprintf(values[2], sizeof(values[2]), "%d CHUNKS", app->render_dist);
    if (app->pack_choice > 0 && app->pack_choice <= app->pack_count) {
        snprintf(values[3], sizeof(values[3]), "%.20s", app->packs[app->pack_choice - 1]);
    } else {
        snprintf(values[3], sizeof(values[3]), "AUTO");
    }
    snprintf(values[4], sizeof(values[4]), "%s", bg_windowsize_label(app->window_slot));
    snprintf(values[5], sizeof(values[5]), "%s", bg_uiscale_label(app->ui_scale_slot));
    snprintf(values[6], sizeof(values[6]), "%s", app->invert_y ? "ON" : "OFF");
    snprintf(values[7], sizeof(values[7]), "%s", app->fullscreen ? "ON" : "OFF");
    snprintf(values[8], sizeof(values[8]), "%s", app->vsync ? "ON" : "OFF");
    snprintf(values[9], sizeof(values[9]), "%s", bg_framecap_label(app->frame_cap));
    for (int i = 0; i < BG_COMFORT_COUNT; ++i) {
        snprintf(values[10 + i], sizeof(values[10 + i]), "%s",
                 bg_comfort_get(&app->comfort, i) ? "ON" : "OFF");
    }
    bg_brightness_label(app->brightness_step, values[13], sizeof(values[13]));
    bg_volume_label(app->volume_step, values[14], sizeof(values[14]));
    snprintf(values[15], sizeof(values[15]), "%s", app->muted ? "ON" : "OFF");
    const char *labels[SETTINGS_VALUE_ROWS] = {
        "MOUSE SENSITIVITY", "FIELD OF VIEW", "RENDER DISTANCE", "TEXTURE PACK",
        "WINDOW SIZE", "INTERFACE SCALE", "INVERT LOOK", "FULLSCREEN", "VSYNC",
        "FRAME CAP (WITHOUT VSYNC)", "VIEW BOB", "SCREEN SHAKE", "HURT FLASH",
        "BRIGHTNESS", "VOLUME", "MUTE SOUND"
    };

    const int rows = settings_row_count();
    const float pitch = settings_row_pitch(app);
    const float scale = pitch < 32.0f ? 1.7f : 2.0f;
    for (int i = 0; i < rows; ++i) {
        const UiRect r = settings_row_rect(app, i);
        const bool selected = (i == app->settings_choice);
        const float border[4] = { 0.05f, 0.05f, 0.06f, 0.95f };
        ui_rect(&ui, r.x - 3.0f, r.y - 3.0f, r.w + 6.0f, r.h + 6.0f, border);
        const float fill[4] = { selected ? 0.40f : 0.26f, selected ? 0.41f : 0.27f,
                                selected ? 0.45f : 0.29f, 1.0f };
        ui_rect(&ui, r.x, r.y, r.w, r.h, fill);
        const float text_y = r.y + (r.h - 12.0f) * 0.5f;

        if (i < SETTINGS_VALUE_ROWS) {
            ui_text(&ui, r.x + 18.0f, text_y, scale, labels[i],
                    selected ? title : text_color);
            /* The value sits in the gap left of the -/+ steppers. */
            ui_text(&ui, r.x + r.w - 118.0f - ui_text_width(values[i], 1.8f), text_y, 1.8f,
                    values[i], selected ? text_color : muted);

            const UiRect minus = settings_step_rect(app, i, false);
            const UiRect plus = settings_step_rect(app, i, true);
            draw_button(&ui, minus.x, minus.y, minus.w, minus.h, 1.8f, "-", false, true);
            draw_button(&ui, plus.x, plus.y, plus.w, plus.h, 1.8f, "+", false, true);
        } else {
            const int action = i - SETTINGS_VALUE_ROWS;
            const bool waiting = app->rebind_action == action;
            char key_name[24];
            bindings_key_name(bindings_key(&app->bindings, action), key_name, sizeof(key_name));
            ui_text(&ui, r.x + 18.0f, text_y, scale, bindings_action_name(action),
                    selected ? title : text_color);
            const char *shown = waiting ? "PRESS A KEY..." : key_name;
            ui_text(&ui, r.x + r.w - 24.0f - ui_text_width(shown, 1.8f), text_y, 1.8f,
                    shown, waiting ? title : (selected ? text_color : muted));
        }
    }

    ui_text_centered(&ui, width * 0.5f, height - 64.0f, 1.6f,
                     "UP/DOWN SELECTS   LEFT/RIGHT CHANGES   ENTER REBINDS A KEY", muted);
    ui_text_centered(&ui, width * 0.5f, height - 42.0f, 1.6f,
                     "BACKSPACE RESETS ONE   ESC SAVES AND GOES BACK", muted);
    if (app->toast_timer > 0.0f) {
        ui_text_centered(&ui, width * 0.5f, height - 92.0f, 1.6f, app->toast, title);
    }

    renderer_draw_ui(&app->renderer, &ui);
    ui_free(&ui);
}

static void render_ending(App *app) {
    BgUi ui;
    memset(&ui, 0, sizeof(ui));

    const float width = (float)app->width;
    const float height = (float)app->height;
    const float dim[4] = { 0.02f, 0.01f, 0.01f, 0.86f };
    ui_rect(&ui, 0.0f, 0.0f, width, height, dim);

    const float glow[4] = { 1.0f, 0.78f, 0.34f, 0.22f };
    ui_rect(&ui, width * 0.5f - 300.0f, height * 0.26f, 600.0f, 4.0f, glow);
    ui_rect(&ui, width * 0.5f - 300.0f, height * 0.26f + 200.0f, 600.0f, 4.0f, glow);

    const float title[4] = { 1.0f, 0.86f, 0.42f, 1.0f };
    draw_shadowed_centered(&ui, width * 0.5f, height * 0.30f, 5.0f, "THE EMBERHEART IS YOURS", title);
    const float soft[4] = { 0.90f, 0.90f, 0.94f, 0.95f };
    draw_shadowed_centered(&ui, width * 0.5f, height * 0.42f, 2.2f,
                           "THE CINDER ALPHA HAS FALLEN AND BOTH REALMS REMEMBER YOU.", soft);
    ui_text_centered(&ui, width * 0.5f, height * 0.455f, 1.5f,
                     "STRIKE THE EMBERHEART ON A RIFT FRAME BELOW TO OPEN THE CINDERHOLD.",
                     title);

    char stats[128];
    snprintf(stats, sizeof(stats), "%s   %d CHUNKS        SEED %llu",
             dimension_name(app->world.dimension), (int)app->world.count,
             (unsigned long long)app->world.seed);
    ui_text_centered(&ui, width * 0.5f, height * 0.50f, 1.8f, stats, soft);
    ui_text_centered(&ui, width * 0.5f, height * 0.58f, 1.8f,
                     "KEEP BUILDING AS LONG AS YOU LIKE. PRESS ENTER.", title);

    renderer_draw_ui(&app->renderer, &ui);
    ui_free(&ui);
}

static void render_debug(App *app) {
    BgUi ui;
    memset(&ui, 0, sizeof(ui));

    const uint8_t light = world_light_at(&app->world, (int)floorf(app->player.x),
                                         (int)floorf(app->player.y + 1.0f),
                                         (int)floorf(app->player.z));
    char lines[5][128];
    snprintf(lines[0], sizeof(lines[0]), "%.0f FPS   %d DRAW CALLS",
             app->fps > 0.0f ? 1.0f / app->fps : 0.0f, app->renderer.draw_calls);
    framestats_label(&app->frame_stats, lines[4], sizeof(lines[4]));
    char wet[32];
    wet[0] = '\0';
    if (app->player.water_depth > 0) {
        snprintf(wet, sizeof(wet), "  WATER %d", (int)app->player.water_depth);
    }
    snprintf(lines[1], sizeof(lines[1]), "X %.1f  Y %.1f  Z %.1f  %s%s", app->player.x,
             app->player.y, app->player.z, dimension_name(app->world.dimension), wet);
    snprintf(lines[2], sizeof(lines[2]), "%d CHUNKS LOADED   LIGHT %d/%d",
             (int)app->world.count, light >> 4, light & 15);
    snprintf(lines[3], sizeof(lines[3]), "%d MOBS  %d DROPS  FOOD %.0f/20  SEED %llu",
             app->mobs.count, app->drop_count, app->player.hunger.level,
             (unsigned long long)app->world.seed);

    char objective[128];
    if (app->world.dimension == BG_CINDERHOLD) {
        snprintf(objective, sizeof(objective), "%s",
                 app->world.cinder_boss_defeated
                     ? "THE CINDERHOLD  -  THE SOVEREIGN FALLS"
                     : "THE CINDERHOLD  -  SLAY THE CINDER SOVEREIGN");
    } else {
        quest_objective(app, objective, sizeof(objective));
    }

    const float back[4] = { 0.02f, 0.02f, 0.03f, 0.62f };
    ui_rect(&ui, 10.0f, 10.0f, 470.0f, 149.0f, back);
    const float text_color[4] = { 0.86f, 0.94f, 0.86f, 1.0f };
    for (int i = 0; i < 5; ++i) {
        ui_text(&ui, 20.0f, 20.0f + (float)i * 17.0f, 1.6f, lines[i], text_color);
    }
    const float quest_color[4] = { 0.96f, 0.82f, 0.42f, 1.0f };
    ui_text(&ui, 20.0f, 109.0f, 1.5f, objective, quest_color);
    ui_text(&ui, 20.0f, 129.0f, 1.4f, "F3 HIDES THIS OVERLAY",
            (float[4]){ 0.60f, 0.66f, 0.62f, 1.0f });

    renderer_draw_ui(&app->renderer, &ui);
    ui_free(&ui);
}

static void upper_copy(char *out, size_t size, const char *in) {
    size_t i = 0;
    for (; in[i] != '\0' && i + 1 < size; ++i) {
        const char c = in[i];
        out[i] = (c >= 'a' && c <= 'z') ? (char)(c - 'a' + 'A') : c;
    }
    out[i] = '\0';
}

/* Names what actually took the player's health, rather than only the realm. */
static void death_cause_text(const BgPlayer *player, char *out, size_t size) {
    switch ((BgHarm)player->last_harm) {
        case BG_HARM_FALL:
            snprintf(out, size, "THE FALL BROKE YOU");
            break;
        case BG_HARM_DROWN:
            snprintf(out, size, "THE WATER TOOK YOU");
            break;
        case BG_HARM_STARVE:
            snprintf(out, size, "HUNGER HOLLOWED YOU OUT");
            break;
        case BG_HARM_MOB: {
            char name[48];
            upper_copy(name, sizeof(name), mob_name((MobType)player->last_harm_mob));
            snprintf(out, size, "SLAIN BY THE %s", name);
            break;
        }
        default:
            snprintf(out, size, "YOU DID NOT COME BACK");
            break;
    }
}

static void render_death(App *app) {
    BgUi ui;
    memset(&ui, 0, sizeof(ui));
    const float width = (float)app->width;
    const float height = (float)app->height;

    const float dim[4] = { 0.10f, 0.02f, 0.02f, 0.58f };
    ui_rect(&ui, 0.0f, 0.0f, width, height, dim);

    const float title[4] = { 0.94f, 0.28f, 0.22f, 1.0f };
    const float soft[4] = { 0.88f, 0.84f, 0.82f, 0.92f };
    draw_shadowed_centered(&ui, width * 0.5f, height * 0.38f, 6.0f, "YOU DIED", title);

    char cause[64];
    death_cause_text(&app->player, cause, sizeof(cause));
    ui_text_centered(&ui, width * 0.5f, height * 0.50f, 2.2f, cause, soft);

    char realm[64];
    char realm_name[32];
    upper_copy(realm_name, sizeof(realm_name), dimension_name(app->world.dimension));
    snprintf(realm, sizeof(realm), "IN THE %s", realm_name);
    ui_text_centered(&ui, width * 0.5f, height * 0.545f, 1.5f, realm, soft);

    char note[96];
    snprintf(note, sizeof(note), "YOUR PACK WAITS IN A GRAVE WHERE YOU FELL");
    ui_text_centered(&ui, width * 0.5f, height * 0.57f, 1.4f, note, soft);

    char waking[64];
    snprintf(waking, sizeof(waking), "YOU WAKE IN %d", (int)(app->death_timer + 0.99f));
    ui_text_centered(&ui, width * 0.5f, height * 0.60f, 1.4f, waking, soft);

    renderer_draw_ui(&app->renderer, &ui);
    ui_free(&ui);
}

/* The bearing strip: which way the nearest rift or gate lies, how far, and
 * which way to turn. Nothing is drawn until one is in range. */
static void render_compass(App *app) {
    char line[96];
    float nearest = -1.0f;

    if (app->landmark.kind != BG_LANDMARK_NONE) {
        const bool gate = app->landmark.kind == BG_LANDMARK_CINDER_GATE;
        if (app->landmark.distance < 2.0f) {
            snprintf(line, sizeof(line), "%s HERE", gate ? "GATE" : "RIFT");
        } else {
            char side[32];
            landmark_bearing_text(landmark_relative_bearing(&app->player, &app->landmark),
                                  side, sizeof(side));
            snprintf(line, sizeof(line), "%s  %dM  %s", gate ? "GATE" : "RIFT",
                     (int)(app->landmark.distance + 0.5f), side);
        }
        nearest = app->landmark.distance;
    }

    /* A hunting boss is the nearest thing worth finding, so it wins when it
     * is closer than any way through. */
    float mob_distance = 0.0f;
    const int mob = mobs_nearest_hostile(&app->mobs, app->player.x, app->player.z,
                                         &mob_distance);
    if (mob >= 0 && mob_distance <= 120.0f && (nearest < 0.0f || mob_distance < nearest)) {
        char side[32];
        char name[40];
        landmark_bearing_text(bearing_to_point(app->player.x, app->player.z,
                                               app->player.yaw, app->mobs.mobs[mob].x,
                                               app->mobs.mobs[mob].z),
                              side, sizeof(side));
        upper_copy(name, sizeof(name), mob_name((MobType)app->mobs.mobs[mob].type));
        snprintf(line, sizeof(line), "%s  %dM  %s", name, (int)(mob_distance + 0.5f), side);
        nearest = mob_distance;
    }

    if (nearest < 0.0f) {
        return;
    }

    BgUi ui;
    memset(&ui, 0, sizeof(ui));
    const float color[4] = { 0.86f, 0.94f, 1.0f, 0.92f };
    const float shadow[4] = { 0.05f, 0.06f, 0.08f, 0.88f };
    const float x = (float)app->width - ui_text_width(line, 1.5f) - 20.0f;
    ui_text(&ui, x + 1.0f, 93.0f, 1.5f, line, shadow);
    ui_text(&ui, x, 92.0f, 1.5f, line, color);
    renderer_draw_ui(&app->renderer, &ui);
    ui_free(&ui);
}

/* A red edge that grows as health runs low, drawn under the HUD so the hearts
 * stay readable. Switched off, or at full health, it draws nothing at all. */
static void render_hurt_flash(App *app) {
    if (app->death_timer > 0.0f) {
        return;
    }
    const float alpha = bg_comfort_flash_alpha(app->player.health, app->time,
                                               app->comfort.flash);
    if (alpha <= 0.001f) {
        return;
    }
    BgUi ui;
    memset(&ui, 0, sizeof(ui));
    const float w = (float)app->width;
    const float h = (float)app->height;
    const float wash[4] = { 0.55f, 0.04f, 0.03f, alpha * 0.20f };
    ui_rect(&ui, 0.0f, 0.0f, w, h, wash);
    const float edge = 64.0f;
    const float band[4] = { 0.62f, 0.05f, 0.04f, alpha };
    ui_rect(&ui, 0.0f, 0.0f, w, edge, band);
    ui_rect(&ui, 0.0f, h - edge, w, edge, band);
    ui_rect(&ui, 0.0f, 0.0f, edge, h, band);
    ui_rect(&ui, w - edge, 0.0f, edge, h, band);
    renderer_draw_ui(&app->renderer, &ui);
    ui_free(&ui);
}

static void render_toast(App *app) {
    if (app->toast_timer <= 0.0f || app->toast[0] == '\0') {
        return;
    }
    BgUi ui;
    memset(&ui, 0, sizeof(ui));
    const float color[4] = { 1.0f, 0.94f, 0.74f, 0.96f };
    const float shadow[4] = { 0.06f, 0.06f, 0.07f, 0.90f };
    ui_text_centered(&ui, (float)app->width * 0.5f + 1.5f, (float)app->height - 118.0f + 1.5f,
                     1.8f, app->toast, shadow);
    ui_text_centered(&ui, (float)app->width * 0.5f, (float)app->height - 118.0f, 1.8f,
                     app->toast, color);
    renderer_draw_ui(&app->renderer, &ui);
    ui_free(&ui);
}

static void recipe_line(const BgRecipe *recipe, char *out, size_t size) {
    size_t used = (size_t)snprintf(out, size, "%s X%d  <-", item_name(recipe->output.item),
                                   (int)recipe->output.count);
    for (int i = 0; i < recipe->input_count && used < size; ++i) {
        used += (size_t)snprintf(out + used, size - used, " %d %s",
                                 (int)recipe->inputs[i].count,
                                 item_name(recipe->inputs[i].item));
    }
    if (recipe->needs_table && used + 8 < size) {
        used += (size_t)snprintf(out + used, size - used, "  [TABLE]");
    }
    if (recipe->needs_heat && used + 7 < size) {
        snprintf(out + used, size - used, "  [FIRE]");
    }
}

/* ------------------------------------------------------------- quest */

static void quest_objective(const App *app, char *out, size_t size) {
    const int shards = inventory_count(app->player.inventory, BG_ITEM_EMBER_SHARD);
    switch (app->world.quest_stage) {
        case 0:
            snprintf(out, size, "THE EMBERHEART  -  GATHER EMBER SHARDS (%d/5)",
                     shards > 5 ? 5 : shards);
            break;
        case 1:
            snprintf(out, size, "THE EMBERHEART  -  CRAFT A RIFT KEY AT A TABLE");
            break;
        case 2:
            snprintf(out, size, "THE EMBERHEART  -  SLAY THE CINDER ALPHA BELOW");
            break;
        case 3:
            snprintf(out, size, "THE EMBERHEART  -  CARRY IT BACK THROUGH THE RIFT");
            break;
        default:
            if (!app->world.cinder_open) {
                snprintf(out, size, "THE EMBERHEART  -  STRIKE IT ON A RIFT FRAME BELOW");
            } else if (!app->world.cinder_boss_defeated) {
                snprintf(out, size, "THE EMBERHEART  -  THE CINDERHOLD AWAITS");
            } else if (inventory_count(app->player.inventory, BG_ITEM_CINDER_CORE) > 0) {
                snprintf(out, size,
                         "THE CINDERHOLD  -  REFORGE THE CORE AT A CRAFTING TABLE");
            } else if (inventory_count(app->player.inventory, BG_ITEM_SOVEREIGN_PICK) > 0) {
                snprintf(out, size, "THE CINDERHOLD  -  THE HOLD IS QUIET. BUILD.");
            } else {
                snprintf(out, size, "THE EMBERHEART  -  YOURS");
            }
            break;
    }
}

/* Advances the tutorial chain when its condition is met. */
static void quest_check(App *app) {
    if (app->world.quest_stage == 0 &&
        inventory_count(app->player.inventory, BG_ITEM_EMBER_SHARD) >= 5) {
        app->world.quest_stage = 1;
        set_toast(app, "The shards hum together. A key could focus them.");
        audio_play(BG_SOUND_CRAFT);
    }
}

/* A hover card: the item's name and, for a tool, the life it has left. */
static void draw_stack_tooltip(BgUi *ui, float screen_w, float screen_h, float x, float y,
                               const BgStack *stack) {
    if (!stack || stack->count == 0) {
        return;
    }
    const int maximum = item_durability_max(stack->item);
    const char *name = item_name(stack->item);
    char life[32];
    life[0] = '\0';
    if (maximum > 0) {
        snprintf(life, sizeof(life), "%d / %d", maximum - (int)stack->damage, maximum);
    }
    const bool low = maximum > 0 && (int)stack->damage * 4 >= maximum * 3;

    char food[48];
    food[0] = '\0';
    float nutrition = 0.0f;
    if (bg_hunger_food(stack->item, &nutrition, NULL)) {
        snprintf(food, sizeof(food), "EAT (F): +%.0f FOOD", nutrition);
    }

    float w = ui_text_width(name, 1.5f) + 20.0f;
    if (life[0] != '\0') {
        const float life_w = ui_text_width(life, 1.4f) + 20.0f;
        if (life_w > w) w = life_w;
    }
    if (low) {
        const float warn_w = ui_text_width("NEARLY BROKEN", 1.3f) + 20.0f;
        if (warn_w > w) w = warn_w;
    }
    if (food[0] != '\0') {
        const float food_w = ui_text_width(food, 1.3f) + 20.0f;
        if (food_w > w) w = food_w;
    }
    float h = maximum > 0 ? 68.0f : 32.0f;
    if (food[0] != '\0' && maximum <= 0) h += 18.0f;

    if (x + w > screen_w - 6.0f) x = screen_w - w - 6.0f;
    if (y + h > screen_h - 6.0f) y = screen_h - h - 6.0f;
    if (x < 6.0f) x = 6.0f;
    if (y < 6.0f) y = 6.0f;

    const float border[4] = { 0.86f, 0.80f, 0.58f, 0.92f };
    const float plate[4] = { 0.05f, 0.05f, 0.07f, 0.96f };
    ui_rect(ui, x, y, w, h, border);
    ui_rect(ui, x + 1.5f, y + 1.5f, w - 3.0f, h - 3.0f, plate);

    const float text[4] = { 0.94f, 0.94f, 0.90f, 1.0f };
    ui_text(ui, x + 10.0f, y + 8.0f, 1.5f, name, text);
    if (food[0] != '\0') {
        const float food_color[4] = { 0.90f, 0.72f, 0.34f, 1.0f };
        ui_text(ui, x + 10.0f, y + 26.0f, 1.3f, food, food_color);
    }
    if (maximum <= 0) {
        return;
    }

    const float warn[4] = { 1.0f, 0.45f, 0.28f, 1.0f };
    ui_text(ui, x + 10.0f, y + 26.0f, 1.4f, life, low ? warn : text);
    const float track[4] = { 0.16f, 0.16f, 0.18f, 1.0f };
    ui_rect(ui, x + 10.0f, y + 44.0f, w - 20.0f, 4.0f, track);
    const float left = 1.0f - (float)stack->damage / (float)maximum;
    const float fill[4] = { clampf(1.4f - left * 1.4f, 0.0f, 1.0f),
                            clampf(0.5f + left * 0.9f, 0.0f, 1.0f), 0.18f, 1.0f };
    ui_rect(ui, x + 10.0f, y + 44.0f, (w - 20.0f) * left, 4.0f, fill);
    if (low) {
        ui_text(ui, x + 10.0f, y + 52.0f, 1.3f, "NEARLY BROKEN", warn);
    }
}

/* Rebuilds the recipe book's visible rows and keeps the selection on something
 * the open shelf shows, so switching shelves never strands the cursor. */
static void book_refresh(App *app, bool near_table, bool near_heat) {
    app->book_count = bg_book_list(app->player.inventory, near_table, near_heat,
                                   app->book_filter, app->book_rows, BG_BOOK_MAX_ROWS);
    if (app->book_count > 0 &&
        bg_book_index_of(app->book_rows, app->book_count, app->craft_choice) < 0) {
        app->craft_choice = app->book_rows[0];
    }
}

/* The pack and the recipe list share one screen: three rows of slots, hearts
 * under them, then the recipe book with its output icons. */
static void render_inventory(App *app) {
    BgUi ui;
    memset(&ui, 0, sizeof(ui));

    const float width = (float)app->width;
    const float height = (float)app->height;
    const float dim[4] = { 0.02f, 0.02f, 0.03f, 0.78f };
    ui_rect(&ui, 0.0f, 0.0f, width, height, dim);

    const UiRect panel = inventory_panel_rect(app);
    const float title[4] = { 0.98f, 0.92f, 0.72f, 1.0f };
    const float text_color[4] = { 0.90f, 0.92f, 0.96f, 1.0f };
    const float muted[4] = { 0.60f, 0.64f, 0.72f, 1.0f };
    const bool near_table = player_near_table(&app->world, &app->player);
    const bool near_heat = player_near_heat(&app->world, &app->player);
    book_refresh(app, near_table, near_heat);

    const float border[4] = { 0.04f, 0.04f, 0.05f, 0.95f };
    ui_rect(&ui, panel.x - 4.0f, panel.y - 4.0f, panel.w + 8.0f, panel.h + 8.0f, border);
    const float plate[4] = { 0.16f, 0.16f, 0.18f, 0.97f };
    ui_rect(&ui, panel.x, panel.y, panel.w, panel.h, plate);
    const float light[4] = { 0.42f, 0.43f, 0.47f, 0.90f };
    ui_rect(&ui, panel.x, panel.y, panel.w, 3.0f, light);
    ui_rect(&ui, panel.x, panel.y, 3.0f, panel.h, light);
    const float dark[4] = { 0.07f, 0.07f, 0.08f, 0.95f };
    ui_rect(&ui, panel.x, panel.y + panel.h - 3.0f, panel.w, 3.0f, dark);
    ui_rect(&ui, panel.x + panel.w - 3.0f, panel.y, 3.0f, panel.h, dark);

    draw_shadowed_centered(&ui, width * 0.5f, panel.y + 12.0f, 3.0f, "INVENTORY", title);
    ui_text_centered(&ui, width * 0.5f, panel.y + 46.0f, 1.5f,
                     near_table ? "CRAFTING TABLE IN REACH" : "NO TABLE: BASIC RECIPES ONLY",
                     near_table ? title : muted);
    const UiRect sort = inventory_sort_rect(app);
    draw_button(&ui, sort.x, sort.y, sort.w, sort.h, 1.5f, "SORT (T)", false, true);

    for (int i = 0; i < INVENTORY_SLOTS; ++i) {
        const UiRect r = inventory_slot_rect(app, i);
        const bool selected = (i == app->player.selected);
        const bool hotbar = i < HOTBAR_SLOTS;
        const float cell[4] = { hotbar ? 0.12f : 0.08f, hotbar ? 0.12f : 0.08f,
                                hotbar ? 0.13f : 0.09f, 0.96f };
        ui_rect(&ui, r.x, r.y, r.w, r.h, cell);
        const float bevel[4] = { 0.30f, 0.31f, 0.34f, 0.95f };
        ui_rect(&ui, r.x, r.y, r.w, 2.0f, bevel);
        ui_rect(&ui, r.x, r.y, 2.0f, r.h, bevel);

        const BgStack *stack = &app->player.inventory[i];
        if (stack->count > 0) {
            ui_draw_item_icon(&ui, r.x + 4.0f, r.y + 4.0f, r.w - 8.0f, stack->item, 1.0f);
        }

        char key[4];
        if (hotbar) {
            snprintf(key, sizeof(key), "%d", i + 1);
        } else {
            snprintf(key, sizeof(key), " ");
        }
        ui_text(&ui, r.x + 4.0f, r.y + 2.0f, 1.2f, key, muted);

        if (stack->count > 1) {
            char count[8];
            snprintf(count, sizeof(count), "%u", (unsigned)stack->count);
            const float count_shadow[4] = { 0.05f, 0.05f, 0.06f, 0.90f };
            ui_text(&ui, r.x + r.w - 3.0f - ui_text_width(count, 1.5f), r.y + r.h - 9.0f,
                    1.5f, count, count_shadow);
            ui_text(&ui, r.x + r.w - 4.0f - ui_text_width(count, 1.5f), r.y + r.h - 10.0f,
                    1.5f, count, text_color);
        }

        const int wear = item_durability_max(stack->item);
        if (wear > 0 && stack->damage > 0) {
            const float left = 1.0f - (float)stack->damage / (float)wear;
            const float wear_color[4] = { clampf(1.4f - left * 1.4f, 0.0f, 1.0f),
                                          clampf(0.5f + left * 0.9f, 0.0f, 1.0f), 0.18f,
                                          0.98f };
            ui_rect(&ui, r.x + 4.0f, r.y + r.h - 7.0f, r.w - 8.0f, 3.0f,
                    (float[4]){ 0.05f, 0.05f, 0.06f, 0.9f });
            ui_rect(&ui, r.x + 4.0f, r.y + r.h - 7.0f, (r.w - 8.0f) * left, 3.0f, wear_color);
        }

        if (selected) {
            const float frame[4] = { 0.98f, 0.98f, 0.94f, 0.95f };
            ui_rect(&ui, r.x - 2.0f, r.y - 2.0f, r.w + 4.0f, 2.0f, frame);
            ui_rect(&ui, r.x - 2.0f, r.y + r.h, r.w + 4.0f, 2.0f, frame);
            ui_rect(&ui, r.x - 2.0f, r.y - 2.0f, 2.0f, r.h + 4.0f, frame);
            ui_rect(&ui, r.x + r.w, r.y - 2.0f, 2.0f, r.h + 4.0f, frame);
        }
    }

    ui_draw_hearts(&ui, panel.x + 24.0f, panel.y + 214.0f, 1.8f, app->player.health, 10);
    ui_draw_hunger(&ui, panel.x + panel.w - 24.0f - 180.0f, panel.y + 214.0f, 1.8f,
                   &app->player.hunger);

    const BgStack *held = &app->player.inventory[app->player.selected];
    if (held->count > 0) {
        char held_line[64];
        snprintf(held_line, sizeof(held_line), "%s", item_name(held->item));
        ui_text_centered(&ui, width * 0.5f, panel.y + 214.0f, 1.5f, held_line, muted);
    }

    const float sub[4] = { 0.86f, 0.82f, 0.60f, 0.95f };
    ui_text(&ui, panel.x + 20.0f, panel.y + 232.0f, 1.6f, "CRAFTING", sub);
    char shown[48];
    snprintf(shown, sizeof(shown), "%d OF %d RECIPES", app->book_count, recipe_count());
    ui_text(&ui, panel.x + panel.w - 20.0f - ui_text_width(shown, 1.4f), panel.y + 233.0f, 1.4f,
            shown, muted);

    /* The book's shelves: ALL, what is ready right now, and one per kind. */
    for (int f = 0; f < BG_BOOK_FILTER_COUNT; ++f) {
        const UiRect chip = inventory_filter_rect(app, f);
        draw_button(&ui, chip.x, chip.y, chip.w, chip.h, 1.35f,
                    bg_book_filter_name((BgBookFilter)f), (int)app->book_filter == f, true);
    }

    if (app->book_count <= 0) {
        ui_text_centered(&ui, width * 0.5f, panel.y + 300.0f, 1.6f,
                         "NOTHING ON THIS SHELF", muted);
    }
    for (int row = 0; row < app->book_count; ++row) {
        const int index = app->book_rows[row];
        const BgRecipe *recipe = recipe_at(index);
        if (!recipe) {
            continue;
        }
        const UiRect r = inventory_row_rect(app, row);
        const bool can = recipe_can_craft(app->player.inventory, recipe, near_table, near_heat);
        const bool selected = (index == app->craft_choice);

        if (selected) {
            const float row_plate[4] = { 0.24f, 0.26f, 0.32f, 0.95f };
            ui_rect(&ui, r.x, r.y, r.w, r.h, row_plate);
            const float edge[4] = { 0.90f, 0.78f, 0.40f, 1.0f };
            ui_rect(&ui, r.x, r.y, 3.0f, r.h, edge);
        }

        ui_draw_item_icon(&ui, r.x + 6.0f, r.y + 1.0f, r.h - 2.0f, recipe->output.item,
                          can ? 1.0f : 0.55f);

        char line[128];
        recipe_line(recipe, line, sizeof(line));
        const float color[4] = { can ? 0.86f : 0.46f, can ? 0.92f : 0.48f,
                                 can ? 0.98f : 0.54f, 1.0f };
        ui_text(&ui, r.x + 30.0f, r.y + 2.0f, 1.6f, line, color);
    }

    ui_text_centered(&ui, width * 0.5f, panel.y + panel.h - 42.0f, 1.5f,
                     "CLICK A RECIPE TO CRAFT   CLICK AN ITEM TO CARRY IT, CLICK AGAIN TO DROP IT",
                     text_color);
    ui_text_centered(&ui, width * 0.5f, panel.y + panel.h - 18.0f, 1.5f,
                     "RIGHT CLICK SPLITS   DROP THROWS   R REPAIRS   TAB CHANGES SHELF   INVENTORY CLOSES",
                     muted);

    if (app->cursor.count > 0) {
        ui_draw_item_icon(&ui, app->mouse_x - 18.0f, app->mouse_y - 18.0f, 36.0f,
                          app->cursor.item, 1.0f);
        if (app->cursor.count > 1) {
            char count[8];
            snprintf(count, sizeof(count), "%u", (unsigned)app->cursor.count);
            ui_text(&ui, app->mouse_x + 2.0f, app->mouse_y - 2.0f, 1.5f, count, text_color);
        }
    }

    if (app->cursor.count == 0) {
        for (int i = 0; i < INVENTORY_SLOTS; ++i) {
            if (!ui_hit(inventory_slot_rect(app, i), app->mouse_x, app->mouse_y)) {
                continue;
            }
            draw_stack_tooltip(&ui, width, height, app->mouse_x + 16.0f,
                               app->mouse_y + 12.0f, &app->player.inventory[i]);
            break;
        }
    }

    if (app->toast_timer > 0.0f) {
        ui_text_centered(&ui, width * 0.5f, panel.y + panel.h - 66.0f, 1.6f, app->toast, title);
    }

    renderer_draw_ui(&app->renderer, &ui);
    ui_free(&ui);
}

/* One press crafts one batch; with shift held it keeps crafting while the pack
 * can still pay, so a stack of wood becomes planks without a click per batch. */
static void craft_selected(App *app, int batches) {
    const bool near_table = player_near_table(&app->world, &app->player);
    const bool near_heat = player_near_heat(&app->world, &app->player);
    const BgRecipe *recipe = recipe_at(app->craft_choice);
    if (!recipe) {
        return;
    }
    if (recipe->needs_table && !near_table) {
        set_toast(app, "You need a crafting table nearby.");
        return;
    }
    if (recipe->needs_heat && !near_heat) {
        set_toast(app, "You need a fire nearby: place a brazier.");
        return;
    }
    const int made = recipe_craft_repeat(app->player.inventory, recipe, near_table, near_heat,
                                         batches);
    if (made <= 0) {
        set_toast(app, "Not enough materials.");
        return;
    }
    const int total = made * (int)recipe->output.count;
    char message[96];
    if (made > 1) {
        snprintf(message, sizeof(message), "%s %s X%d (%d CRAFTS)",
                 recipe->needs_heat ? "Cooked" : "Crafted", item_name(recipe->output.item),
                 total, made);
    } else {
        snprintf(message, sizeof(message), "%s %s X%d",
                 recipe->needs_heat ? "Cooked" : "Crafted", item_name(recipe->output.item),
                 total);
    }
    set_toast(app, message);
}

/* Click-to-carry: pick a stack up, then click a slot to put it down. */
static void inventory_click(App *app, BgStack *slot, bool right) {
    BgStack *cursor = &app->cursor;
    if (right) {
        if (cursor->count == 0) {
            if (slot->count > 0) {
                const int half = slot->count > 1 ? slot->count / 2 : 1;
                cursor->item = slot->item;
                cursor->damage = 0;
                cursor->count = (uint8_t)half;
                slot->count = (uint8_t)(slot->count - half);
                if (slot->count == 0) {
                    slot->item = BG_AIR;
                    slot->damage = 0;
                }
            }
        } else if (slot->count == 0) {
            *slot = *cursor;
            slot->count = 1;
            cursor->count--;
            if (cursor->count == 0) {
                cursor->item = BG_AIR;
                cursor->damage = 0;
            }
        } else if (slot->item == cursor->item &&
                   slot->count < item_max_stack(slot->item)) {
            slot->count++;
            cursor->count--;
            if (cursor->count == 0) {
                cursor->item = BG_AIR;
                cursor->damage = 0;
            }
        }
        return;
    }

    if (cursor->count == 0) {
        if (slot->count > 0) {
            *cursor = *slot;
            slot->item = BG_AIR;
            slot->count = 0;
            slot->damage = 0;
        }
    } else if (slot->count == 0) {
        *slot = *cursor;
        cursor->item = BG_AIR;
        cursor->count = 0;
        cursor->damage = 0;
    } else if (slot->item == cursor->item && slot->damage == cursor->damage &&
               slot->count + cursor->count <= item_max_stack(slot->item)) {
        slot->count = (uint8_t)(slot->count + cursor->count);
        cursor->item = BG_AIR;
        cursor->count = 0;
        cursor->damage = 0;
    } else {
        const BgStack swap = *slot;
        *slot = *cursor;
        *cursor = swap;
    }
}

static void stash_cursor(App *app) {
    if (app->cursor.count == 0) {
        return;
    }
    /* Keeps a carried tool's wear; anything that does not fit is thrown down
     * rather than vanishing. */
    inventory_add_stack(app->player.inventory, &app->cursor);
    if (app->cursor.count > 0) {
        world_drop_item(app->drops, &app->drop_count, &app->player, app->cursor.item,
                        app->cursor.count);
        app->cursor.item = BG_AIR;
        app->cursor.count = 0;
        app->cursor.damage = 0;
    }
}

static void throw_selected(App *app) {
    BgStack *stack = &app->player.inventory[app->player.selected];
    if (stack->count == 0) {
        return;
    }
    if (world_drop_item(app->drops, &app->drop_count, &app->player, stack->item, 1)) {
        stack->count--;
        if (stack->count == 0) {
            stack->item = BG_AIR;
            stack->damage = 0;
        }
        audio_play(BG_SOUND_PICKUP);
    }
}

/* R at the inventory mends the held tool with its own material. */
static void repair_selected(App *app) {
    BgStack *stack = app->cursor.count > 0 ? &app->cursor
                                           : &app->player.inventory[app->player.selected];
    const int maximum = item_durability_max(stack->item);
    if (maximum <= 0) {
        set_toast(app, "Hold a damaged pickaxe to repair it.");
        return;
    }
    if (stack->damage == 0) {
        set_toast(app, "That tool is already sound.");
        return;
    }

    uint16_t material = BG_ITEM_EMBER_SHARD;
    if (stack->item == BG_ITEM_WOOD_PICK) {
        material = BG_PLANKS;
    } else if (stack->item == BG_ITEM_STONE_PICK) {
        material = BG_STONE;
    } else if (stack->item == BG_ITEM_SOVEREIGN_PICK) {
        material = BG_ITEM_CINDER_CORE;
    }
    if (inventory_count(app->player.inventory, material) <= 0) {
        char message[96];
        snprintf(message, sizeof(message), "Repairing needs %s.", item_name(material));
        set_toast(app, message);
        return;
    }
    inventory_remove(app->player.inventory, material, 1);
    const int mend = maximum / 3 + 1;
    stack->damage = stack->damage > mend ? (uint8_t)(stack->damage - mend) : 0;
    set_toast(app, "Tool repaired.");
    audio_play(BG_SOUND_CRAFT);
}

static void handle_inventory_input(App *app, GLFWwindow *window) {
    if (action_pressed(app, BG_ACTION_INVENTORY) || key_pressed(app, GLFW_KEY_ESCAPE)) {
        stash_cursor(app);
        app->show_inventory = false;
        set_cursor_captured(window, true);
        return;
    }

    /* Shift turns a craft into craft-all, the same way it turns a click in the
     * chest into a whole stack. Read once, so every gesture on the screen
     * agrees about it. */
    const bool shift = shift_held(app);
    const int batches = shift ? BG_CRAFT_MAX_BATCHES : 1;

    if (key_pressed(app, GLFW_KEY_T) ||
        (app->input.mouse[0] && ui_hit(inventory_sort_rect(app), app->mouse_x, app->mouse_y))) {
        inventory_sort(app->player.inventory, INVENTORY_SLOTS);
        audio_play(BG_SOUND_CLICK);
        set_toast(app, "Pack sorted.");
        return;
    }

    for (int i = 0; i < HOTBAR_SLOTS; ++i) {
        if (key_pressed(app, GLFW_KEY_1 + i)) {
            app->player.selected = i;
        }
    }

    if (action_pressed(app, BG_ACTION_DROP)) {
        if (app->cursor.count > 0) {
            world_drop_item(app->drops, &app->drop_count, &app->player, app->cursor.item,
                            app->cursor.count);
            app->cursor.item = BG_AIR;
            app->cursor.count = 0;
            app->cursor.damage = 0;
        } else {
            throw_selected(app);
        }
    }
    if (key_pressed(app, GLFW_KEY_R)) {
        repair_selected(app);
    }

    /* The recipe book only navigates what its open shelf shows. */
    book_refresh(app, player_near_table(&app->world, &app->player),
                 player_near_heat(&app->world, &app->player));
    if (key_pressed(app, GLFW_KEY_TAB)) {
        app->book_filter = bg_book_filter_next(app->book_filter);
        book_refresh(app, player_near_table(&app->world, &app->player),
                     player_near_heat(&app->world, &app->player));
    }
    if (app->book_count > 0) {
        if (key_pressed(app, GLFW_KEY_UP) || key_pressed(app, GLFW_KEY_W)) {
            app->craft_choice =
                bg_book_step(app->book_rows, app->book_count, app->craft_choice, -1);
        }
        if (key_pressed(app, GLFW_KEY_DOWN) || key_pressed(app, GLFW_KEY_S)) {
            app->craft_choice =
                bg_book_step(app->book_rows, app->book_count, app->craft_choice, 1);
        }
        if (key_pressed(app, GLFW_KEY_ENTER) || key_pressed(app, GLFW_KEY_KP_ENTER)) {
            craft_selected(app, batches);
            quest_check(app);
        }
    }

    if (app->input.mouse[0] || app->input.mouse[1]) {
        const bool right = app->input.mouse[1];
        for (int i = 0; i < INVENTORY_SLOTS; ++i) {
            if (ui_hit(inventory_slot_rect(app, i), app->mouse_x, app->mouse_y)) {
                inventory_click(app, &app->player.inventory[i], right);
                return;
            }
        }
        if (right) {
            return;
        }
        for (int f = 0; f < BG_BOOK_FILTER_COUNT; ++f) {
            if (ui_hit(inventory_filter_rect(app, f), app->mouse_x, app->mouse_y)) {
                app->book_filter = (BgBookFilter)f;
                book_refresh(app, player_near_table(&app->world, &app->player),
                             player_near_heat(&app->world, &app->player));
                audio_play(BG_SOUND_CLICK);
                return;
            }
        }
        for (int row = 0; row < app->book_count; ++row) {
            if (ui_hit(inventory_row_rect(app, row), app->mouse_x, app->mouse_y)) {
                app->craft_choice = app->book_rows[row];
                craft_selected(app, batches);
                quest_check(app);
                return;
            }
        }
    }
}

/* --------------------------------------------------------------- chest */

static UiRect chest_sort_rect(const App *app) {
    const UiRect panel = chest_panel_rect(app);
    UiRect r;
    r.w = 116.0f;
    r.h = 28.0f;
    r.x = panel.x + panel.w - r.w - 16.0f;
    r.y = panel.y + 13.0f;
    return r;
}

static void render_chest(App *app) {
    if (app->open_chest < 0 || (size_t)app->open_chest >= app->world.container_count) {
        return;
    }
    const BgContainer *container = &app->world.containers[app->open_chest];
    BgUi ui;
    memset(&ui, 0, sizeof(ui));

    const float width = (float)app->width;
    const float height = (float)app->height;
    const float dim[4] = { 0.02f, 0.02f, 0.03f, 0.78f };
    ui_rect(&ui, 0.0f, 0.0f, width, height, dim);

    const UiRect panel = chest_panel_rect(app);
    const float border[4] = { 0.04f, 0.04f, 0.05f, 0.95f };
    ui_rect(&ui, panel.x - 4.0f, panel.y - 4.0f, panel.w + 8.0f, panel.h + 8.0f, border);
    const float plate[4] = { 0.16f, 0.16f, 0.18f, 0.97f };
    ui_rect(&ui, panel.x, panel.y, panel.w, panel.h, plate);
    const float light[4] = { 0.42f, 0.43f, 0.47f, 0.90f };
    ui_rect(&ui, panel.x, panel.y, panel.w, 3.0f, light);
    ui_rect(&ui, panel.x, panel.y, 3.0f, panel.h, light);

    const float title[4] = { 0.98f, 0.92f, 0.72f, 1.0f };
    const float text_color[4] = { 0.90f, 0.92f, 0.96f, 1.0f };
    const float muted[4] = { 0.60f, 0.64f, 0.72f, 1.0f };
    draw_shadowed_centered(&ui, width * 0.5f, panel.y + 12.0f, 3.0f, "CHEST", title);
    const UiRect sort = chest_sort_rect(app);
    draw_button(&ui, sort.x, sort.y, sort.w, sort.h, 1.5f, "SORT (T)", false, true);

    for (int i = 0; i < CHEST_SLOTS; ++i) {
        const UiRect r = chest_slot_rect(app, i);
        const float cell[4] = { 0.10f, 0.10f, 0.11f, 0.96f };
        ui_rect(&ui, r.x, r.y, r.w, r.h, cell);
        const float bevel[4] = { 0.30f, 0.31f, 0.34f, 0.95f };
        ui_rect(&ui, r.x, r.y, r.w, 2.0f, bevel);
        ui_rect(&ui, r.x, r.y, 2.0f, r.h, bevel);

        const BgStack *stack = &container->slots[i];
        if (stack->count > 0) {
            ui_draw_item_icon(&ui, r.x + 4.0f, r.y + 4.0f, r.w - 8.0f, stack->item, 1.0f);
            if (stack->count > 1) {
                char count[8];
                snprintf(count, sizeof(count), "%u", (unsigned)stack->count);
                ui_text(&ui, r.x + r.w - 3.0f - ui_text_width(count, 1.5f), r.y + r.h - 9.0f,
                        1.5f, count, text_color);
            }
        }
    }

    ui_text(&ui, panel.x + 20.0f, panel.y + 272.0f, 1.6f, "YOUR PACK", muted);
    for (int i = 0; i < HOTBAR_SLOTS; ++i) {
        const UiRect r = chest_player_slot_rect(app, i);
        const float cell[4] = { 0.13f, 0.13f, 0.14f, 0.96f };
        ui_rect(&ui, r.x, r.y, r.w, r.h, cell);
        const BgStack *stack = &app->player.inventory[i];
        if (stack->count > 0) {
            ui_draw_item_icon(&ui, r.x + 4.0f, r.y + 4.0f, r.w - 8.0f, stack->item, 1.0f);
            if (stack->count > 1) {
                char count[8];
                snprintf(count, sizeof(count), "%u", (unsigned)stack->count);
                ui_text(&ui, r.x + r.w - 3.0f - ui_text_width(count, 1.5f), r.y + r.h - 9.0f,
                        1.5f, count, text_color);
            }
        }
    }

    ui_text_centered(&ui, width * 0.5f, panel.y + panel.h - 76.0f, 1.5f,
                     "CLICK TAKES OR STORES   SHIFT CLICK MOVES THE WHOLE STACK",
                     text_color);
    ui_text_centered(&ui, width * 0.5f, panel.y + panel.h - 52.0f, 1.3f,
                     "T SORTS   R TAKES ALL   SHIFT+R STORES ALL   INVENTORY KEY OR ESC CLOSES",
                     muted);
    if (app->toast_timer > 0.0f) {
        ui_text_centered(&ui, width * 0.5f, panel.y + panel.h - 100.0f, 1.6f, app->toast,
                         title);
    }

    if (app->cursor.count > 0) {
        ui_draw_item_icon(&ui, app->mouse_x - 18.0f, app->mouse_y - 18.0f, 36.0f,
                          app->cursor.item, 1.0f);
        if (app->cursor.count > 1) {
            char count[8];
            snprintf(count, sizeof(count), "%u", (unsigned)app->cursor.count);
            ui_text(&ui, app->mouse_x + 2.0f, app->mouse_y - 2.0f, 1.5f, count, text_color);
        }
    }

    if (app->cursor.count == 0) {
        for (int i = 0; i < CHEST_SLOTS; ++i) {
            if (!ui_hit(chest_slot_rect(app, i), app->mouse_x, app->mouse_y)) {
                continue;
            }
            draw_stack_tooltip(&ui, width, height, app->mouse_x + 16.0f,
                               app->mouse_y + 12.0f, &container->slots[i]);
            break;
        }
        for (int i = 0; i < HOTBAR_SLOTS; ++i) {
            if (!ui_hit(chest_player_slot_rect(app, i), app->mouse_x, app->mouse_y)) {
                continue;
            }
            draw_stack_tooltip(&ui, width, height, app->mouse_x + 16.0f,
                               app->mouse_y + 12.0f, &app->player.inventory[i]);
            break;
        }
    }

    renderer_draw_ui(&app->renderer, &ui);
    ui_free(&ui);
}

static void chest_store(App *app, BgContainer *container, BgStack *slot) {
    if (slot->count == 0) {
        return;
    }
    const int maximum = item_max_stack(slot->item);
    for (int i = 0; i < CHEST_SLOTS; ++i) {
        BgStack *target = &container->slots[i];
        if (target->count == 0 || target->item != slot->item || target->count >= maximum) {
            continue;
        }
        const int room = maximum - target->count;
        const int moved = room < slot->count ? room : slot->count;
        target->count = (uint8_t)(target->count + moved);
        slot->count = (uint8_t)(slot->count - moved);
        if (slot->count == 0) {
            slot->item = BG_AIR;
            slot->damage = 0;
            return;
        }
    }
    for (int i = 0; i < CHEST_SLOTS; ++i) {
        BgStack *target = &container->slots[i];
        if (target->count != 0) {
            continue;
        }
        *target = *slot;
        slot->item = BG_AIR;
        slot->count = 0;
        slot->damage = 0;
        return;
    }
    set_toast(app, "That chest is full.");
}

/* R pulls the whole chest into the pack and Shift+R pushes the whole pack into
 * the chest. Both stop as soon as the other side fills up and say what was left
 * behind, so a full chest never needs a click per stack. */
static void chest_take_all(App *app, BgContainer *container) {
    const BgTransferReport report = inventory_transfer_all(
        container->slots, CHEST_SLOTS, app->player.inventory, INVENTORY_SLOTS);
    if (report.items_moved > 0) {
        audio_play(BG_SOUND_PICKUP);
    }
    if (report.stacks_left > 0) {
        char message[80];
        snprintf(message, sizeof(message), "Pack full: %d stack%s left in the chest.",
                 report.stacks_left, report.stacks_left == 1 ? "" : "s");
        set_toast(app, message);
    } else if (report.items_moved > 0) {
        set_toast(app, "Took everything from the chest.");
    } else {
        set_toast(app, "The chest is empty.");
    }
}

static void chest_store_all(App *app, BgContainer *container) {
    const BgTransferReport report = inventory_transfer_all(
        app->player.inventory, INVENTORY_SLOTS, container->slots, CHEST_SLOTS);
    if (report.items_moved > 0) {
        audio_play(BG_SOUND_CLICK);
    }
    if (report.stacks_left > 0) {
        char message[80];
        snprintf(message, sizeof(message), "Chest full: %d stack%s left in your pack.",
                 report.stacks_left, report.stacks_left == 1 ? "" : "s");
        set_toast(app, message);
    } else if (report.items_moved > 0) {
        set_toast(app, "Stored everything in the chest.");
    } else {
        set_toast(app, "Your pack is empty.");
    }
}

static void handle_chest_input(App *app, GLFWwindow *window) {
    if (action_pressed(app, BG_ACTION_INVENTORY) || key_pressed(app, GLFW_KEY_ESCAPE)) {
        stash_cursor(app);
        app->open_chest = -1;
        set_cursor_captured(window, true);
        return;
    }
    if (app->open_chest < 0 || (size_t)app->open_chest >= app->world.container_count) {
        app->open_chest = -1;
        set_cursor_captured(window, true);
        return;
    }
    BgContainer *container = &app->world.containers[app->open_chest];

    if (key_pressed(app, GLFW_KEY_T) ||
        (app->input.mouse[0] && ui_hit(chest_sort_rect(app), app->mouse_x, app->mouse_y))) {
        container_sort(container);
        audio_play(BG_SOUND_CLICK);
        set_toast(app, "Chest sorted.");
        return;
    }

    const bool shift = shift_held(app);

    /* One key each way, so a full chest is not thirty clicks. */
    if (key_pressed(app, GLFW_KEY_R)) {
        if (shift) {
            chest_store_all(app, container);
        } else {
            chest_take_all(app, container);
        }
        return;
    }

    if (app->input.mouse[0]) {
        for (int i = 0; i < CHEST_SLOTS; ++i) {
            if (!ui_hit(chest_slot_rect(app, i), app->mouse_x, app->mouse_y)) {
                continue;
            }
            BgStack *stack = &container->slots[i];
            if (shift) {
                /* Shift-click sends a whole stack (or the cursor's load) to
                 * the pack without splitting it into single clicks. */
                BgStack *source = app->cursor.count > 0 ? &app->cursor : stack;
                if (source->count == 0) {
                    return;
                }
                if (inventory_add_stack(app->player.inventory, source) == 0) {
                    set_toast(app, "Your pack is full.");
                } else {
                    audio_play(BG_SOUND_PICKUP);
                }
                return;
            }
            if (app->cursor.count > 0) {
                /* A stack on the cursor goes into the chest, stacking or swapping. */
                if (stack->count == 0) {
                    *stack = app->cursor;
                    app->cursor.item = BG_AIR;
                    app->cursor.count = 0;
                    app->cursor.damage = 0;
                } else if (stack->item == app->cursor.item &&
                           stack->count < item_max_stack(stack->item)) {
                    const int room = item_max_stack(stack->item) - stack->count;
                    const int moved = room < app->cursor.count ? room : app->cursor.count;
                    stack->count = (uint8_t)(stack->count + moved);
                    app->cursor.count = (uint8_t)(app->cursor.count - moved);
                    if (app->cursor.count == 0) {
                        app->cursor.item = BG_AIR;
                        app->cursor.damage = 0;
                    }
                } else {
                    const BgStack swap = *stack;
                    *stack = app->cursor;
                    app->cursor = swap;
                }
                audio_play(BG_SOUND_CLICK);
            } else if (stack->count > 0) {
                if (inventory_add_stack(app->player.inventory, stack) == 0) {
                    set_toast(app, "Your pack is full.");
                } else {
                    audio_play(BG_SOUND_PICKUP);
                }
            }
            return;
        }
        for (int i = 0; i < HOTBAR_SLOTS; ++i) {
            if (!ui_hit(chest_player_slot_rect(app, i), app->mouse_x, app->mouse_y)) {
                continue;
            }
            BgStack *slot = &app->player.inventory[i];
            if (shift) {
                chest_store(app, container,
                            app->cursor.count > 0 ? &app->cursor : slot);
            } else if (app->cursor.count > 0) {
                inventory_click(app, slot, false);
            } else {
                chest_store(app, container, slot);
            }
            return;
        }
    }
}

/* The classic world-build screen: dirt backdrop, logo and a progress bar. */
static void render_loading(App *app) {
    BgUi ui;
    memset(&ui, 0, sizeof(ui));

    const float width = (float)app->width;
    const float height = (float)app->height;
    menu_background(&ui, width, height);

    draw_logo(&ui, width * 0.5f, height * 0.18f, 6.0f);

    const float title[4] = { 0.96f, 0.94f, 0.88f, 1.0f };
    draw_shadowed_centered(&ui, width * 0.5f, height * 0.40f, 2.4f, "BUILDING WORLD", title);

    const float bw = 520.0f;
    const float bh = 22.0f;
    const float bx = width * 0.5f - bw * 0.5f;
    const float by = height * 0.49f;
    float progress = app->loading_total > 0
                         ? (float)app->loading_cursor / (float)app->loading_total
                         : 1.0f;
    if (progress < 0.0f) progress = 0.0f;
    if (progress > 1.0f) progress = 1.0f;

    const float frame[4] = { 0.05f, 0.05f, 0.06f, 1.0f };
    ui_rect(&ui, bx - 3.0f, by - 3.0f, bw + 6.0f, bh + 6.0f, frame);
    const float track[4] = { 0.20f, 0.20f, 0.21f, 1.0f };
    ui_rect(&ui, bx, by, bw, bh, track);
    const float fill[4] = { 0.36f, 0.75f, 0.20f, 1.0f };
    ui_rect(&ui, bx, by, bw * progress, bh, fill);
    const float gloss[4] = { 0.62f, 0.92f, 0.42f, 0.85f };
    ui_rect(&ui, bx, by, bw * progress, 5.0f, gloss);

    char line[96];
    snprintf(line, sizeof(line), "%d%%   %s", (int)(progress * 100.0f + 0.5f),
             dimension_title(app->loading_dimension));
    const float soft[4] = { 0.86f, 0.88f, 0.92f, 0.90f };
    ui_text_centered(&ui, width * 0.5f, by + bh + 16.0f, 1.8f, line, soft);

    ui_text_centered(&ui, width * 0.5f, height - 56.0f, 1.5f,
                     "TIP: TEN VOIDSTONE BLOCKS IN A 4X5 RING, LIT WITH AN EMBER SHARD, OPEN A RIFT.",
                     soft);

    renderer_draw_ui(&app->renderer, &ui);
    ui_free(&ui);
}

/* ------------------------------------------------------------- game loop */

static void handle_title_input(App *app, GLFWwindow *window) {
    const bool has_world = app->world_count > 0;

    for (int i = 0; i < 4; ++i) {
        if (i == 0 && !has_world) {
            continue;
        }
        if (ui_hit(title_button_rect(app, i), app->mouse_x, app->mouse_y)) {
            app->menu_choice = i;
        }
    }

    if (key_pressed(app, GLFW_KEY_UP) || key_pressed(app, GLFW_KEY_W)) {
        app->menu_choice = (app->menu_choice + 3) % 4;
    }
    if (key_pressed(app, GLFW_KEY_DOWN) || key_pressed(app, GLFW_KEY_S)) {
        app->menu_choice = (app->menu_choice + 1) % 4;
    }
    if (app->menu_choice == 0 && !has_world) {
        app->menu_choice = 1;
    }

    bool activate = key_pressed(app, GLFW_KEY_ENTER) || key_pressed(app, GLFW_KEY_KP_ENTER);
    if (app->input.mouse[0]) {
        for (int i = 0; i < 4; ++i) {
            if (i == 0 && !has_world) {
                continue;
            }
            if (ui_hit(title_button_rect(app, i), app->mouse_x, app->mouse_y)) {
                app->menu_choice = i;
                activate = true;
            }
        }
    }

    if (activate) {
        audio_play(BG_SOUND_CLICK);
        if (app->menu_choice == 0) {
            /* The last world played may have moved since the list was drawn, so
             * the order is applied before picking its row. */
            worlds_apply_sort(app);
            app->world_choice = (app->active_world >= 0 && app->active_world < app->world_count)
                                    ? app->active_world
                                    : 0;
            app->state = STATE_WORLDS;
        } else if (app->menu_choice == 1) {
            begin_create(app);
        } else if (app->menu_choice == 2) {
            app->settings_return = STATE_TITLE;
            app->settings_choice = 0;
            settings_open(app);
            app->state = STATE_SETTINGS;
        } else {
            glfwSetWindowShouldClose(window, GLFW_TRUE);
        }
        return;
    }
    if (key_pressed(app, GLFW_KEY_ESCAPE)) {
        glfwSetWindowShouldClose(window, GLFW_TRUE);
    }
}

static void handle_settings_input(App *app, GLFWwindow *window) {
    /* While a binding waits for its key, on_key owns the keyboard. */
    if (app->rebind_action >= 0) {
        return;
    }

    if (key_pressed(app, GLFW_KEY_ESCAPE)) {
        settings_save(app);
        app->state = app->settings_return;
        if (app->state == STATE_PAUSED || app->state == STATE_PLAYING) {
            set_cursor_captured(window, true);
        }
        return;
    }

    const int rows = settings_row_count();
    if (app->settings_choice < 0 || app->settings_choice >= rows) {
        app->settings_choice = 0;
    }
    if (key_pressed(app, GLFW_KEY_UP) || key_pressed(app, GLFW_KEY_W)) {
        app->settings_choice = (app->settings_choice + rows - 1) % rows;
    }
    if (key_pressed(app, GLFW_KEY_DOWN) || key_pressed(app, GLFW_KEY_S)) {
        app->settings_choice = (app->settings_choice + 1) % rows;
    }

    int change = 0;
    if (key_pressed(app, GLFW_KEY_LEFT) || key_pressed(app, GLFW_KEY_A)) {
        change = -1;
    }
    if (key_pressed(app, GLFW_KEY_RIGHT) || key_pressed(app, GLFW_KEY_D)) {
        change = 1;
    }
    bool toggle = key_pressed(app, GLFW_KEY_ENTER) || key_pressed(app, GLFW_KEY_KP_ENTER) ||
                  key_pressed(app, GLFW_KEY_SPACE);

    if (app->input.mouse[0]) {
        for (int i = 0; i < rows; ++i) {
            if (ui_hit(settings_row_rect(app, i), app->mouse_x, app->mouse_y)) {
                app->settings_choice = i;
                if (i >= SETTINGS_VALUE_ROWS) {
                    toggle = true;
                }
            }
            if (i >= SETTINGS_VALUE_ROWS) {
                continue;
            }
            if (ui_hit(settings_step_rect(app, i, false), app->mouse_x, app->mouse_y)) {
                app->settings_choice = i;
                change = -1;
            }
            if (ui_hit(settings_step_rect(app, i, true), app->mouse_x, app->mouse_y)) {
                app->settings_choice = i;
                change = 1;
            }
        }
    }

    const int choice = app->settings_choice;

    if (choice >= SETTINGS_VALUE_ROWS) {
        const int action = choice - SETTINGS_VALUE_ROWS;
        if (key_pressed(app, GLFW_KEY_BACKSPACE) || key_pressed(app, GLFW_KEY_DELETE)) {
            BgBindings defaults;
            bindings_default(&defaults);
            if (bindings_assign(&app->bindings, action, defaults.keys[action])) {
                char message[96];
                snprintf(message, sizeof(message), "%s reset.",
                         bindings_action_name(action));
                set_toast(app, message);
                settings_save(app);
            } else {
                set_toast(app, "That key already does something else.");
            }
        } else if (toggle) {
            app->rebind_action = action;
            set_toast(app, "Press the key you want. ESC cancels.");
        }
        return;
    }

    if (choice == 0 && change != 0) {
        app->sensitivity = clampf(app->sensitivity + (float)change * 0.0002f, 0.0006f, 0.008f);
    } else if (choice == 1 && change != 0) {
        float degrees = app->fov * 57.2958f + (float)change * 5.0f;
        degrees = clampf(degrees, 55.0f, 100.0f);
        app->fov = degrees / 57.2958f;
    } else if (choice == 2 && change != 0) {
        app->render_dist = app->render_dist + change;
        if (app->render_dist < 2) app->render_dist = 2;
        if (app->render_dist > 12) app->render_dist = 12;
        reset_streaming(app);
        if (app->state == STATE_PLAYING) {
            stream_around_player(app);
        }
    } else if (choice == 3 && change != 0) {
        /* Row 0 of the list is automatic, so the stepper cycles pack_count + 1
         * entries and the atlas is repainted to match. */
        const int slots = app->pack_count + 1;
        app->pack_choice = ((app->pack_choice + change) % slots + slots) % slots;
        texture_pack_apply(app, true);
        if (app->pack_choice == 0) {
            set_toast(app, "Texture packs: automatic search.");
        } else {
            char message[96];
            snprintf(message, sizeof(message), "Texture pack: %s", app->texture_pack);
            set_toast(app, message);
        }
    } else if (choice == 4 && change != 0) {
        int area_w = 0;
        int area_h = 0;
        window_work_area(&area_w, &area_h);
        app->window_slot =
            bg_windowsize_next_fitting(app->window_slot, change, area_w, area_h);
        if (!app->fullscreen) {
            int width = 0;
            int height = 0;
            app_window_size(app, &width, &height);
            glfwSetWindowSize(window, width, height);
            app_refresh_layout(app, window);
        }
        set_toast(app, bg_windowsize_label(app->window_slot));
    } else if (choice == 5 && change != 0) {
        app->ui_scale_slot = bg_uiscale_next(app->ui_scale_slot, change);
        app_refresh_layout(app, window);
        set_toast(app, bg_uiscale_label(app->ui_scale_slot));
    } else if (choice == 6 && (change != 0 || toggle)) {
        app->invert_y = !app->invert_y;
    } else if (choice == 7 && (change != 0 || toggle)) {
        app->fullscreen = !app->fullscreen;
        settings_apply_fullscreen(app, window);
        /* The new mode changes the framebuffer, so the layout and the viewport
         * have to follow it before the next frame is drawn. */
        app_refresh_layout(app, window);
    } else if (choice == 8 && (change != 0 || toggle)) {
        app->vsync = !app->vsync;
        glfwSwapInterval(app->vsync ? 1 : 0);
    } else if (choice == 9 && (change != 0 || toggle)) {
        app->frame_cap = bg_framecap_next(app->frame_cap);
    } else if (choice >= 10 && choice < 10 + BG_COMFORT_COUNT && (change != 0 || toggle)) {
        /* The comfort rows toggle just like the other on/off rows, and the toast
         * spells out what the view is doing now. */
        const int which = choice - 10;
        bg_comfort_toggle(&app->comfort, which);
        char message[64];
        snprintf(message, sizeof(message), "%s %s", bg_comfort_name(which),
                 bg_comfort_get(&app->comfort, which) ? "ON" : "OFF");
        set_toast(app, message);
    } else if (choice == 13 && change != 0) {
        /* The renderer re-tints from the unscaled palette, so the change shows
         * at once even in a realm whose sky never follows the sun. */
        app->brightness_step = bg_brightness_step(app->brightness_step, change);
        renderer_set_brightness(&app->renderer, bg_brightness_scale(app->brightness_step));
        renderer_set_environment(&app->renderer, app->world.dimension);
        char level[8];
        char message[32];
        bg_brightness_label(app->brightness_step, level, sizeof(level));
        snprintf(message, sizeof(message), "Brightness %s", level);
        set_toast(app, message);
    } else if (choice == 14 && change != 0) {
        app->volume_step = bg_volume_step(app->volume_step, change);
        audio_set_gain(bg_volume_effective_gain(app->volume_step, app->muted));
        char level[8];
        char message[32];
        bg_volume_label(app->volume_step, level, sizeof(level));
        snprintf(message, sizeof(message), "Volume %s", level);
        set_toast(app, message);
    } else if (choice == 15 && (change != 0 || toggle)) {
        app->muted = !app->muted;
        audio_set_gain(bg_volume_effective_gain(app->volume_step, app->muted));
        set_toast(app, app->muted ? "Sound muted." : "Sound on.");
    }
    settings_save(app);
}

static void handle_ending_input(App *app, GLFWwindow *window) {
    const bool go_on = key_pressed(app, GLFW_KEY_ENTER) ||
                       key_pressed(app, GLFW_KEY_KP_ENTER) ||
                       key_pressed(app, GLFW_KEY_ESCAPE) || app->input.mouse[0];
    if (!go_on) {
        return;
    }
    app->state = STATE_PLAYING;
    app->toast_timer = 0.0f;
    set_cursor_captured(window, true);
}

static void handle_worlds_input(App *app, GLFWwindow *window) {
    if (app->renaming) {
        if (key_pressed(app, GLFW_KEY_ENTER) || key_pressed(app, GLFW_KEY_KP_ENTER)) {
            finish_rename(app);
        } else if (key_pressed(app, GLFW_KEY_ESCAPE)) {
            app->renaming = false;
        } else if (key_pressed(app, GLFW_KEY_BACKSPACE)) {
            const size_t length = strlen(app->rename_text);
            if (length > 0) {
                app->rename_text[length - 1] = '\0';
            }
        }
        return;
    }

    if (key_pressed(app, GLFW_KEY_ESCAPE)) {
        app->state = STATE_TITLE;
        app->menu_choice = 0;
        app->world_delete_confirm = -1;
        return;
    }

    /* The window follows the selection, so the rows below are the ones on
     * screen and a click lands on the row under the pointer. */
    worlds_keep_choice_visible(app);

    /* A wheel turns the window itself rather than the choice, and the choice
     * is then pulled into the rows now on screen: Enter never plays a world the
     * player cannot see. Only whole notches are spent, so a trackpad's fraction
     * of a row waits for the rest instead of being thrown away. */
    if (app->world_wheel <= -1.0 || app->world_wheel >= 1.0) {
        const int rows = worlds_visible_rows(app);
        const int steps = (int)app->world_wheel;
        app->world_wheel -= (double)steps;
        app->world_scroll =
            bg_scrollwindow_scroll(app->world_scroll, steps, app->world_count, rows);
        app->world_choice =
            bg_scrollwindow_pick(app->world_scroll, app->world_choice, app->world_count, rows);
        app->world_delete_confirm = -1;
    }

    /* The list order is a setting of its own, so it outlives the screen. */
    if (key_pressed(app, GLFW_KEY_O)) {
        app->world_sort = bg_world_sort_next(app->world_sort);
        worlds_apply_sort(app);
        settings_save(app);
        char message[64];
        snprintf(message, sizeof(message), "World list ordered by %s.",
                 bg_world_sort_name(app->world_sort));
        set_toast(app, message);
        return;
    }

    if (app->world_count > 0) {
        if (app->world_choice < 0 || app->world_choice >= app->world_count) {
            app->world_choice = 0;
        }
        if (key_pressed(app, GLFW_KEY_N)) {
            app->renaming = true;
            snprintf(app->rename_text, sizeof(app->rename_text), "%s",
                     app->worlds[app->world_choice].name);
            set_toast(app, "Type a name, then press ENTER.");
            return;
        }
        if (key_pressed(app, GLFW_KEY_C)) {
            world_copy(app, app->world_choice);
            return;
        }
        if (key_pressed(app, GLFW_KEY_X)) {
            world_export(app, app->world_choice);
            return;
        }
        if (key_pressed(app, GLFW_KEY_B)) {
            restore_world_backup(app, app->world_choice);
            return;
        }
    }
    if (key_pressed(app, GLFW_KEY_I)) {
        world_import_scan(app);
        return;
    }

    if (app->world_count > 0 && key_pressed(app, GLFW_KEY_DELETE)) {
        if (app->world_delete_confirm == app->world_choice) {
            delete_world(app, app->world_choice);
        } else {
            app->world_delete_confirm = app->world_choice;
            set_toast(app, "Press DELETE again to erase it.");
        }
        return;
    }

    if (app->world_count > 0) {
        if (app->world_choice < 0 || app->world_choice >= app->world_count) {
            app->world_choice = 0;
        }
        for (int i = app->world_scroll; i < app->world_count; ++i) {
            if (!worlds_row_shown(app, i)) {
                break;
            }
            if (ui_hit(worlds_row_rect(app, i), app->mouse_x, app->mouse_y)) {
                app->world_choice = i;
            }
        }
        if (key_pressed(app, GLFW_KEY_UP) || key_pressed(app, GLFW_KEY_W)) {
            app->world_choice = (app->world_choice + app->world_count - 1) % app->world_count;
        }
        if (key_pressed(app, GLFW_KEY_DOWN) || key_pressed(app, GLFW_KEY_S)) {
            app->world_choice = (app->world_choice + 1) % app->world_count;
        }
    }

    if (app->input.mouse[0]) {
        for (int i = app->world_scroll; i < app->world_count; ++i) {
            if (!worlds_row_shown(app, i)) {
                break;
            }
            if (!ui_hit(worlds_delete_rect(app, i), app->mouse_x, app->mouse_y)) {
                continue;
            }
            if (app->world_delete_confirm == i) {
                delete_world(app, i);
            } else {
                app->world_delete_confirm = i;
                set_toast(app, "Click DELETE again to erase it.");
            }
            return;
        }
        app->world_delete_confirm = -1;

        if (ui_hit(worlds_button_rect(app, 0), app->mouse_x, app->mouse_y)) {
            begin_create(app);
            return;
        }
        if (ui_hit(worlds_button_rect(app, 1), app->mouse_x, app->mouse_y)) {
            world_import_scan(app);
            return;
        }
        if (ui_hit(worlds_button_rect(app, 2), app->mouse_x, app->mouse_y)) {
            app->state = STATE_TITLE;
            app->menu_choice = 0;
            app->world_delete_confirm = -1;
            return;
        }
    }

    bool play = key_pressed(app, GLFW_KEY_ENTER) || key_pressed(app, GLFW_KEY_KP_ENTER);
    if (app->input.mouse[0]) {
        for (int i = 0; i < app->world_count; ++i) {
            if (ui_hit(worlds_row_rect(app, i), app->mouse_x, app->mouse_y)) {
                app->world_choice = i;
                play = true;
            }
        }
    }
    if (play && app->world_count > 0 && !load_game(app, window)) {
        set_toast(app, "That world could not be opened.");
    }
}

static void handle_create_input(App *app, GLFWwindow *window) {
    if (key_pressed(app, GLFW_KEY_ESCAPE)) {
        app->state = STATE_TITLE;
        app->menu_choice = 0;
        return;
    }

    if (app->input.mouse[0]) {
        for (int i = 0; i < 3; ++i) {
            if (!ui_hit(create_field_rect(app, i), app->mouse_x, app->mouse_y)) {
                continue;
            }
            app->create_choice = i;
            if (i == 2) {
                app->create_dimension = app->create_dimension == BG_UPPERWORLD
                                            ? BG_UNDERWORLD
                                            : BG_UPPERWORLD;
            }
        }
        const UiRect button = create_button_rect(app);
        if (ui_hit(button, app->mouse_x, app->mouse_y)) {
            app->create_choice = 3;
            start_new_world(app, window);
            return;
        }
    }

    if (key_pressed(app, GLFW_KEY_TAB) || key_pressed(app, GLFW_KEY_UP) ||
        key_pressed(app, GLFW_KEY_DOWN)) {
        app->create_choice = (app->create_choice + 1) % 4;
    }
    if (app->create_choice == 2 &&
        (key_pressed(app, GLFW_KEY_LEFT) || key_pressed(app, GLFW_KEY_RIGHT) ||
         key_pressed(app, GLFW_KEY_SPACE))) {
        app->create_dimension = app->create_dimension == BG_UPPERWORLD ? BG_UNDERWORLD
                                                                      : BG_UPPERWORLD;
        return;
    }
    if (key_pressed(app, GLFW_KEY_BACKSPACE)) {
        if (app->create_choice == 0) {
            const size_t length = strlen(app->name_text);
            if (length > 0) {
                app->name_text[length - 1] = '\0';
            }
        } else if (app->create_choice == 1) {
            const size_t length = strlen(app->seed_text);
            if (length > 0) {
                app->seed_text[length - 1] = '\0';
            }
        }
    }
    if (key_pressed(app, GLFW_KEY_ENTER) || key_pressed(app, GLFW_KEY_KP_ENTER)) {
        start_new_world(app, window);
    }
}

static void handle_pause_input(App *app, GLFWwindow *window) {
    if (app->show_help) {
        const int pages = help_page_count(app);
        if (key_pressed(app, GLFW_KEY_LEFT) || key_pressed(app, GLFW_KEY_A)) {
            app->help_page = bg_help_clamp_page(app->help_page - 1, pages);
        }
        if (key_pressed(app, GLFW_KEY_RIGHT) || key_pressed(app, GLFW_KEY_D)) {
            app->help_page = bg_help_clamp_page(app->help_page + 1, pages);
        }
        /* The first ESC closes the panel; the game stays paused. */
        if (key_pressed(app, GLFW_KEY_H) || key_pressed(app, GLFW_KEY_ESCAPE) ||
            key_pressed(app, GLFW_KEY_ENTER) || key_pressed(app, GLFW_KEY_KP_ENTER)) {
            app->show_help = false;
        }
        return;
    }

    for (int i = 0; i < 4; ++i) {
        if (ui_hit(pause_button_rect(app, i), app->mouse_x, app->mouse_y)) {
            app->pause_choice = i;
        }
    }
    if (key_pressed(app, GLFW_KEY_UP) || key_pressed(app, GLFW_KEY_W)) {
        app->pause_choice = (app->pause_choice + 3) % 4;
    }
    if (key_pressed(app, GLFW_KEY_DOWN) || key_pressed(app, GLFW_KEY_S)) {
        app->pause_choice = (app->pause_choice + 1) % 4;
    }
    if (key_pressed(app, GLFW_KEY_H)) {
        app->show_help = true;
        app->help_page = 0;
        return;
    }
    if (key_pressed(app, GLFW_KEY_ESCAPE)) {
        app->state = STATE_PLAYING;
        app->show_help = false;
        set_cursor_captured(window, true);
        return;
    }

    bool activate = key_pressed(app, GLFW_KEY_ENTER) || key_pressed(app, GLFW_KEY_KP_ENTER);
    if (app->input.mouse[0]) {
        for (int i = 0; i < 4; ++i) {
            if (ui_hit(pause_button_rect(app, i), app->mouse_x, app->mouse_y)) {
                app->pause_choice = i;
                activate = true;
            }
        }
    }
    if (!activate) {
        return;
    }
    if (app->pause_choice == 0) {
        app->state = STATE_PLAYING;
        app->show_help = false;
        set_cursor_captured(window, true);
    } else if (app->pause_choice == 1) {
        save_and_title(app, window);
    } else if (app->pause_choice == 2) {
        app->settings_return = STATE_PAUSED;
        app->settings_choice = 0;
        settings_open(app);
        app->state = STATE_SETTINGS;
        set_cursor_captured(window, false);
    } else {
        save_active_world(app);
        glfwSetWindowShouldClose(window, GLFW_TRUE);
    }
}

static void mine_tick(App *app, float dt) {
    int bx = 0;
    int by = 0;
    int bz = 0;
    BlockId type = BG_AIR;
    int normal[3] = { 0, 0, 0 };
    if (!player_raycast(&app->player, &app->world, 6.0f, &bx, &by, &bz, &type, normal) ||
        !block_breakable(type)) {
        app->mine_progress = 0.0f;
        return;
    }

    const BgStack *held = &app->player.inventory[app->player.selected];
    const uint16_t item = held->count > 0 ? held->item : BG_AIR;
    const int need = block_pick_tier(type);
    const int have = item_pick_tier(item);
    if (need > have) {
        app->mine_progress = 0.0f;
        if (app->mine_hint_timer <= 0.0f) {
            char message[96];
            snprintf(message, sizeof(message), "%s needs a %s.",
                     item_name((uint16_t)type),
                     need >= 2 ? "stone pickaxe" : "pickaxe");
            set_toast(app, message);
            app->mine_hint_timer = 3.0f;
        }
        return;
    }

    if (bx != app->mine_x || by != app->mine_y || bz != app->mine_z) {
        app->mine_x = bx;
        app->mine_y = by;
        app->mine_z = bz;
        app->mine_progress = 0.0f;
    }

    const float hardness = block_hardness(type);
    if (hardness <= 0.0f) {
        app->mine_progress = 0.0f;
        return;
    }
    const float speed = need > 0 ? item_pick_speed(item) : 1.0f;
    app->mine_progress += dt * speed / hardness;
    if (app->mine_progress < 1.0f) {
        return;
    }

    app->mine_progress = 0.0f;
    /* Breaking a block is work: a long dig empties the bar. */
    bg_hunger_exhaust(&app->player.hunger, 0.02f);
    world_set_block(&app->world, bx, by, bz, BG_AIR);
    if (type == BG_CHEST) {
        /* A broken chest spills whatever it was holding. */
        BgContainer *container = world_container_at(&app->world, bx, by, bz, false);
        if (container) {
            for (int i = 0; i < CHEST_SLOTS; ++i) {
                BgStack *slot = &container->slots[i];
                if (slot->count == 0) {
                    continue;
                }
                if (!world_drop_item(app->drops, &app->drop_count, &app->player, slot->item,
                                     slot->count)) {
                    bg_pickup_give(app->drops, &app->drop_count, &app->player, slot->item,
                                   slot->count);
                }
                slot->item = BG_AIR;
                slot->count = 0;
                slot->damage = 0;
            }
        }
        world_container_remove(&app->world, bx, by, bz);
    }
    remesh_near(app, bx, by, bz);
    uint16_t drop_item = BG_AIR;
    int drop_amount = 0;
    if (block_drop(type, &drop_item, &drop_amount)) {
        /* A full pack throws the block on the ground instead of eating it. */
        bg_pickup_give(app->drops, &app->drop_count, &app->player, drop_item, drop_amount);
    }

    /* Picks wear with every block they break, and go dull at the last point. */
    BgStack *tool = &app->player.inventory[app->player.selected];
    if (tool->count > 0 && item_durability_max(tool->item) > 0) {
        if (item_wear(tool, 1)) {
            char message[96];
            snprintf(message, sizeof(message), "Your %s broke.", item_name(tool->item));
            tool->item = BG_AIR;
            tool->count = 0;
            tool->damage = 0;
            set_toast(app, message);
        }
    }
    audio_play(BG_SOUND_BREAK);
}

static void render_mining(App *app) {
    if (app->mine_progress <= 0.0f || app->mine_progress >= 1.0f) {
        return;
    }
    BgUi ui;
    memset(&ui, 0, sizeof(ui));

    const float w = (float)app->width;
    const float h = (float)app->height;
    const float bw = 64.0f;
    const float bh = 6.0f;
    const float x = w * 0.5f - bw * 0.5f;
    const float y = h * 0.5f + 24.0f;

    const float border[4] = { 0.04f, 0.04f, 0.05f, 0.90f };
    ui_rect(&ui, x - 2.0f, y - 2.0f, bw + 4.0f, bh + 4.0f, border);
    const float track[4] = { 0.16f, 0.16f, 0.17f, 0.95f };
    ui_rect(&ui, x, y, bw, bh, track);
    const float fill[4] = { 0.94f, 0.86f, 0.44f, 0.97f };
    ui_rect(&ui, x, y, bw * app->mine_progress, bh, fill);

    renderer_draw_ui(&app->renderer, &ui);
    ui_free(&ui);
}

static bool boss_alive(const App *app) {
    for (int i = 0; i < MAX_MOBS; ++i) {
        if (app->mobs.mobs[i].alive &&
            app->mobs.mobs[i].type == (uint8_t)MOB_CINDER_ALPHA) {
            return true;
        }
    }
    return false;
}

static bool sovereign_alive(const App *app) {
    for (int i = 0; i < MAX_MOBS; ++i) {
        if (app->mobs.mobs[i].alive &&
            app->mobs.mobs[i].type == (uint8_t)MOB_CINDER_SOVEREIGN) {
            return true;
        }
    }
    return false;
}

static void open_chest_at(App *app, int x, int y, int z, GLFWwindow *window) {
    BgContainer *container = world_container_at(&app->world, x, y, z, true);
    if (!container) {
        return;
    }
    app->open_chest = (int)(container - app->world.containers);
    app->show_inventory = false;
    stash_cursor(app);
    set_cursor_captured(window, false);
}

/* The Emberheart only answers in the deep: struck against a rift frame it
 * opens a way into the Cinderhold. Kept apart from the input loop so the
 * right click's own path can be driven headlessly. */
static void strike_emberheart(App *app, bool looking, BlockId looked, int bx, int by, int bz) {
    if (app->world.dimension != BG_UNDERWORLD) {
        set_toast(app, "The Emberheart is quiet outside the deep.");
    } else if (!looking || looked != BG_VOIDSTONE) {
        set_toast(app, "Strike the Emberheart against a voidstone frame.");
    } else if (cinder_gate_open(&app->world, bx, by, bz)) {
        app->world.cinder_open = true;
        remesh_near(app, bx, by, bz);
        audio_play(BG_SOUND_RIFT);
        set_toast(app, "The frame drinks the fire. The Cinderhold is open.");
        save_active_world(app);
    } else {
        set_toast(app, "A gate needs a 4x5 voidstone frame, hollow in the middle.");
    }
}

/* Player movement, mobs and loose items all run on the fixed clock. One-shot
 * key actions stay per frame so a press is never handled twice. */
static void step_physics(App *app, float dt) {
    const int steps = timestep_advance(&app->timestep, (double)dt);
    for (int i = 0; i < steps; ++i) {
        const int health_before = app->player.health;
        app->prev_x = app->player.x;
        app->prev_y = app->player.y;
        app->prev_z = app->player.z;
        player_update(&app->player, (float)BG_PHYSICS_STEP, &app->input, &app->bindings,
                      &app->world);
        /* The stride clock follows the ground actually covered, so the sway is
         * tied to walking rather than to the frame rate. */
        const float walked_x = app->player.x - app->prev_x;
        const float walked_z = app->player.z - app->prev_z;
        app->bob_phase +=
            bg_comfort_bob_advance(sqrtf(walked_x * walked_x + walked_z * walked_z));
        const BgHungerTick hunger =
            bg_hunger_tick(&app->player.hunger, app->player.health, 20, (float)BG_PHYSICS_STEP);
        if (hunger.heal > 0) {
            app->player.health += hunger.heal;
            if (app->player.health > 20) {
                app->player.health = 20;
            }
        }
        if (hunger.damage > 0) {
            app->player.last_harm = BG_HARM_STARVE;
            app->player.last_harm_mob = 0;
            app->player.health -= hunger.damage;
        }
        mobs_update(&app->mobs, &app->world, &app->player, (float)BG_PHYSICS_STEP);
        drops_update(app->drops, &app->drop_count, &app->world, &app->player,
                     (float)BG_PHYSICS_STEP);
        if (app->player.health < health_before) {
            audio_play(BG_SOUND_HURT);
            app->shake_timer = BG_COMFORT_SHAKE_SECONDS;
        }
    }
}

static void update_playing(App *app, float dt, GLFWwindow *window) {
    /* Dead: the world is frozen under the card until the timer runs out. */
    if (app->death_timer > 0.0f) {
        app->death_timer -= dt;
        if (app->death_timer <= 0.0f) {
            respawn(app);
        }
        return;
    }

    /* The compass scans loaded chunks, so it is refreshed twice a second
     * rather than every frame. */
    app->landmark_timer -= dt;
    if (app->landmark_timer <= 0.0f) {
        app->landmark_timer = 0.5f;
        BgLandmark found;
        if (world_nearest_landmark(&app->world, app->player.x, app->player.y, app->player.z,
                                   160, &found)) {
            app->landmark = found;
        } else {
            app->landmark.kind = BG_LANDMARK_NONE;
        }
    }

    if (key_pressed(app, GLFW_KEY_F3)) {
        app->show_debug = !app->show_debug;
    }

    if (app->open_chest >= 0) {
        handle_chest_input(app, window);
        mobs_update(&app->mobs, &app->world, &app->player, dt);
        drops_update(app->drops, &app->drop_count, &app->world, &app->player, dt);
        if (app->player.health <= 0) {
            begin_death(app);
        }
        return;
    }

    /* The controls panel pauses with it, so nothing can hurt the player while
     * they are reading their own keys. */
    if (key_pressed(app, GLFW_KEY_H)) {
        app->state = STATE_PAUSED;
        app->pause_choice = 0;
        app->show_help = true;
        app->help_page = 0;
        app->show_inventory = false;
        app->mine_progress = 0.0f;
        set_cursor_captured(window, false);
        return;
    }

    if (key_pressed(app, GLFW_KEY_ESCAPE)) {
        app->state = STATE_PAUSED;
        app->pause_choice = 0;
        app->show_inventory = false;
        app->mine_progress = 0.0f;
        set_cursor_captured(window, false);
        return;
    }

    if (app->mine_hint_timer > 0.0f) {
        app->mine_hint_timer -= dt;
    }

    if (app->shake_timer > 0.0f) {
        app->shake_timer -= dt;
        if (app->shake_timer < 0.0f) {
            app->shake_timer = 0.0f;
        }
    }

    if (action_pressed(app, BG_ACTION_INVENTORY)) {
        app->show_inventory = true;
        app->craft_choice = 0;
        app->mine_progress = 0.0f;
        set_cursor_captured(window, false);
        return;
    }
    if (app->show_inventory) {
        handle_inventory_input(app, window);
        const int before = app->player.health;
        mobs_update(&app->mobs, &app->world, &app->player, dt);
        drops_update(app->drops, &app->drop_count, &app->world, &app->player, dt);
        quest_check(app);
        if (app->player.health < before) {
            audio_play(BG_SOUND_HURT);
        }
        if (app->player.health <= 0) {
            begin_death(app);
        }
        return;
    }

    const float look_speed = app->sensitivity;
    app->player.yaw += (float)app->input.mouse_dx * look_speed;
    app->player.pitch += (float)app->input.mouse_dy * look_speed *
                         (app->invert_y ? 1.0f : -1.0f);
    /* The right stick turns at a steady rate instead of in mouse pixels. */
    app->player.yaw += app->pad_look_x * BG_PAD_LOOK_RATE * dt;
    app->player.pitch += app->pad_look_y * BG_PAD_LOOK_RATE * dt *
                         (app->invert_y ? -1.0f : 1.0f);
    if (app->player.pitch > 1.5533f) app->player.pitch = 1.5533f;
    if (app->player.pitch < -1.5533f) app->player.pitch = -1.5533f;
    app->input.mouse_dx = 0;
    app->input.mouse_dy = 0;

    for (int i = 0; i < 9; ++i) {
        if (key_pressed(app, GLFW_KEY_1 + i)) {
            app->player.selected = i;
        }
    }

    step_physics(app, dt);

    if (app->input.mouse_held[0]) {
        const int mob_index = mobs_pick(&app->mobs, &app->world, &app->player, 4.0f);
        if (mob_index >= 0) {
            app->mine_progress = 0.0f;
            if (app->input.mouse[0]) {
                MobType killed = MOB_TYPE_COUNT;
                const float dir_x = cosf(app->player.yaw);
                const float dir_z = sinf(app->player.yaw);
                audio_play(BG_SOUND_HIT);
                if (mobs_damage(&app->mobs, mob_index, 6, dir_x, dir_z, &killed)) {
                    BgStack mob_drops_out[MAX_MOB_DROPS];
                    const int drop_total = mob_drops(killed, mob_drops_out);
                    for (int i = 0; i < drop_total; ++i) {
                        if (killed == MOB_CINDER_ALPHA ||
                            killed == MOB_CINDER_SOVEREIGN) {
                            bg_pickup_give(app->drops, &app->drop_count, &app->player,
                                           mob_drops_out[i].item, mob_drops_out[i].count);
                        } else if (!world_drop_item(app->drops, &app->drop_count, &app->player,
                                                    mob_drops_out[i].item,
                                                    mob_drops_out[i].count)) {
                            bg_pickup_give(app->drops, &app->drop_count, &app->player,
                                           mob_drops_out[i].item, mob_drops_out[i].count);
                        }
                    }
                    char message[96];
                    snprintf(message, sizeof(message), "%s defeated", mob_name(killed));
                    set_toast(app, message);
                    if (killed == MOB_CINDER_ALPHA) {
                        app->world.boss_defeated = true;
                        app->world.quest_stage = 3;
                        audio_play(BG_SOUND_WIN);
                        set_toast(app, "The Cinder Alpha falls. Take the Emberheart home.");
                    } else if (killed == MOB_CINDER_SOVEREIGN) {
                        app->world.cinder_boss_defeated = true;
                        save_active_world(app);
                        audio_play(BG_SOUND_WIN);
                        set_toast(app,
                                  "The Sovereign is unmade. Its core still burns: "
                                  "reforge it at a table.");
                    } else {
                        audio_play(BG_SOUND_BREAK);
                    }
                }
            }
        } else {
            mine_tick(app, dt);
        }
    } else {
        app->mine_progress = 0.0f;
    }

    if (app->input.mouse[1]) {
        BgStack *held = &app->player.inventory[app->player.selected];
        BlockId block = BG_AIR;
        int bx = 0, by = 0, bz = 0;
        BlockId looked = BG_AIR;
        int normal[3] = { 0, 0, 0 };
        const bool looking = player_raycast(&app->player, &app->world, 6.0f, &bx, &by, &bz,
                                            &looked, normal);

        if (looking && looked == BG_CHEST && !(held->count > 0 && item_block(held->item, &block))) {
            open_chest_at(app, bx, by, bz, window);
            return;
        }
        if (looking && looked == BG_PORTAL && held->count > 0 &&
            held->item == BG_ITEM_RIFT_KEY) {
            inventory_remove(app->player.inventory, BG_ITEM_RIFT_KEY, 1);
            if (app->world.quest_stage < 2) {
                app->world.quest_stage = 2;
            }
            set_toast(app, "The key sinks in. Something stirs below.");
            audio_play(BG_SOUND_RIFT);
        } else if (held->count > 0 && item_block(held->item, &block)) {
            int px = 0, py = 0, pz = 0;
            if (player_place(&app->player, &app->world, block, &px, &py, &pz)) {
                if (block == BG_CHEST) {
                    world_container_at(&app->world, px, py, pz, true);
                }
                remesh_near(app, px, py, pz);
                held->count--;
                if (held->count == 0) {
                    held->item = BG_AIR;
                }
                audio_play(BG_SOUND_PLACE);
            }
        } else if (held->count > 0 && held->item == BG_ITEM_EMBERHEART) {
            strike_emberheart(app, looking, looked, bx, by, bz);
        } else if (held->count > 0 && held->item == BG_ITEM_EMBER_SHARD) {
            /* An ember shard struck against a voidstone frame lights the rift. */
            if (looking && looked == BG_VOIDSTONE) {
                int cx = 0, cy = 0, cz = 0, axis = 0;
                const RiftFire fire = rift_ignite(&app->world, bx, by, bz, &cx, &cy, &cz, &axis);
                if (fire == RIFT_OPENED) {
                    inventory_remove(app->player.inventory, BG_ITEM_EMBER_SHARD, 1);
                    remesh_near(app, axis == 0 ? cx + 1 : cx, cy + 2,
                                axis == 0 ? cz : cz + 1);
                    set_toast(app, "The rift tears open.");
                    audio_play(BG_SOUND_RIFT);
                } else if (fire == RIFT_ALREADY_OPEN) {
                    set_toast(app, "The rift is already open.");
                } else {
                    set_toast(app, "A rift needs a 4x5 voidstone frame, hollow in the middle.");
                }
            }
        }
    }

    if (action_pressed(app, BG_ACTION_DROP)) {
        throw_selected(app);
    }

    if (action_pressed(app, BG_ACTION_EAT)) {
        /* Cooked meals are eaten before raw ones, so a full pack still spends
         * its best food instead of chewing through the meat first. */
        const uint16_t food = bg_hunger_best_food(app->player.inventory, INVENTORY_SLOTS);
        if (!bg_hunger_can_eat(&app->player.hunger)) {
            set_toast(app, "Not hungry.");
        } else if (food != BG_AIR && bg_hunger_eat(&app->player.hunger, food)) {
            inventory_remove(app->player.inventory, food, 1);
            char message[64];
            snprintf(message, sizeof(message), "Ate %s.", item_name(food));
            set_toast(app, message);
        } else {
            set_toast(app, "Nothing to eat.");
        }
    }

    quest_check(app);

    /* The world keeps its own clock, so a save restores the same hour. */
    app->world.time_of_day += dt / DAY_LENGTH;
    if (app->world.time_of_day >= 1.0f) {
        app->world.time_of_day -= 1.0f;
    }
    app->autosave_timer += dt;
    if (app->autosave_timer >= AUTOSAVE_SECONDS) {
        app->autosave_timer = 0.0f;
        /* Only a write that landed may be called an autosave, and only when no
         * newer message (a refusal, or the save that worked again) is up. */
        if (save_active_world(app) && app->toast_timer <= 0.0f) {
            set_toast(app, "Autosaved.");
        }
    }

    pump_remesh(app);
    stream_around_player(app);
    pump_stream(app);

    const BlockId at_feet = world_get_block(&app->world, (int)floorf(app->player.x),
                                            (int)floorf(app->player.y + 0.5f),
                                            (int)floorf(app->player.z));
    const BlockId at_eye = world_get_block(&app->world, (int)floorf(app->player.x),
                                           (int)floorf(app->player.y + EYE_HEIGHT),
                                           (int)floorf(app->player.z));
    const bool on_rift = block_portal(at_feet) || block_portal(at_eye);
    const bool on_cinder_gate = block_cinder_gate(at_feet) || block_cinder_gate(at_eye);
    if (!app->travel_armed && (on_rift || on_cinder_gate)) {
        app->travel_armed = true;
        if (on_cinder_gate) {
            if (app->world.dimension == BG_CINDERHOLD) {
                travel_from_cinderhold(app);
            } else {
                travel_to_cinderhold(app);
            }
        } else {
            travel(app);
            if (app->world.quest_stage == 3 && app->world.boss_defeated &&
                app->world.dimension == BG_UPPERWORLD) {
                app->world.quest_stage = 4;
                save_active_world(app);
                app->state = STATE_ENDING;
                app->ending_timer = 0.0f;
                app->toast_timer = 0.0f;
                set_cursor_captured(window, false);
                audio_play(BG_SOUND_WIN);
                return;
            }
        }
    } else if (!on_rift && !on_cinder_gate) {
        app->travel_armed = false;
    }

    if (app->world.dimension == BG_UNDERWORLD && app->world.quest_stage >= 2 &&
        !app->world.boss_defeated && !boss_alive(app)) {
        if (mobs_spawn_boss(&app->mobs, &app->world, app->player.x, app->player.y,
                            app->player.z)) {
            set_toast(app, "The Cinder Alpha awakens.");
            audio_play(BG_SOUND_BOSS);
        }
    }

    if (app->world.dimension == BG_CINDERHOLD && !app->world.cinder_boss_defeated &&
        !sovereign_alive(app)) {
        if (mobs_spawn_cinder_boss(&app->mobs, &app->world, 0.5f, (float)CINDERHOLD_FLOOR,
                                   0.5f)) {
            set_toast(app, "The Cinder Sovereign rises.");
            audio_play(BG_SOUND_BOSS);
        }
    }

    if (app->player.health <= 0) {
        begin_death(app);
    }
}

/* F2: grab the finished frame (UI included) and write it beside the saves.
 * glReadPixels hands back bottom-up RGBA, which is exactly BMP row order. */
static void take_screenshot(App *app, GLFWwindow *window) {
    int width = 0;
    int height = 0;
    glfwGetFramebufferSize(window, &width, &height);
    if (width <= 0 || height <= 0) {
        return;
    }

    const size_t bytes = (size_t)width * (size_t)height * 4u;
    unsigned char *pixels = (unsigned char *)malloc(bytes);
    if (!pixels) {
        set_toast(app, "Not enough memory for a screenshot.");
        return;
    }

    glPixelStorei(GL_PACK_ALIGNMENT, 1);
    glReadPixels(0, 0, width, height, GL_RGBA, GL_UNSIGNED_BYTE, pixels);

#ifdef _WIN32
    _mkdir("screenshots");
#else
    mkdir("screenshots", 0755);
#endif

    char path[80];
    const bool saved = screenshot_next_path("screenshots", path, sizeof(path)) &&
                       screenshot_write_bmp(path, width, height, pixels);
    free(pixels);

    if (saved) {
        char message[112];
        snprintf(message, sizeof(message), "Saved %s", path);
        set_toast(app, message);
    } else {
        set_toast(app, "The screenshot could not be saved.");
    }
}

static void draw_world(App *app) {
    /* A teleport (rift, respawn, load) is not a movement to blend. */
    const float jump_x = app->player.x - app->prev_x;
    const float jump_y = app->player.y - app->prev_y;
    const float jump_z = app->player.z - app->prev_z;
    if (jump_x * jump_x + jump_y * jump_y + jump_z * jump_z > 16.0f) {
        snap_render_history(app);
    }
    const float alpha = render_alpha(app);

    BgCamera camera;
    camera.x = bg_lerp(app->prev_x, app->player.x, alpha);
    camera.y = bg_lerp(app->prev_y, app->player.y, alpha) + EYE_HEIGHT;
    camera.z = bg_lerp(app->prev_z, app->player.z, alpha);
    /* Both comfort effects are pure camera offsets, so switching them off leaves
     * the view exactly where it would have been without them. */
    const float walk_speed =
        sqrtf(app->player.vx * app->player.vx + app->player.vz * app->player.vz);
    const BgBob bob = bg_comfort_bob(app->bob_phase, walk_speed, app->comfort.bob);
    if (bob.height != 0.0f || bob.sideways != 0.0f) {
        camera.y += bob.height;
        camera.x += -sinf(app->player.yaw) * bob.sideways;
        camera.z += cosf(app->player.yaw) * bob.sideways;
    }
    camera.alpha = alpha;
    camera.yaw = app->player.yaw;
    camera.pitch = app->player.pitch;
    const BgShake shake = bg_comfort_shake(app->shake_timer, app->comfort.shake);
    camera.yaw += shake.yaw;
    camera.pitch += shake.pitch;
    camera.fov = app->fov;
    camera.aspect = app->frame_height > 0
                        ? (float)app->frame_width / (float)app->frame_height
                        : 16.0f / 9.0f;
    camera.near_plane = 0.1f;
    camera.far_plane = 400.0f;

    renderer_set_time(&app->renderer, app->world.time_of_day);
    renderer_draw(&app->renderer, &camera);
    renderer_draw_drops(&app->renderer, &camera, app->drops, app->drop_count);
    renderer_draw_mobs(&app->renderer, &camera, &app->mobs);
}

int main(void) {
    crash_install();
    glfwSetErrorCallback(on_glfw_error);

    if (!glfwInit()) {
        fprintf(stderr, "Failed to initialise GLFW\n");
        return 1;
    }

    glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 3);
    glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 3);
    glfwWindowHint(GLFW_OPENGL_PROFILE, GLFW_OPENGL_CORE_PROFILE);
#ifdef __APPLE__
    glfwWindowHint(GLFW_OPENGL_FORWARD_COMPAT, GLFW_TRUE);
#endif
    glfwWindowHint(GLFW_SAMPLES, 4);

    GLFWwindow *window = glfwCreateWindow(1280, 720, "BlockForge " BFC_VERSION, NULL, NULL);
    if (!window) {
        fprintf(stderr, "Failed to create a window with OpenGL 3.3\n");
        glfwTerminate();
        return 1;
    }
    glfwMakeContextCurrent(window);
    glfwSwapInterval(1);

    memset(&g_app, 0, sizeof(g_app));
    g_app.state = STATE_TITLE;
    g_app.menu_choice = 1;
    g_app.world_choice = 0;
    g_app.active_world = -1;
    g_app.world_delete_confirm = -1;
    g_app.open_chest = -1;
    g_app.rebind_action = -1;
    g_app.ending_timer = 0.0f;
    g_app.create_dimension = BG_UPPERWORLD;
    snprintf(g_app.name_text, sizeof(g_app.name_text), "My World");
    snprintf(g_app.seed_text, sizeof(g_app.seed_text), "1337");
    g_app.ui_scale_slot = bg_uiscale_default();
    g_app.window_slot = bg_windowsize_find(1280, 720);
    if (g_app.window_slot < 0) {
        g_app.window_slot = 0;
    }
    app_layout(&g_app, 1280, 720);
    g_app.last_cx = 0x7FFFFFF;
    g_app.last_cz = 0x7FFFFFF;

    world_init(&g_app.world);
    world_set_seed(&g_app.world, 1337u);
    player_init(&g_app.player);
    mobs_init(&g_app.mobs);

    /* renderer_init paints the atlas, so the saved pack has to be pinned first.
     * Settings also carry the window size and the interface scale. */
    ensure_world_dir();
    settings_load(&g_app);
    audio_set_gain(bg_volume_effective_gain(g_app.volume_step, g_app.muted));
    texture_packs_refresh(&g_app);
    texture_pack_apply(&g_app, false);

    int area_w = 0;
    int area_h = 0;
    window_work_area(&area_w, &area_h);
    g_app.window_slot = bg_windowsize_fitting(g_app.window_slot, area_w, area_h);
    int window_w = 0;
    int window_h = 0;
    app_window_size(&g_app, &window_w, &window_h);
    glfwSetWindowSize(window, window_w, window_h);
    /* The saved display mode is applied before the first layout so fullscreen
     * starts on the monitor's framebuffer, not the default window's. */
    settings_apply_fullscreen(&g_app, window);

    if (!renderer_init(&g_app.renderer)) {
        fprintf(stderr, "Renderer initialisation failed\n");
        glfwDestroyWindow(window);
        glfwTerminate();
        return 1;
    }

    /* renderer_init painted the atlas and set a neutral environment; the saved
     * brightness is applied over it before the first frame. */
    renderer_set_brightness(&g_app.renderer, bg_brightness_scale(g_app.brightness_step));
    renderer_set_environment(&g_app.renderer, BG_UPPERWORLD);
    app_refresh_layout(&g_app, window);
#ifdef BG_ASYNC_CHUNKS
    g_app.chunk_worker = chunkworker_create(generate_chunk_offthread, &g_app);
    if (!g_app.chunk_worker) {
        fprintf(stderr, "Chunk worker unavailable; generating on the main thread\n");
    }
#endif
    glfwSwapInterval(g_app.vsync ? 1 : 0);
    audio_init();
    worlds_read_index(&g_app);
    worlds_import_legacy(&g_app);
    worlds_apply_sort(&g_app);
    g_app.menu_choice = g_app.world_count > 0 ? 0 : 1;

    glfwSetKeyCallback(window, on_key);
    glfwSetCharCallback(window, on_char);
    glfwSetMouseButtonCallback(window, on_mouse_button);
    glfwSetCursorPosCallback(window, on_cursor);
    glfwSetScrollCallback(window, on_scroll);
    glfwSetFramebufferSizeCallback(window, on_framebuffer_size);
    glfwSetWindowFocusCallback(window, on_focus);

    double previous = glfwGetTime();
    while (!glfwWindowShouldClose(window)) {
        glfwPollEvents();

        const double now = glfwGetTime();
        const double frame_start = now;
        float dt = (float)(now - previous);
        previous = now;
        if (dt > 0.1f) {
            dt = 0.1f;
        }
        g_app.time += dt;
        if (g_app.toast_timer > 0.0f) {
            g_app.toast_timer -= dt;
        }
        crash_snapshot();
        update_gamepad(&g_app);

        if (key_pressed(&g_app, GLFW_KEY_F2)) {
            g_app.screenshot_pending = true;
        }

        if (g_app.state == STATE_TITLE) {
            handle_title_input(&g_app, window);
        } else if (g_app.state == STATE_WORLDS) {
            handle_worlds_input(&g_app, window);
        } else if (g_app.state == STATE_CREATE) {
            handle_create_input(&g_app, window);
        } else if (g_app.state == STATE_SETTINGS) {
            handle_settings_input(&g_app, window);
        } else if (g_app.state == STATE_LOADING) {
            update_loading(&g_app, window);
        } else if (g_app.state == STATE_PAUSED) {
            handle_pause_input(&g_app, window);
        } else if (g_app.state == STATE_ENDING) {
            g_app.ending_timer += dt;
            handle_ending_input(&g_app, window);
        } else {
            update_playing(&g_app, dt, window);
        }

        g_app.fps = dt > 0.0001f ? dt : g_app.fps;

        glClearColor(0.05f, 0.06f, 0.09f, 1.0f);
        glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);

        if (g_app.state == STATE_TITLE) {
            render_title(&g_app);
        } else if (g_app.state == STATE_WORLDS) {
            render_worlds(&g_app);
        } else if (g_app.state == STATE_CREATE) {
            render_create(&g_app);
        } else if (g_app.state == STATE_SETTINGS) {
            render_settings(&g_app);
        } else if (g_app.state == STATE_LOADING) {
            render_loading(&g_app);
        } else {
            draw_world(&g_app);
            render_hurt_flash(&g_app);
            renderer_draw_hud(&g_app.renderer, &g_app.player);
            render_mining(&g_app);
            render_toast(&g_app);
            render_compass(&g_app);
            if (g_app.death_timer > 0.0f) {
                render_death(&g_app);
            }
            if (g_app.show_debug) {
                render_debug(&g_app);
            }
            if (g_app.open_chest >= 0) {
                render_chest(&g_app);
            } else if (g_app.show_inventory) {
                render_inventory(&g_app);
            }
            if (g_app.state == STATE_PAUSED) {
                render_pause(&g_app);
            } else if (g_app.state == STATE_ENDING) {
                render_ending(&g_app);
            }
        }

        /* Read the framebuffer after the UI is drawn but before the swap. */
        if (g_app.screenshot_pending) {
            g_app.screenshot_pending = false;
            take_screenshot(&g_app, window);
        }

        /* Measured before the swap, so a wait for the display is not counted as
         * work the game did. The budget follows VSync and the frame cap. */
        framestats_set_budget(&g_app.frame_stats,
                              g_app.vsync ? 0 : bg_framecap_hz(g_app.frame_cap));
        const double frame_seconds = glfwGetTime() - frame_start;
        framestats_push(&g_app.frame_stats, frame_seconds);
        /* Only play runs the chunk pumps; a menu frame would otherwise teach
         * the governor about time it never spends on terrain. */
        if (g_app.state == STATE_PLAYING) {
            bg_governor_frame(&g_app.governor, frame_seconds,
                              1.0 / (double)framestats_budget_hz(&g_app.frame_stats));
        }

        glfwSwapBuffers(window);

        /* VSync already paces the swap. Without it, wait out whatever is left
         * of the frame budget so an uncapped GPU is not asked for thousands of
         * frames a second. Events are still delivered while waiting. */
        if (!g_app.vsync) {
            const double spent = glfwGetTime() - frame_start;
            const double delay = bg_framecap_delay(spent, bg_framecap_hz(g_app.frame_cap));
            if (delay > 0.0) {
                glfwWaitEventsTimeout(delay);
            }
        }

        memcpy(g_app.prev_keys, g_app.input.keys, sizeof(g_app.prev_keys));
        g_app.input.mouse[0] = false;
        g_app.input.mouse[1] = false;
    }

    if (g_app.active_world >= 0 && g_app.active_world < g_app.world_count &&
        g_app.state != STATE_TITLE) {
        save_active_world(&g_app);
    }
    audio_shutdown();
    chunkworker_destroy(g_app.chunk_worker);
    g_app.chunk_worker = NULL;
    renderer_shutdown(&g_app.renderer);
    world_free(&g_app.world);
    glfwDestroyWindow(window);
    glfwTerminate();
    return 0;
}
