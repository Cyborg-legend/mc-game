# BlockForge

A small voxel sandbox written in C11 on GLFW and OpenGL 3.3. Everything you
see is generated at runtime: there are no image or sound files in the
repository. The block atlas is painted into memory at startup and every sound
is synthesised by a tiny waveOut mixer.

Mine, build, craft, and carry the Emberheart through a rift to put down the
Cinder Alpha, then strike it into a voidstone frame to open the way to
**Cinderhold** and its Cinder Sovereign. When the Sovereign roots itself to
slam the floor, a magma ring fills around the blast radius: the lit arc shows
how much of its wind-up is left, and the ring marks where the danger ends.

Every Sovereign kill leaves a **Cinder Core**. Reforge it at a crafting table
with three Ember Shards and two Sticks for the **Sovereign Pick**: the same
tier as the Ember Pick but about 40% faster and far longer-lived, so the boss
finally pays out something to play with.

## Controls

| Input | Action |
| --- | --- |
| `W` `A` `S` `D` | Walk (rebindable) |
| Mouse | Look |
| `Shift` | Sprint (rebindable) |
| `Space` | Jump / swim up (rebindable) |
| Left mouse (hold) | Mine the block under the crosshair |
| Right mouse | Place the held block, use an item, or open a chest |
| `1`–`9`, mouse wheel | Choose a hotbar slot |
| `E` | Inventory and crafting (rebindable) |
| `Q` | Drop the selected item (rebindable) |
| `F` | Eat the best food in the pack (cooked before raw) to refill the hunger bar (rebindable) |
| `T` | Sort the open chest, or your pack |
| Shift + click | Move a whole stack between the chest and your pack |
| Shift + `Enter`, shift-click a recipe | Craft as many as the pack allows |
| `R` | Take everything the pack can hold out of an open chest |
| Shift + `R` | Store everything in your pack into an open chest |
| `F2` | Save a screenshot to `screenshots/` |
| `F3` | Debug overlay |
| `H` | Controls panel (pauses the game) |
| `Esc` | Pause (saves on quit) |

`H` opens a **controls panel** over the pause screen: every action with the key it
is actually bound to, plus the fixed mouse and keyboard controls. It reads the
live bindings, so a key changed in Settings shows the new name, and it pauses the
game while it is open. A window too short for every row pages the panel with
left and right. `H` or `Esc` closes it, and `H` again from the pause menu opens
it; on a gamepad, **Guide** or a **stick click** does the same thing from play or
any menu, since Steam and some overlays swallow Guide before the game sees it.
Each row shows the pad button beside the key -- A for jump, B for sprint, LT to
mine, the left stick to walk -- so a pad-only player can read the panel alone.
`src/helppanel.c` builds the rows and the page arithmetic, and the headless
`helppanel` check covers both. The pad column is not a second table: it names
the buttons from the same table in `src/gamepad.c` that the decoder reads, so a
listed button always works.

A chest holds thirty slots, so moving a full load one shift-click at a time is
slow. With a chest open, `R` takes everything the pack can hold and Shift+`R`
stores everything in the pack; both use the same stacking rules as a shift-click
(items only merge when they match, tools stay one per slot, a worn tool never
merges with a fresh one), stop when the other side fills up, and say how many
stacks were left behind. `inventory_transfer_all` in `src/inventory.c` holds the
rule and the headless `transfer` check covers it.

**Brightness** is the last of the picture settings: eleven stops from 50% to
150%, neutral at 100%. It scales the sky, fog and ambient light the renderer
hands the block shader, so it lifts a night or a deep realm without touching the
block textures. `src/brightness.c` holds the scale and the headless `brightness`
check covers it.

Walk, sprint, jump, inventory, drop and eat can be rebound in **Settings →
Controls**: pick the row, press Enter, then press the new key. Backspace resets
one row to its default. The table lives in `worlds/settings.cfg`.

A gamepad works beside the keyboard and mouse: the left stick walks, the right
stick looks, the left trigger mines and the right one builds. A jumps, B sprints,
X eats, Y opens the inventory, the left bumper drops, Start pauses and Back
shows the debug overlay, and Guide opens the controls panel; the d-pad steps
through the hotbar and, in menus, moves the selection, with A accepting and B
going back. The pad feeds the same actions
as the keys, so a rebound control applies to both, and a resting stick does not
drift thanks to a deadzone. `src/gamepad.c` decodes the pad without GLFW or GL,
and the headless `gamepad` check covers the mapping.

Each row of the world list shows a small seed-derived preview of the world, the
realm it was last saved in and how long ago it was last played (`PLAYED 3 H
AGO`, `NEVER PLAYED`). The stamp is written when a world is opened. Pressing
`B` on the selected world puts its newest readable backup back in place, so a
save that will not open does not cost the world. When a world has no readable
save left, the row says `BACKUP ONLY` there instead of a play time (Enter opens
it from the newest backup), and `SAVES UNREADABLE` when nothing can be opened at
all. `src/worldhealth.c` decides that wording, and the headless `worldhealth`
check covers it. Only files that actually read count, so the row never promises
a backup that cannot open; the headless `worldrecovery` check follows a
backup-only world through the load plan and the copy back to its saved row.

The list can be ordered by **recent** (the last world played first, never-played
ones last), by **name** (A to Z, ignoring case) or by **created** (oldest slot
first); `O` cycles the order, the current one shows in the top-right corner, and
the choice is saved with the settings. Naming keeps rows apart: a copy becomes
`Name copy`, or `Name copy (2)` when that is taken, and renaming a world to a
name another world already uses is refused. `src/worldlist.c` holds the orders
and the naming rules, and the headless `worldlist` check covers them.

A list longer than the screen scrolls instead of running under the buttons: the
window follows the selection, so stepping past the last visible row moves it by
one and wrapping to the end shows the end, and only rows actually on screen can
be clicked. The bottom of the list is the button row itself, asked for its own
position and then left a clear gap, so the two cannot drift into each other. A
list with more worlds than fit says which rows are showing (`5-8 OF 8`) under
the order line. The mouse wheel turns the window by a row a notch, stops at
either end instead of running past it, and pulls the highlighted world into the
rows now on screen, so Enter always plays a world you can see; a trackpad's part
of a row is kept for the next notch. `src/scrollwindow.c` holds that arithmetic
and the headless `scrollwindow` check covers it.

Terrain is a pure function of the seed: `world_generate_chunk_blocks` reads
nothing but the seed, the realm and the chunk's coordinates, so the same seed
always rebuilds the same land, no chunk depends on what was generated before it,
and the worlds in a save keep their shape across updates. The headless `worldgen`
check pins that promise, along with the realm differences and a solid floor in
every chunk.

The last rows of the settings screen hold **volume** (eleven stops from OFF to
100%, squared so the middle sounds like half) and **mute**, which silences the
mixer without losing the level. Both are saved with the rest of the settings,
and at zero the mixer skips synthesising a sound at all. `src/volume.c` holds
the scale and the headless `volume` check covers it.

The mixer has two backends behind the same `audio_init`, `audio_play` and
`audio_set_gain` calls: waveOut on Windows, and ALSA on Linux. Linux loads
`libasound.so.2` with `dlopen` at startup, so the build needs no development
package and no link flag, and a machine without ALSA simply stays silent rather
than refusing to start. A mixer thread drains the pending blips, so a blocking
device write never stalls the frame that made the noise. The queue is capped by
how much audio is already waiting rather than by a slot count: a loud burst of
mining noises cannot queue up more than about 400 ms, and once that much is
waiting the newest blip is dropped instead of arriving seconds late.
`src/audioqueue.c` holds that policy and the headless `audioqueue` check covers
it. Both backends synthesise
through the same `src/audiosynth.c`, gain included, and the headless
`audiosynth` check covers that path: zero gain writes byte-for-byte silence,
every step up is louder without clipping past full scale, and the same sound at
the same gain is the same bytes on every machine.

Settings also cover mouse sensitivity, field of view, render distance,
inverted look, fullscreen, a VSync toggle and a frame cap; all of them are
saved with the bindings. The frame cap (60, 120, 144 or 240 FPS, or off) only
applies while VSync is off, where it stops the game rendering as fast as the
graphics card allows.

The debug overlay (`F3`) also measures **frame time against the budget**: the
mean and the peak of the last 120 frames (about two seconds at 60 Hz) and how
many of those frames ran over the budget (the frame cap, or 60 Hz when VSync is
on). A mean alone hides a hitch, so the peak and the over count are what make a
stutter visible while building. `src/framestats.c` keeps the window and
`framestats_label` writes the row, and the headless `framestats` check covers it.

Those measurements also decide how much of a frame the chunk pumps may spend.
The per-frame slice for adopting and remeshing chunks is a fixed share of the
frame budget, and on a slower machine that share can be most of the work a frame
has time for. `src/framegovernor.c` watches every thirtieth frame: if more than
a tenth of those frames missed the budget it halves the slice, down to an eighth
of it, and if none missed and the mean stayed under four fifths of the budget it
grows the slice back in smaller steps. A new world starts at the full slice, and
the first chunk of any frame is still always allowed, so progress cannot stall.
The headless `framegovernor` check covers the cut, the hold, the recovery and
the bounds.

A tool's remaining life shows in its slot's wear bar, in a hover tooltip in the
inventory and chest, and as a warning above the hotbar once it is down to its
last quarter.

The crafting list is a recipe book with five shelves: `ALL`, `READY` (only what
the pack can make right now), `TOOLS`, `BUILD` and `FOOD`. Click a shelf or press
`Tab` to change it; the header shows how many recipes the shelf has, and the
arrow keys pick within the shelf instead of the whole list. Every recipe sits on
exactly one kind shelf, so nothing can be hidden for good. `src/recipebook.c`
holds the filtering and the headless `recipebook` check covers it.

Crafting a recipe once is one `Enter`, and holding shift makes it craft as many
times as the pack can pay for: five wood become twenty planks in one press, and
a stack of planks and sticks becomes as many picks as they allow. It stops on
the same rules a single craft uses, so a batch that would not fit in the pack
keeps its ingredients, and the toast says how many batches went. The loop lives
in `recipe_craft_repeat` in `src/inventory.c`, and the headless `recipes` check
covers the cap, the missing table, the empty pack and a pack with no room left.

The drumsticks at the right end of the hearts row are the hunger bar. Walking,
sprinting, swimming, jumping, mining and taking a hit all spend it; sprinting
costs ten times what walking does, so a long run is a real meal. Grazers drop
meat, and `F` eats one for six points of the ten-drumstick bar. Food does not
heal on the spot: with the bar in its top tenth, health comes back one point
every three seconds, and each point spends food. Sprinting stops with six
points left, an empty bar slowly starves you, and the drumsticks turn red
before that. The bar is shown in the inventory screen too, and the debug overlay
prints the exact value.

Raw meat is the plain meal. Two planks, two sticks and an ember shard make a
**brazier**, which is built without a table and gives off light. With a brazier
(or a magma pool) within a few blocks, the inventory shows the **Seared Meat**
recipe with a `[FIRE]` tag: one meat becomes one seared meat, worth nine points
and six points of saturation instead of six and four. `F` always spends the
seared meat first, so cooking is what keeps a long trip fed. A torch is light,
not heat, so it cannot cook.

Water has depth. A puddle you stand in is waded: your feet stay on the bed, you
move slower and `Space` jumps you out of it. Three blocks or more of water in
the column is deep water, where `Space` swims up, `Shift` dives, movement is
slower still and a head held under starts to drown you. The column is measured
through the body, so floating on a deep sea counts the water beneath you rather
than the few blocks over your feet. `src/water.c` holds the rule and the
headless `water` check covers it; the debug overlay prints the depth as
`WATER n` while you are wet.

Hostile mobs hunt in paces: a lunge at full speed for about a second, then a
recovery walk while they catch their breath, then another lunge. The rhythm is
there to be read — a recovery is the moment to swing — and a pack is never in
lockstep, because each mob starts part-way into its own cycle. Landing a hit
puts a mob straight back into a lunge instead of catching it mid-breath.
`src/mobpacing.c` holds the arithmetic and the headless `mobpacing` check
covers it.

Three comfort switches close the settings screen: **view bob**, the small rise
and fall of the eye with each walking step; **screen shake**, the jolt the
camera takes when something hurts you; and **hurt flash**, the red edge that
breathes while health is low. All three are on by default and each one turns off
on its own — with all three off the camera moves only where you point it and
nothing flashes. The saved settings file keeps the three choices, and an older
file without them simply inherits the defaults. `src/comfort.c` holds the
defaults, the toggle rules and the arithmetic for the three effects, and the
headless `comfort` check covers them.

Losing window focus pauses the game and writes the world out, so alt-tabbing
is always safe.

The strip in the top-right corner is the rift compass: it names the nearest lit
rift or Cinderhold gate, how far away it is in blocks, and which way to turn.
It stays hidden while no way through is within range.

## Building

Requirements: CMake 3.18+, a C11 compiler, GLFW 3.4 and GLEW 2.2. Both
libraries may be unpacked beside the sources in `glfw_deps/` and `glew_deps/`
as the CI workflow does, or found through the system package manager. On Linux
the build accepts a distro GLFW through its CMake config, its `pkg-config`
file, or a plain header and library search, so older packages work too.

Windows (Visual Studio):

```
cmake -B build -S .
cmake --build build --config Release
```

Linux:

```
sudo apt install cmake gcc pkg-config libglfw3-dev libglew-dev
cmake -B build -S .
cmake --build build
./build/blockforge
```

The headless checks in `tests/` need no window or GPU. They build alongside the
game (`-DBUILD_TESTING=ON` is the default) and run with
`ctest --test-dir build --output-on-failure`.

### Experimental: chunk generation on a worker thread

```
cmake -B build -S . -DBLOCKFORGE_ASYNC_CHUNKS=ON
cmake --build build
```

With that switch on, one POSIX worker thread builds chunk terrain from the seed
and hands block arrays back to the main thread, which still does the lighting,
tree decoration and meshing. The queue is bounded and refuses duplicate chunks,
and a client that falls behind drops finished chunks rather than blocking the
worker. The main thread adopts only a bounded slice of the finished chunks per
frame (a few chunks, inside a small share of the frame budget), so a backlog
arrives over several frames instead of in one hitch. It is off by default, is
not available on Windows, and keeps the synchronous path as the supported one.

### Meshing edits

Placing or breaking a block changes the faces of up to eight chunks: its own,
the two below and above it in the same column, and the columns beside it.
Meshing all of them inside the edit's frame is a visible hitch, so they are
queued (deduplicated, so holding the button down on one spot does not pile up
work) and a pump meshes a bounded few inside each frame's slice. The chunk you
are editing always updates in the same frame, and a queue that ever fills up
meshes at once instead of leaving stale geometry. The bookkeeping lives in
`src/remesh.c` and is covered by the headless `remesh` check.

### Streaming new terrain

Walking across a chunk border makes a ring of new columns visible at once. At
the default view distance that is over a hundred columns, each several chunks
of meshing, so doing it inside the step's frame was the biggest hitch the game
could produce. The columns now go into a queue (`src/streamqueue.c`), and a pump
meshes at most a couple of them per frame inside the same slice of the budget
the other chunk work uses, nearest the player first -- the terrain being walked
into arrives before the terrain left behind. A column already waiting is not
queued twice, and columns left out of view by a sprint are dropped instead of
meshed. A ring that was just cleared has nothing rendered to protect, so a
load, a realm crossing or a view-distance change still meshes it in one go.
The headless `streamqueue` check covers the ordering, the deduplication, the
pruning and the per-frame allowance.

On Windows, GLFW and GLEW are linked statically, so `blockforge.exe` runs on
its own with no DLLs beside it. Every push to `main` builds the exe and a
`blockforge-windows.zip` in the GitHub Actions workflow.

## Settings

`SETTINGS` on the title or pause screen covers mouse sensitivity, field of view,
render distance, texture pack, window size, interface scale, invert-look,
fullscreen, VSync, the frame cap and one row per key binding.

- **TEXTURE PACK** cycles the `.zip` files in `texturepacks/`; picking one
  repaints the atlas immediately, so the new art shows without a restart.
  `AUTO` goes back to the `selected.txt` / `pack.zip` search.
- **WINDOW SIZE** cycles 1280x720, 1600x900, 1920x1080 and 2560x1440 and resizes
  the window at once. Sizes larger than the monitor's work area are skipped, so
  a laptop is never offered a window that would hang off the screen; a saved
  size that no longer fits opens on the largest that does. Fullscreen uses the
  monitor's mode, and the layout and viewport are recomputed for its
  framebuffer, so starting the game in fullscreen is sized correctly from the
  first frame. The picked window size comes back when fullscreen is turned off.
- **INTERFACE SCALE** (75%, 100%, 125%, 150%) changes how many layout pixels the
  framebuffer is divided into, so menus, the HUD and the debug text grow or
  shrink. World rendering keeps its own field of view.

## Texture packs

The atlas is painted in code at startup, so the game needs no asset files. To
replace that art, build a texture pack: an ordinary `.zip` with one image per
tile. Put it in a `texturepacks/` folder beside the executable, then pick it in
`SETTINGS` (see above).

A pack is named `pack.zip` or `default.zip` to load automatically. The settings
row lists every pack in the folder, so `selected.txt` is only needed to choose
one without opening the game: list the file name in `texturepacks/selected.txt`,
for example `stonework.zip`. (`textures/pack.zip` also works.)

Inside the zip, an image is matched to a tile by its file name, at any folder
depth, so all of these paint stone:

```
stone.png
block/stone.png
assets/texture/stone.png
```

File names are case-insensitive. The tile names are the block faces
(`stone`, `dirt`, `grass_top`, `grass_side`, `wood_side`, `wood_top`, `leaves`,
`sand`, `water`, `bedrock`, `planks`, `sticks`, `crafting_top`, `crafting_side`,
`brick`, `emberstone`, `ashsoil`, `lumenstone`, `magma`, `voidstone`,
`cinderbrick`, `pale_quartz`, `crimson_side`, `crimson_top`, `bloodleaves`,
`emberlode`, `ironlode`, `rift_portal`, `glowmoss`, `cinderstone`, `ashblock`,
`torch`, `chest_side`, `chest_top`, `cinder_gate`, `brazier_side`,
`brazier_top`) and the items (`item_stick`, `item_ember_shard`,
`item_ash_dust`, `item_meat`, `item_wood_pickaxe`, `item_stone_pickaxe`,
`item_ember_pickaxe`, `item_rift_key`, `item_emberheart`,
`item_cinder_core`, `item_sovereign_pickaxe`, `item_seared_meat`).

A pack may also ship `atlas.png` (or `.bmp`) at exactly 512x512, which replaces
the whole atlas at once. Any size works for a single tile; the image is scaled
to 32x32.

ZIP entries may be stored or DEFLATE-compressed, which is what every packer
writes by default. A stored entry is copied verbatim, so the archive's two size
fields must agree and point inside the file; a pack that claims more bytes than
it holds is refused instead of read past its own data. The headless
`texturepack` check covers that rule. PNGs may be 8-bit grey, grey+alpha, RGB, RGBA or palette and
must not be interlaced; BMPs may be uncompressed 24- or 32-bit.

Without a pack, the flat `textures/` folder still works: `textures/atlas.png`
for the whole atlas and `textures/tile_NN.png` for one tile by index. It is
applied after any pack, so it can tweak a single tile of one. A missing pack, an
unreadable image or a wrong-sized full atlas is ignored and the painted tile is
kept. What was applied is reported on stderr at startup.

Every block face turns its tile by a quarter and mirrors it according to a
hash of its world position, so a long merged wall still shows per-block
variation even though it is drawn as one quad.

## Death

Dying freezes the world behind a card for a couple of seconds, then returns you
to the spawn (Upperworld) or the gate you came in by (Cinderhold). The pack does
not come back with you: it is left in a grave — a chest at the spot where you
fell, holding every stack, wear included. Walk back and open it to recover your
things, or break it and pick the contents up.

The grave stands on the first open cell above the ground under your feet, so a
death mid-fall, in a tunnel or in a lake still leaves it somewhere you can stand
and reach. Dying again on the same spot shares the same grave; whatever no
longer fits is thrown on the ground beside it, never deleted. A grave is saved
with the world like any other chest, so it is still there after a reload.
`src/grave.c` holds the rule and the headless `grave` check covers it.

A full pack never deletes anything. Breaking a block, emptying a broken chest
or a mob's loot goes to the pack first and whatever will not fit is thrown on
the ground beside the player, and a ground stack only shrinks by the amount the
pack actually took — so walking over it twice cannot mint items and a dig with
no free slot still leaves the ore there to fetch. `drops.c` holds both rules and
the headless `pickup` check covers them.

## Saves

Worlds live in `worlds/` next to the executable:

- `worlds/worlds.idx` lists the worlds, with a `.bak` copy of the previous list.
  Each line is `id<TAB>name<TAB>seed<TAB>realm<TAB>last played`, where the last
  field is a Unix stamp and `0` means the world has never been opened. Lists
  written by older builds (without the stamp) still load.
- `worlds/slot_<id>.sav`, `slot_<id>_under.sav`, `slot_<id>_cinder.sav` are the
  Upperworld, Underworld and Cinderhold saves for one world.
- Those save names are also the fallback list. When `worlds.idx` and its `.bak`
  are both lost or unreadable, the game rescans `worlds/` and lists every slot it
  finds, reads the seed back from the head of the save and uses the file's time
  as the last-played stamp, so a lost index no longer hides the worlds that are
  still on disk. A world recovered this way is named `World <id>` until it is
  renamed. `src/worldscan.c` holds the name parsing, and the headless `worldscan`
  check covers it.
- A backup counts as a world too. If `<save>.sav` is gone but any file of its
  `.sav.bak` chain survives, the world stays in the list (the index keeps it and
  the rescan finds it) so the restore key can put the newest readable generation
  back where the save was. Opening such a world does the same by itself: the game
  tries the save, then its backups newest first, then the other realms, and puts
  the generation it opened back in place of the missing file, so the world can
  be played instead of only restored. `src/loadorder.c` holds that order and the
  headless `loadorder` check covers it.
- Each save keeps its previous generations as `<name>.sav.bak`,
  `<name>.sav.bak.1` and `<name>.sav.bak.2`. Every save rotates the chain one
  step deeper and drops the oldest, so a damaged save can fall back a few saves
  rather than exactly one; the game does that by itself when the main file will
  not load, and `B` on the world list restores a backup on demand.
  `src/backup.c` holds the naming and the rotation plan, and the headless
  `backup` check covers it.
- A save the disk refuses is never silent. The first refused write of a run
  warns, the game keeps trying on the next autosave, focus change or gate, and
  the save that finally works says so; in between, repeated failures stay quiet
  instead of repeating the warning. The world list is not rewritten from a write
  that failed, so it keeps describing the files the disk really holds rather
  than a realm the save never reached. `src/savestatus.c` holds that latch and
  the headless `savestatus` check covers it.
- Every save layout the game has shipped is pinned by the headless `saveformat`
  check: it writes one file per version by hand (v1 block ids through v5 hunger)
  and loads each with the real loader, so a change to the format cannot leave an
  old world unopenable without failing the build.
-   The hunger bar is saved with the player, so a reloaded world keeps it.
  `worlds/settings.cfg` holds sensitivity, FOV, render distance, the chosen
  texture pack, window size, interface scale, invert-look, fullscreen, VSync,
  the frame cap, brightness, volume, mute and the key bindings.
- `worlds/last_crash.log` is written on a fatal signal. It names the build,
  realm, position, health, quest stage and world, and includes the OpenGL
  driver string plus the last few messages the driver sent.
- `screenshots/screenshot_NNN.bmp` is where `F2` writes 24-bit BMP captures.

## Licence

No licence file has been chosen yet. Pick one before distributing builds.
