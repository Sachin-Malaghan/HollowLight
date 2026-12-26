# EMBERHOME — instructions for Claude Code

Read this file in full before changing anything. It is the standing spec for the project.

## What this is

A side-scrolling puzzle-platformer in Unreal Engine 5.8 (C++), for Android, iOS and Windows, with a
static marketing website. A small child in a scarf carries a lantern through a grey, rainy forest;
the lantern is the only warm colour in the world. Twenty-one levels in two chapters; reach the lamp post to "bring the light home".

**Names.** The game is called **EMBERHOME** (renamed from HOLLOWLIGHT on 2026-09-29 because that name
was already taken on Google Play and the App Store). Everything players see says EMBERHOME; the app id is
`com.brainrotinteractive.emberhome`, publisher Brainrot Interactive Studios. The internal code name is
still `Hollowlight` (folder, .uproject, module, `HL` class prefix, save slot, packaged file names) —
invisible to players and deliberately not renamed.

The original design brief was a single-file HTML5 canvas game. The user chose Unreal instead
(2026-09-28). The brief's art direction, physics numbers, level 1 layout and attract mode are kept
exactly; everything else (levels 2-10, menus, audio, save, mobile) was added on top.

## Architecture

```
Private/Core    engine-agnostic C++ (no Unreal headers): HLTypes, HLLevel(s), HLSim, HLAutopilot
Private/Game    Unreal wiring: AHLGameMode, AHLPlayerController (input, lifecycle, capture), AHLHUD,
                FHLGame (screens, fixed-step loop, camera, weather, progress), UHLSaveGame
Private/Render  FHLDraw (batched canvas triangles), FHLWorldRenderer (everything in the world)
Private/UI      FHLUI (menus, HUD, touch controls, procedural serif title)
Private/Audio   UHLAudioSynth (USynthComponent: all sound synthesised live)
Private/Tests   automation tests
```

- **Core must never include Unreal headers.** It is also compiled by `Tools/SimHarness` with plain MSVC,
  which is how levels and the autopilot are iterated in seconds instead of minutes.
- **No authored assets.** Nothing is imported or created in the editor: the game runs on the engine's
  `/Engine/Maps/Entry` map, world rendering is disabled, and `AHLHUD` paints every frame with canvas
  triangles. The only texture is the film-grain tile, created at runtime. The only engine asset used
  is the Roboto font. Keep it that way — it is what makes the game identical and cheap on every platform.
- The sim is deterministic and copyable; the autopilot clones it to look ahead. Anything that breaks
  copyability or determinism (pointers into other objects, wall-clock reads, randomness) breaks the autopilot.
- Every class/file gets a one-line comment pointing back to the CLAUDE.md section it belongs to, as the
  existing files do.

## Rules from the design brief (do not change without the user)

- Monochrome grey world; the play layer is pure black silhouettes. The lantern (#ffc46e) is the only warm colour.
  Warm light is drawn *behind* the play layer so silhouettes stay black (level 10's dawn and the village
  windows are the deliberate exceptions).
- Sky gradient #c4c5bf -> #5e5f5a. Tree layers at scroll speeds 0.18/0.38/0.62/0.85 in #a3a49e, #7b7c77,
  #4a4b47, #22231f; foreground at 1.35. Trees are seeded per cell so they never change. Fog bands, light
  shafts, ~170 rain streaks, lantern light (dark overlay with a hole + additive amber + flicker + embers),
  vignette, animated grain.
- 400 world units of screen height, ground top y = 300 (y grows down). Gravity 1500, jump 560, run 215 (the brief said 240; slowed at the
  user's request, 2026-10-02),
  push 115, fixed 1/120 s substeps, coyote 0.1 s, jump buffer 0.14 s, early release = short hop.
  Collision: one axis at a time, block only when entering a solid from the side you move toward.
- Player collision box 18 x 44. Crate 56 x 56. Traps 40 wide. Log: rope 212, +/-0.95 rad, 2.6 s.
- Camera follows horizontally with smoothing, child ~36% from the left.
- Death: lantern goes out, fade to black, respawn at the last checkpoint; traps reset, used crates stay.
- Attract mode: the autopilot plays behind the title; level 1 must finish in about 20 s without dying.

## Levels (`Private/Core/HLLevels.cpp`)

| # | Name | Introduces |
|---|---|---|
| 1 | The Edge of the Wood | the brief's level exactly: pits, crate + ledge, jaw traps, one log |
| 2 | A Stray | hills; the dog joins; a lever, then a lever only the dog can reach |
| 3 | Teeth in the Grass | trap fields; push the crate over traps to spring them |
| 4 | Over the Ridge | slopes, a cliff ladder, a winch handle carried down to a drawbridge |
| 5 | Still Water | water too wide to jump: push a crate in and it floats |
| 6 | The Warehouse | a plate the dog holds, a crowbar up on the racking, a crate parked on a plate |
| 7 | Sidings | railway yard: slide under a wagon, the dog into the signal hut, a swing bridge |
| 8 | The Station | luggage on one plate, the dog on another, a footbridge, a crowbar gate, a ladder |
| 9 | The Mountain | rock terraces to climb by the ledges, a ladder, scree slopes you slide down, a chasm to jump mid-slide |
| 10 | The Storm | everything, with lightning and heavy rain |
| 11 | Homecoming | calmer; the rain thins, dawn warms the sky, a village lamp post |

Puzzle levels carry a `Solution` script (go here, ACT, wait for the gate, climb...) that the autopilot
follows; that script is the proof the level can be solved. `run.ps1 -base` (no script) must *fail* on a
puzzle level - if the heuristic alone gets through, the puzzle does not block. Checkpoints are clean
cuts: nothing behind one may be needed to finish from it.

**Every level must be finishable by the autopilot without dying, from the start and from every
checkpoint.** After any level or physics change run the harness (seconds) and then the automation tests:

```
powershell -ExecutionPolicy Bypass -File Tools\SimHarness\run.ps1            # all levels + all checkpoints
powershell -ExecutionPolicy Bypass -File Tools\SimHarness\run.ps1 -Level 7 -Trace
```
The harness also has `-base` (heuristic only, no look-ahead) and `-fine <t0> <t1>` (per-step trace).
Reach at full run: a full jump rises ~102 units and carries ~160 horizontally (~198 at a sprint); a crate top is 56 above
the ground; water surface 339 makes a floating crate's top flush with ground at 300.

## Build, test, run (Windows, UE 5.8 launcher build)

Engine root `C:\Program Files\Epic Games\UE_5.8` (override with `UE_ROOT`).

```
# Regenerate project files (after adding/removing .cpp files)
"<Engine>\Engine\Build\BatchFiles\Build.bat" -projectfiles -project="<repo>\Hollowlight.uproject" -game -rocket
# Compile the editor target
"<Engine>\Engine\Build\BatchFiles\Build.bat" HollowlightEditor Win64 Development -project="<repo>\Hollowlight.uproject" -waitmutex
# All automation tests, with a pass/fail summary
powershell -ExecutionPolicy Bypass -File Tools\Validation\run_tests.ps1 [-NoBuild]
# Visual check: the autopilot plays every level and screen, screenshots in Saved/Screenshots/WindowsEditor/
powershell -ExecutionPolicy Bypass -File Tools\Validation\capture.ps1 [-Phone]
# Package (Packaged/<Platform>/)
powershell -ExecutionPolicy Bypass -File Tools\Build\package.ps1 -Platform Win64|Android|IOS [-Release]
```

Command line: `-HLLevel=N` starts level N, `-HLCapture [-HLCaptureTag=x]` runs the capture script and
quits, `-HLForceTouch` shows the touch pads on desktop. Console: `hl.Play <level> [checkpoint]`,
`hl.Title`, `hl.UnlockAll`, `hl.ResetProgress`, `hl.Autopilot 0|1`, `hl.HideUI 0|1`, `hl.Debug.Pose <n>`.

`DisableEnginePluginsByDefault` is on in the .uproject: engine plugins are opt-in. Add one only if the
game needs it at runtime, and mark platform-specific ones `Optional` so the project still loads on a
machine without that platform installed.

## Platforms

- **Windows**: packages and runs (Shipping build verified with the capture script).
- **Android**: configured (`com.brainrotinteractive.emberhome`, landscape, arm64, Vulkan + ES3.1, min SDK 26,
  target 35, icons in `Build/Android/res`). Needs the Android target platform in the Epic launcher and
  Android Studio/SDK/NDK — see `SETUP.md`. Not yet built on this machine.
- **iOS**: configured (`com.brainrotinteractive.emberhome`, landscape, Metal, icon in `Build/IOS/Resources`).
  Needs the iOS target platform, a Mac with Xcode and an Apple Developer account — see `SETUP.md`.
- Touch controls appear automatically on phones/tablets (Settings: Auto / On / Off), respect the
  notch safe area, and use generous hit zones. The app pauses and saves when sent to the background.
- **Website**: `Website/` is a static site (no third-party requests). `.github/workflows/pages.yml`
  deploys it to GitHub Pages on push to main. `Website/privacy.html` is the store privacy-policy URL.

## EMBERHOME 2.0 (asked for 2026-10-02) — staged update

The user wants Vector-style movement, LIMBO-style thinking puzzles, a companion animal, and new settings.
Inspiration only: original levels and animation, nothing copied. Ship each stage to the closed-test track.

| Stage | Content | Status |
|---|---|---|
| 1 | Touch calibration ("touch the light"), visible traps | done (version code 3) |
| 2 | Movement: sprint momentum, slide/crouch, vault, ledge grab + pull-up, roll | done (version code 3) |
| 3 | Companion **dog** (user's choice), ladders, levers, plates, tools you carry and use, ACT button | done (version code 4, 2.0.0) |
| 4 | Sloped terrain, warehouse and railway-station settings, 5 new puzzle levels replacing the 5 most repetitive | done (version code 4, 2.0.0) |

Decisions: companion is a **dog** (sniffs out/barks at traps, holds pressure plates, squeezes through gaps to pull
levers, fetches tools; it should also hint at how a level works). Controls are **buttons and swipes together**
(pads: left/right, JUMP, SLIDE, ACT; swipe up = jump, swipe down = slide). ACT is E / F / gamepad Y.

Movement rules now in the core (`HLTypes.h`): sprint 215 -> 265 after ~0.35 s of unbroken running; "down" at
>= 130 speed is a slide (body 22 high, 1.15 s, no steering; lengthened and the run slowed after the user's
phone test), otherwise a crouch (crawl 90); obstacles up to 36
high are vaulted at a run; in the air, hands within 18 below a ledge top catch it and pull up (0.1 s hang +
0.3 s climb, "down" lets go), so ledges up to ~160 above the ground are climbable without a crate; landings
faster than 720 need a roll (moving or holding down) or cost a 0.22 s stumble. The autopilot slides when
standing height is blocked but 22 is clear, and goes back for a crate it left behind at wide water.

Touch calibration: first launch on a touch device (and Settings -> CALIBRATE TOUCH) shows two targets; the taps
give `reported = Scale * true + Offset` per axis, stored in the save and inverted for every touch in
`AHLPlayerController::GatherInput`. Corrections smaller than a fingertip's wobble are ignored. This exists
because the user's phone reported touches offset from where they landed and would not be connected for
measurement — do not remove it without a real device test.

Things to operate (`HLLevel.h`, `FSim::DoAct` / `UpdateMechanisms` / `UpdateDog`):
- **ACT** does the first that applies: use the carried tool on a socket in reach, pick up a tool, throw a lever,
  otherwise whistle. One tool is carried at a time. A whistle inside a `FDogTaskDef` range sends the dog to
  throw that lever by a way only it fits; anywhere else it toggles the dog between *stay here* and *follow*.
- **Gates** are doors (solid while shut, slide up) or, with `bBridge`, drawbridge decks (walkable once down).
  A lever or a tool latches one open for good; a **plate** holds it open only while the child, a crate or the
  dog stands on it.
- **Slopes** are thin `bStep` grounds (collision) under one `FSlopeDef` (drawing). **Ladders**: hold jump to
  climb, down to descend.
- **The dog** cannot be hurt and never springs a trap. It follows, points at open jaws ahead and barks, fits
  under a 16-high gap, and catches up with a poof if left behind. If the child dithers inside a `FHintDef`
  range it runs to the thing that matters and barks at it - a nudge, never the whole answer.
- **Scree** (`AddScree`, `FGroundDef::Slide`, added 2026-10-02 for the mountain level the user asked for): a
  slope too steep to stand on. The child is put into a slide and pushed downhill up to 320, no steering; a
  jump still works (that is how the chasm is crossed), and the slide carries on under low things at the
  foot. It cannot be walked up. Going down any slope the feet are snapped to the next step (child and dog)
  so nobody hops down a hillside.
- The dog is drawn from a small skeleton (`DrawDog`): shoulder and hip, two-bone legs solved to planted paws
  (hind legs with a hock), trot and gallop gaits, sit, point, crawl under low gaps, paws on the hillside line.
- Settings (`FTheme.Setting`): Forest, Warehouse, Railway, Station, Mountain change only the backdrop layers, the floor
  edge and how blocks are dressed (racking, wagons); still monochrome, still black silhouettes.

## Round 3 (asked for 2026-10-02): progress, script, ghost, sound

- **Progress is kept checkpoint by checkpoint.** `UHLSaveGame::ReachedCheckpoints` (per level) and
  `LastCheckpoint`; saved the moment a cairn lights. CONTINUE resumes at that checkpoint. The level select
  shows one pip per checkpoint and "N of 11 lights brought home". Save `Version` 2 (v1 saves from the
  ten-level game get a slot inserted for The Mountain).
- **The script, top right** (`FLevelDef::Notes`, drawn in `DrawPlayingHud`): a line or two saying what the
  problem is while the child stands in its range (optionally until a gate opens). The user asked for this so
  future problems can explain themselves: add a `FNoteDef`, no code. The game is no longer wordless.
- **The round button is named for what it will do** (`FSim::ActKind`): WHISTLE, TAKE, USE, PULL. "ACT" meant
  nothing to the user. Hidden when there is no dog and nothing in reach.
- **Ghost** (`FLevelDef::bGhost`, `FGhost`, `FSim::UpdateGhost`; levels 6, 7, 8, 10): 18 s without getting 30
  further (or working a lever / tool) and something pale drifts in from behind, through walls, at 42 u/s. If it
  reaches the child the light goes out (back to the checkpoint). Moving on, or a WHISTLE - the dog barks at
  it - sends it away. It is the one thing in the play layer that is not black.
- Tools are drawn large with a steel edge and a slow glint. Far among the trees (forest layer 2,
  `DrawRelics`): an old car, a roofless works shed, a water tank.
- Audio: the score is now a slow round in C (C - G - Am - F) with pads, bass and a wandering pentatonic
  music-box line (`PlayBeat`); voices gained a pitch bend (`FMid`), `Hold`, vibrato and upper harmonics
  (`Saw`) for a small dog's two-yap bark, a human two-note whistle, and the ghost.
- **Next (planned, not built): `STORYBOARD.md`** - chapters of ten stages each.

## Round 4 (asked for 2026-10-04): game feel, embers, clock, hub, a calmer dog

- **Juice lives in `FHLGame`, never in the sim** (`OnEventJuice`, `Burst`, `BodyStretch`): dust on footsteps,
  jumps, landings, crate shoving; dark ash and lantern sparks on death; camera shake on every death, hard
  landings, traps, crates and gates; the child squashes on landing and stretches on take-off (the renderer
  scales the skeleton about the feet by `FHLRenderView::Stretch`). Low drifting mist in front (`DrawMist`).
- **Embers** (`FLevelDef::Embers`, three per level, `FSim::EmberTaken`, saved as a bit mask per level the
  moment one is taken): optional glowing things a little out of the way - over a pit, above a ledge, on a
  wagon roof, behind the start. Shown top left in play, on each level card and in the totals. Test
  `Hollowlight.Embers.*` checks each is in open air within a jump of somewhere to stand; they are NOT
  verified by the autopilot, so place new ones conservatively (see the reach note in `HLLevels.cpp`).
- **Clock**: top left, to the millisecond (Settings: TIMER). Best times and, once every level is cleared,
  the sum of them on the level select.
- **Level select** cards carry a small silhouette of the place (`DrawLevelIcon`, one case per level index:
  add a case when adding a level).
- **Dog**: trails the child on whichever side it already is and waits until the child is 64 away (no darting
  through the child on every turn); speed 50-275 by distance with gentle acceleration; one turn of
  `FDog::RunPhase` is one stride (40 units at a trot, 90 at a gallop) so the legs stride instead of whirring;
  the spine rocks at a gallop; it sits only after 1.3 s of standing.

**Resume (asked for 2026-10-04):** leaving the app and coming back carries on from the last cairn of the level
that was being played - CONTINUE on the title (which says "cairn 3 of 6"), or that level's card on the level
select. The clock and the falls are saved with the cairn (`LastTime`, `LastDeaths`) and again when the app goes
to the background, so a resumed run keeps an honest time. It resumes at the cairn, not the exact spot: puzzle
state between cairns is not saved, which is why checkpoints must be clean cuts.

## Chapter two (asked for 2026-10-05): levels 12-21, "The Long Dark"

The user asked for ten more levels with new hurdles. All are level data plus small sim pieces; every level
passes the autopilot from every cairn.

| # | Name | What it is |
|---|---|---|
| 12 | The Quarry | rock faces too high for ledges: ropes hung from pulleys (`FLadderDef::bRope`) |
| 13 | The Rope Bridge | hanging bridges (`AddBridge`): planks missing, planks rotten |
| 14 | The Sawmill | blades running in the floor, hammers falling from the roof |
| 15 | The Cistern | step in and the water starts to rise; on and up, over hurdles |
| 16 | The Foundry | fire vents on a beat, fires to jump, a burning floor crossed by a catwalk |
| 17 | Wolf Wood | a wolf runs the child down; hurdles at a sprint, a rope at the end |
| 18 | The Pump House | hammers, then a shaft that fills from below: ropes and ledges upward, scree down |
| 19 | The Burning Mill | bridges over fire, vents, a blade, a hammer, low fires on the roof walk |
| 20 | The Pack | a long chase down the mountain: pit, boulder, trunk, scree, bridge, rope |
| 21 | First Light | a little of everything, gently; a second village at dawn (the ending) |

- **Hazards** (`FHazardDef`, `FSim::HazardBox/HazardActive`): Crusher, Saw, Fire. Deadly, never solid, on a
  clock. The autopilot jumps low ones on the floor like traps and waits out tall ones by look-ahead.
- **Floods** (`FFloodDef`): start rising when the child passes `TriggerX`; drain on respawn.
- **Chasers** (`FChaserDef`): the wolf appears behind at `StartX`, runs at `Speed` (238-242: faster than a
  run, slower than a sprint), gives up at `EndX`. No timed hazards inside a chase or a flood - the autopilot
  would stop for them. Test `Hollowlight.Dangers.*` checks that stopping is fatal.
- **Bridges**: sound planks are static `FPlatformDef` (Style 1), rotten ones `FCrumbleDef::bPlank`; collision
  is flat (one-way planks cannot be stepped up), only the ropes sag.
- Fire is drawn in the light pass in the lantern's colour: the only other warm thing in the world.
- Level select is paged by chapter (`FHLGame::LevelPage`, 11 per page); finishing level 21 is the ending.

**Sounds of things going on (asked for 2026-10-05):** `EHLCue` / `FHLGame::TickAmbient` / `UHLAudioSynth::OnCue` -
a saw's whirr, fire crackle and roar, a hammer ratcheting back up, plank knocks and rope creaks on a bridge, the
wolf's paws and growl, the dog's patter and panting, the ghost's moan, the rush of rising water, scree. Each is
re-fired on a timer while its source is within earshot, louder the nearer it is. One-off happenings stay sim
events (`OnSimEvent`): hammer slam, vent lighting, flood starting, howl, whistle, bark, rope/ladder steps.

## Round 5 (2026-12-15, version 3.1.0): resume on launch, touch, medals, death sounds

- **Opening the app on a run in progress** (`FHLGame::Init`): goes straight back into the saved level at its last
  cairn (clock and falls restored), held on a "WELCOME BACK / CONTINUE" screen (`bWelcome`, Paused) so the first
  thing pressed is not a hazard. New players and scripted runs (`-HLCapture`, `-HLTrailer`, `-HLLevel=`) still
  start at the title. Test `Hollowlight.Save.*`.
- **Touch**: calibration now takes four taps (two columns x two rows) and fits scale and offset by least squares;
  it ignores corrections under 0.6% / 1% of the screen and refuses four taps that disagree (shaky hand).
  Settings: PAD SIZE small/normal/large (`UHLSaveGame::PadScale`, `FHLTouchLayout::Compute(..., PadScale)`).
  Test `Hollowlight.Touch.*` feeds it a screen skewed 3-4% and checks the fit recovers it.
- **Medals** (`UHLSaveGame::Medals`, `FLevelDef::Par`): per level, no falls / all embers / under par (par = 2x what the
  autopilot needs, from the harness times; the test checks the autopilot always beats it). Shown on the results
  screen and level cards; level select totals them. A new level needs its harness time added to the table at the
  end of `BuildLevels`.
- **Death sounds by cause** (`EEvent::Death`'s Strength = the `EDeath` value): fall (whistle and far thud), jaws,
  log, water, ghost, machine, fire, wolf - each with the lantern going out underneath and a short cry.
- Money and next updates: `ADS_PLAN.md` (a plan; no ads are in the game).

**Android saves (fixed 3.1.1, 2026-12-25):** `bUseExternalFilesDir=True` is essential. Without it Unreal saves to
`/sdcard/UnrealGame`, which Android 11+ blocks: versions up to 3.1.0 never saved anything on a phone (progress,
settings, touch calibration), and it failed silently. In Shipping the flag means the app's private internal folder.

## Round 6 (2026-12-26, version 3.2.0): difficulty, the growing lantern, a quieter screen

Asked for: a UI with LIMBO as reference, difficulty that rises after the first levels, progress the player can see.
Research and reasons: `DESIGN_NOTES.md`. Nothing is copied from LIMBO; it is a reference for restraint only.

- **Difficulty waves** (`Escalate()` in `HLLevels.cpp`): `FLevelDef::Danger` 1..5 per level. Above 2 it shortens hazard
  periods, crumble time and the ghost's patience, darkens the level, and adds traps, logs and harder bridges.
  Levels 1-3 are untouched. A level after a peak is easier. After any change, run the harness and refresh `Auto[]`.
- **Quiet help** (`FSim::Mercy` 0..3 at 4 / 6 / 8 falls at the same cairn): slower hazards, flood and wolf, longer
  crumble. Never announced; resets at the next cairn. `Hollowlight.Difficulty.*` plays every cairn from level 6 at Mercy 3.
- **Lantern ranks** (`FHLGame::RankFor`, 7 ranks): points = cleared x2 + embers + medals. A rank widens the pool of
  light, grows the flame, lengthens the scarf, adds sparks and orbiting motes and lights the dog's collar. Only looks:
  it changes no rule. Shown on the results and pause screens. `-HLRank=N` previews one.
- **Level select** (`OpenLevels`, `TickStrip`): the chosen level plays itself full-screen above a strip of lamps; swipe, tap
  or arrow keys. Opened from Pause, the run is stored first and taken out again on Back.
- **Quiet screen**: timer off by default, embers fade out, touch pads are marks after level 2, script lines from level 6
  only after 10 s in one place or 2 falls there (Settings > HINTS: WHEN STUCK / ALWAYS).
- Store pictures: `Tools/Build/store_graphics.ps1 -Shoot` (takes and builds all eight and the banner). Trailer: see the top of
  `Tools/Marketing/make_trailer.py`; add `-RenderOffscreen -ResX=1920 -ResY=1080`; preview at 640x360 first.
- Capture a few shots only: `-HLCaptureOnly=02_+22_`. `run_tests.ps1` runs the suite in parallel groups and fails if
  any test in the sources did not report.

## Checklist

- [x] Core sim, twenty-one levels, autopilot; harness + automation tests green
- [x] Renderer, UI, audio, save, input (keyboard, gamepad, mouse, touch)
- [x] Windows Shipping package runs end-to-end
- [x] Icons, website, privacy policy, store listing copy (`STORE_LISTING.md`)
- [ ] Android: install platform + SDK (human), `package.ps1 -Platform Android`, test on a device
- [ ] iOS: Mac + Xcode + signing (human), build, test on a device
- [ ] Store accounts, listings and submission (human)
- [ ] Website: push to GitHub and enable Pages (needs the user's go-ahead), swap "coming soon" for store links
