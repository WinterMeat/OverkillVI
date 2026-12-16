# Overkill VI

A plugin for **GTA VI 1.0.2.1**, for [VISE](https://github.com/letilav0/VISE) or
[Kerosene](https://kerosene.gg/), that makes
heavy damage tear people apart, piece by piece. A bullet, a car or a blast takes off
the exact piece it hits: a hand, a forearm, an upper arm, a foot, a calf, a thigh or
the head. A direct hit from a tank shell, rocket or grenade blows the whole body apart.
People who lose a limb go down conscious, crawling and writhing, and bleed out; lose
only a hand or a foot and they live on. Your best kills get a kill cam: a quick
slow-motion sweep, or an advanced one where time
freezes at the kill and the camera flies to the victim.

It uses the game's own dismemberment, injury, ragdoll, camera and blood-pool systems,
so everything you see is the game's native effect. It adds no models, textures or sounds.

## What's new in 1.3.0

- **Works with Kerosene.** The same `overkill.asi` now runs under VISE or under ViceHook,
  the script hook Kerosene installs. With Kerosene, Overkill's settings pages appear in
  Kerosene's menu under **Addons > Overkill**. See [Install](#install).
- **Setup guide.** The first time you play with Overkill, a window walks you through the
  main settings: what each one does, with the choice to change it as you go. Open it again
  any time from the top of the Overkill menu page. Under Kerosene the game takes no input
  while it is open; under VISE it holds the game's input as much as VISE's own menu does,
  so your character may still move.

## What's new in 1.2.0

- **Lose a hand, live on.** Someone who loses a hand or a foot now goes down bleeding and
  writhing but stays alive, for as long as the game keeps them around. Two chances on the
  main page decide who lives: one for a hand or a foot (100% by default), one for a
  forearm, calf, whole arm or whole leg (0% by default: they bleed out). Headshots that
  take the head always kill.
- **Every weapon is tuned.** What it takes to cut now depends on what hit them: each
  weapon type (pistols, revolvers, compact and full-size SMGs, shotguns, rifles,
  sniper rifles, machine guns, launchers, thrown, blades, blunt weapons, explosions,
  vehicles) and each of the game's 88 weapons can have its own damage needed for every
  body part, or simply follow its type. A new **Overkill: Weapons and gore** page
  sets it all.
- **Three ways to tune:** Simple (one setting for everything), by weapon type, or by
  weapon type with any single weapon tuned on its own.
- **Range falloff.** Hits lose strength with distance, per weapon. Shotgun pellets
  spread: past close range they no longer take anything off.
- **Limbs drop or fly.** A cut limb either drops away or is blasted off, at a chance you
  set per weapon (blades always drop it).
- **Realistic Weapons and Rockstar Weapons.** Two built-in tunings, on the Presets page.
  Realistic Weapons follows the closest real-world weapon (most guns never take a limb
  off). Rockstar Weapons, the default, keeps the same order of power on top of the
  game's own weapon damage, so every gun can cut with a heavy enough hit.
- **Tidier menus.** The kill cam page shows one kind of kill at a time (pick it at the top),
  and the long-shot settings hide behind a switch. The presets page shows one slot at a
  time. Rows for switches that are off are hidden. "Lost heads kill, lost limbs bleed out"
  left the menu: it stays on, as `FatalCuts` in `overkill.ini`.
- **The machete and the cleaver count as blades.** The game files them as blunt weapons,
  so they were tuned like clubs.
- **Focus works with Overkill.** Focus slows time again (Overkill only takes over the game's
  timer while a kill cam runs), and kill cams now work while you're in Focus: the slower
  of the two wins.
- Replaced by the weapon tuning: Explosions, Vehicles, Gunshots, Damage needed,
  Gunshot chance and the Body parts page. Your old body-part values become the Simple
  settings.

## What's new in 1.0.1

- **Your partner and story characters are safe.** Lucia or Jason (whoever you're not
  playing), anyone in your group, and the game's story characters are no longer cut, put
  in the dying state or bled out. Two switches on the main page turn this off.
- **No more deaths from spawning or reloading.** When people spawn, or the game reloads
  after you die, it sets their health directly. Overkill took that as a big hit and could
  make them bleed out. It now waits a few seconds after spawns and loading, and only acts
  on damage the game says came from a person, a vehicle, an object or an explosion.

## What's new in 1.0.0

The first full release: every part of the gore and the kill cam can now be tuned in the
in-game menu, and saved as presets.

- **Damage needed per body part.** A new **Overkill: Body parts** page sets how much of
  a ped's health one hit must remove to take each part off: a hand or foot comes off far
  easier than a whole arm or leg, or the head. Bullets follow these too.
- **Smoother slow motion.** During a kill cam the slowed world now moves every frame
  instead of in visible steps.
- **A smoother advanced kill cam.** The camera moves are blended by the game every
  frame, so the fly-in, the close-up and the drift no longer stutter.
- **Long shots done properly.** On kills past 100 m, time stays frozen while the view
  zooms down the line of fire to the victim, so their surroundings and their detailed
  model load before the camera gets there (no more rough, low-detail victim, hitch or
  sudden jump in video memory). Kills past 200 m zoom, then cut straight to them. Kill
  cams that start while you are aiming down a scope no longer show the inside of it.
- **Choose how the camera gets there.** Each kind of kill can use by distance (the
  default), fly, zoom then cut, or cut.
- **More kill cam settings in the menu:** slow-motion speed, time between kill cams,
  the long-shot distance, how long the zoom holds, how long the close-up stays frozen,
  and the fly-in speed.
- **Presets.** A new **Overkill: Presets** page saves all your settings to one of three
  slots and loads them back.
- **Edit overkill.ini while you play.** Overkill notices when the file is saved and
  offers to apply the changes, or applies them straight away (`IniChanges`). Settings
  changed in the menu no longer rewrite the rest of the file.

## What's new in 0.5.0

- **Advanced kill cam.** Time freezes the moment they die, you included; the camera flies
  from your view to a close-up of the victim's head, then their death plays out in slow
  motion before the speed comes back and the view returns to you. Each kind of kill can
  use the advanced kill cam or the basic one; headshots use the advanced one by default.
- **Kill cams on sniper kills.** Your gunshot kills get the kill cam at any distance. The
  other kills (driving, explosion, bleed-out) keep a range, now a setting (60 m by default).
- **Kill cam settings on their own page.** The VISE menu now has an **Overkill: Kill cam**
  page next to **Overkill**, so the main page is short again.

## What's new in 0.4.0

- **The finer gore everywhere.** Gunshots, vehicles and explosions all cut the exact
  piece that was hit (hand, forearm, upper arm, foot, calf, thigh, head), not the whole
  limb. Gunshots go through the game's own bullet dismemberment, with three switches
  turned on in it: a fixed dismemberment chance, full pieces instead of partial ones,
  and cuts on bodies that have been dead a while.
- **A dying state.** Someone who loses an arm or a leg, or survives a big hit, goes into
  the game's own injured state: down, conscious, crawling and writhing, bleeding out.
- **A kill cam.** Your kills can slow the game and cut to a camera sweeping round the
  victim as they die. Each kind of kill (driving, headshot, other gunshot, explosion,
  bleed-out) has its own switch, chance and length.

## How it works

Every game tick, Overkill reads the health of every ped in the world. When a ped loses
a share of their health in a single hit, Overkill finds out what did it: the weapon
of whoever hurt them (or killed them), a vehicle, or an explosion within 8 m. It looks up
that weapon's tuning (or its type's), scales the hit down for distance (range falloff),
and reads which bone the game recorded for the hit. If what is left of the hit clears
that body part's threshold, the part comes off:

| The hit | What comes off |
| --- | --- |
| An explosion within 3 m of the body (a direct hit) | Head, both arms and both legs |
| A hit on the head | The head |
| A hit on a hand, forearm, upper arm, foot, calf or thigh | That piece (and everything beyond it) |
| A hit on the torso | Nothing; a big enough hit puts them into the dying state |

Hits on fingers, toes or the face count as the nearest piece. A ped can lose more
than one piece over several hits (a hand, then a leg); nothing comes off twice. The
player is never affected.

The game's own random bullet dismemberment is held off: the weapon tuning decides
every cut.

### Weapon tuning

On **Overkill: Weapons and gore**, *Gore is tuned* chooses how deep the tuning goes:

| Mode | What applies |
| --- | --- |
| Simple | One set of settings for every weapon. |
| By weapon type | Each type's own settings (or Simple, for a type without its own). |
| By weapon type, and by weapon where set | A weapon's own settings, else its type's, else Simple. |

Each set says whether the weapon can take body parts off at all, how much of a
person's health one hit must take for each part (head, hand, forearm, whole arm,
foot, calf, whole leg; *never* keeps it on), how much a body hit must take to put
them down to bleed out, the range falloff (full strength up to one distance, weakest
from another, and how much counts out there), and how often a cut limb drops away
rather than being blasted off. Pick a type with *Weapon type*, and a single weapon with
*Weapon*; changing any row gives that weapon or type its own settings, and *... has
its own settings* off returns it to its type (or Simple).

Weapon types are the game's own weapon groups. SMGs are split into compact (the game
calls them one-handed) and full-size. Hits with no listed weapon count as Explosions,
Vehicles, or Fists and other.

The two built-in tunings, on **Overkill: Presets**:

| | Realistic Weapons | Rockstar Weapons (default) |
| --- | --- | --- |
| Small pistols and SMGs (.22, .32, .38) | Never cut | Hands and feet, with heavy hits |
| 9 mm and .45 pistols and SMGs | Never cut | Every part, with heavy hits |
| Magnums (.357, .44, .50) | A hand, at most | Every part |
| Assault rifles, LMGs (5.56, 7.62x39) | A hand or a foot | Every part, the head at 40% |
| Battle and sniper rifles (7.62 NATO, .308) | Hands, feet, forearms, calves, the head | Every part, easily |
| .50 anti-materiel | Every part | Every part, very easily |
| Shotguns | Hands, feet, forearms, calves, the head, up close only | Every part, up close only |
| Explosives | Everything | Everything |
| Machete, cleaver | A hand or forearm | Every part but the leg |
| Knives | Never cut | A hand |
| Sledgehammer | Never cut | The head |
| Other blunt weapons, fists, flash and fire | Never cut | Never cut |
| Vehicles | Every part, at high damage | Every part |

Shotguns lose all cutting power past close range (Realistic Weapons: full to 3 m, nothing past
12 m; sawn-off shorter, long-barrel longer). Other guns lose part of it: pistols and SMGs
from 15 to 60 m, rifles from 50 to 300 m, battle rifles from 75 to 400 m, the .50 from
200 to 1000 m (Rockstar Weapons is gentler).

### What happens next

| Lost | Result |
| --- | --- |
| The head, or the whole body | Dead at once. No more headless runners. |
| A hand or a foot | Down in the game's injured state: conscious, crawling and writhing, bleeding, but alive (`SurviveHandFoot`, 100% by default). |
| A larger piece of an arm or a leg, or badly hurt | Down in the game's injured state, bleeding out over 15 seconds, with blood spreading underneath (unless `SurviveLimb` lets them live). |

Wherever a body lands after a cut, the game's blood pools spread on the floor around
it: the most for a whole-body burst, less for a single piece.

### Kill cam

When you kill someone by driving into them, shooting them or blowing them up, Overkill
can cut to a kill cam. There are two kinds:

- **Basic:** the game slows to 0.15x and a camera sweeps round the victim and pushes in as
  they die, then eases back to your view as normal speed returns.
- **Advanced:** time freezes the moment they die, you included. The camera flies from
  your view to a close-up of their head (longer flights for longer shots), holds for a
  beat, then their death plays out in slow motion as the camera drifts round them. Then
  the speed comes back and the view returns to you.

How the advanced camera gets to the victim is set per kind of kill:

- **By distance** (default): it flies in. On long shots (past 100 m by default) time stays
  frozen while the view first zooms down the line of fire to them, so their area and
  their detailed model load before the camera arrives.
- **Fly:** always flies from your view.
- **Zoom, then cut:** zooms down the line of fire, then cuts to the close-up.
- **Cut:** straight to the close-up.

Kills past 200 m always zoom, then cut, so only the one place has to load.

Gunshot kills (headshots and others, sniper kills included) count at any distance.
Driving, explosion and bleed-out kills count within the kill cam range (60 m by default).
Each kind of kill has its own switch, style, chance and length:

| Kill | Default | Style | Chance | Length |
| --- | --- | --- | --- | --- |
| Driving (you ran them down) | on | basic | 85% | 1.5 s |
| Headshot | on | advanced | 100% | 1.5 s |
| Other gunshot | on | basic | 60% | 1.5 s |
| Explosion | on | basic | 85% | 1.5 s |
| Bleed-out (a maimed ped dying near you) | off | basic | 50% | 1.5 s |

The kill cam only starts while the game is running at normal speed, and it stops at once
if anything else changes the game's speed, so it never fights another mod's slow motion
or time stop. Deaths you did not cause never start it. GTA VI has its own "Cinematic
Kill Shot" camera (in the game's settings); lower its frequency if you get both.

## Requirements

- GTA VI **1.0.2.1**, running under VODKA, larp or another emulator with either
  **VISE**, or **Kerosene** (which brings ViceHook). The setup guide needs ViceHook's
  overlay: Kerosene's own, or the ViceHook bridge that comes with VISE. On Linux it also
  runs under **PengVIn** (a build with native mods), without VISE or Kerosene.
- Overkill checks the game code it calls at startup. On any other build it turns
  itself off and logs why, instead of risking a crash.
- Don't run it together with GoreVI: both switch on the same parts of the game's
  bullet dismemberment.

## Install

1. Download the latest `OverkillVI` zip from
   [Releases](https://github.com/WinterMeat/OverkillVI/releases/latest).
2. Copy `overkill.asi`, and optionally `overkill.ini`, into one folder, depending on what you use:
   - **VISE:** its `plugins` folder (for VODKA: `%LOCALAPPDATA%\VODKA\plugins`).
   - **Kerosene:** its `mods` folder, next to `Kerosene.asi` and `ViceHook.dll`.

   Use one or the other, not both. When updating, keep your existing `overkill.ini`:
   new settings get their defaults.
3. Start the game. Restart if it is already running (under Kerosene, Insert also
   reloads plugins).

The log (`vise.log` under VISE, `ViceHook.log` under Kerosene) should contain:

```text
overkill 1.3.0: dismemberment signatures verified; tuning=ByWeapon kill_cam=1 dying=1
```

### PengVIn (Linux)

1. Unpack `Overkill-<version>-pengvin.zip` from the release into PengVIn's mods folder.
   When updating, keep your existing `overkill.ini`.
2. Turn **Overkill VI** on in the launcher's Mods page: PengVIn starts new mods off.

There is no in-game menu or setup guide: change the settings in `overkill.ini` in the mod's folder. Edits
apply as soon as the file is saved, unless `IniChanges=Off`. The messages that go to
`vise.log` on Windows are in `.pengvin/logs/` in the mods folder.

## Updating from Quicksilver

Quicksilver World Controls 0.3.0 to 0.4.1 had Overkill built in. If you used that, you can
keep it or remove it: when both are installed, `overkill.asi` does the work and the
built-in copy stands down (no double cuts or double blood), and both use the same
`plugins\overkill.ini`. `vise.log` then shows:

```text
[INFO] overkill (bundled): standalone overkill.asi is loaded; the bundled copy stands down
```

## Settings

Open the VISE menu (F4 or Insert) and go to **Extensions & Custom Menus > Overkill**
(under Kerosene: its menu, F4, then **Addons > Overkill**);
the kill cam rows are on **Overkill: Kill cam**, the weapon tuning on
**Overkill: Weapons and gore** (see [Weapon tuning](#weapon-tuning)), and the built-in
tunings and presets on **Overkill: Presets**.
The top row, **Open the setup guide**, walks through the main settings one step at a time
(keyboard: arrows, Enter, Backspace, Esc; pad: d-pad, A, B). It opens by itself the first
time you play, until you finish or close it once (`SetupDone` in `overkill.ini`).
Changes apply immediately and are saved to `overkill.ini` beside `overkill.asi`. Rows marked
"(press)" step through their values each time you press them. Editing `overkill.ini` while the game runs works
too: by default the Overkill page asks whether to apply the edits (see `IniChanges`).

**Presets:** on **Extensions & Custom Menus > Overkill: Presets**, *Save current settings to preset N*
stores every Overkill setting (all pages) in one of three slots, and *Load preset N* brings them back.
Slots are kept in `overkill.ini` as `[preset1]` to `[preset3]`, so they can be copied or shared too.

| Setting | INI key | Default | What it does |
| --- | --- | --- | --- |
| Overkill dismemberment | `Enabled` | `true` | Master switch. |
| Gore is tuned (press) | `Tuning` | `ByWeapon` | `Simple`, `ByType` or `ByWeapon`: see [Weapon tuning](#weapon-tuning). |
| Simple settings | `Simple` | head 0.50, hand 0.10, forearm 0.20, upper arm 0.35, foot 0.10, calf 0.20, thigh 0.35, body 0.50 | One set for every weapon (Simple mode, and anything without its own). |
| A type's settings | `Type.<Type>` (`Type.Pistols`, `Type.CompactSMGs`, `Type.Shotguns`...) | Rockstar Weapons | `inherit` (use Simple), or its own settings. |
| A weapon's settings | `Weapon.<Name>` (`Weapon.Girardi ES9`...) | Rockstar Weapons | `inherit` (use its type), or its own settings. |
| Lose a hand or a foot: live on | `SurviveHandFoot` | `100` | Percent chance someone who loses a hand or a foot stays alive, down and writhing. |
| Lose a larger piece of a limb: live on | `SurviveLimb` | `0` | Percent chance for a forearm, calf, whole arm or whole leg. The rest bleed out (`BleedOutSeconds`). |
| (INI only) | `FatalCuts` | `true` | On: a lost head or a burst kills at once, and a lost hand, foot or limb puts them down to live on or bleed out. Off: the game decides, and people may keep standing after losing a piece. |
| (INI only) | `BleedOutSeconds` | `15` | How long a maimed ped takes to bleed out (2 to 120). |
| Maimed peds crawl and die slowly | `DyingState` | `true` | Off: maimed peds lie limp while they bleed out. |
| (INI only) | `DyingInjuryLevel` | `5` | The game's injury level held while dying (0 to 6). |
| Spare your partner and companions | `SpareCompanions` | `true` | Your partner (Lucia or Jason, whoever you aren't playing) and anyone in your group are left alone, like you: no cuts, no dying state, no bleeding out. |
| Spare story characters | `SpareStoryCharacters` | `true` | The game's story characters (its persistent, named cast) and anyone the game won't let be hurt are left alone. |
| Kill cam (slow motion and camera) | `KillCam` | `true` | Master switch for the kill cam: off means no slowdown and no camera. |
| Kill cam range (press) | `KillCamRange` | `60` | How far away a driving, explosion or bleed-out kill can be: 30, 60, 100, 200 or 500 m (INI: 10 to 2000). Gunshot kills count at any distance. |
| Kill cam on driving kills / headshots / other gunshot kills / explosion kills / bleed-outs | `KillCamDriving`, `KillCamHeadshot`, `KillCamGunshot`, `KillCamExplosion`, `KillCamBleedOut` | see [Kill cam](#kill-cam) | Which kills set it off. |
| ... advanced kill cam (off: basic) | `KillCam<Kind>Advanced` | headshots `true`, others `false` | Advanced: time freezes, the camera flies in, then slow motion. Basic: the quicker slow-motion sweep. |
| ... advanced approach (press) | `KillCam<Kind>Approach` | `Auto` | How the advanced camera gets to the victim. `Auto` (by distance): flies, and past the long-shot distance first zooms down the line of fire while their area loads. `Fly`: always flies. `Zoom`: zooms down the line of fire, then cuts. `Cut`: straight to the close-up. Kills past 200 m always zoom, then cut. |
| ... chance (press) | `KillCam<Kind>Chance` | see [Kill cam](#kill-cam) | How likely it is for that kind of kill: 0, 10, 25, 50, 75, 90 or 100%. |
| ... length (press) | `KillCam<Kind>Seconds` | `1.5` | How long it stays on the victim: 0.75, 1, 1.5, 2, 3, 4 or 5 seconds (INI: 0.3 to 6). |
| Slow motion speed (press) | `KillSlowMoSpeed` | `0.15` | Game speed during the kill cam: 5, 10, 15, 20, 25, 35 or 50% (INI: 0.05 to 0.9). |
| Advanced, long shots: from (press) | `KillCamLongShotDistance` | `100` | From this distance the victim's area loads in full detail, the close-up stays frozen longer, and the `Auto` approach first zooms to them: 50, 75, 100, 150 or 200 m, or off (`0`). Kills past 200 m always count as long shots. |
| Advanced: zoom hold (press) | `KillCamLongShotHold` | `0.45` | Seconds the zoom holds before the camera moves; farther shots hold up to twice this: 0.2, 0.3, 0.45, 0.6, 0.8 or 1 (INI: 0.1 to 2). |
| Advanced, long shots: frozen close-up (press) | `KillCamCloseUpFreeze` | `0.8` | Seconds time stays frozen on the close-up after a long shot: 0.3, 0.5, 0.8, 1.2, 1.6 or 2 (INI: 0.1 to 3). |
| Advanced: fly-in speed (press) | `KillCamFlySpeed` | `1` | How fast the camera flies in: x0.5, x0.75, x1, x1.5 or x2 (INI: 0.25 to 4). |
| (INI only) | `KillSlowMoSeconds` | `0.65` | Shortest slow-motion hold, in seconds. |
| (INI only) | `KillSlowMoRecover` | `0.25` | Seconds to ease back to normal speed. |
| Time between kill cams (press) | `KillSlowMoCooldown` | `2` | Seconds before the next kill cam can start: 0, 1, 2, 3, 5 or 10 (INI: 0 to 30). |
| Blood pools where they land | `BloodPools` | `true` | Blood on the floor where cut bodies land, and under those bleeding out. |
| (INI only) | `BloodAmount` | `6` | Pools for a whole-body burst (1 to 20); a single piece leaves fewer. |
| (INI only) | `FullLimbs` | `true` | Bullets take the whole piece they hit, not a partial cut. |
| (INI only) | `PostMortem` | `true` | Bullets can still cut bodies that have been dead a while. |
| (INI only) | `ExplosionRadius` | `8.0` | How close an explosion must be to count, in metres. |
| (INI only) | `DirectBlastRadius` | `3.0` | An explosion this close (in metres) tears the whole body apart. |
| Log each burst | `Logging` | `false` | Writes one line per cut, per kill cam, per landing and per bleed-out to `vise.log`. |
| When overkill.ini is edited (press) | `IniChanges` | `Ask` | What happens when you edit `overkill.ini` by hand while the game runs. `Ask`: rows at the top of the Overkill page offer to apply the edits now, to always apply them, or to stop asking. `Always`: edits apply as soon as the file is saved. `Off`: edits wait until you reload scripts. |

A tuning in the INI is one line: `cut` or `nocut`, each part's share of max health
(`head=0.30`, or `never`), `torso=` for the bleed-out, `falloff=15-60:0.50` (full
strength to 15 m, 50% from 60 m on) or `falloff=off`, and `drop=0.40` (the chance a cut
limb drops away). For example:

```ini
Tuning=ByWeapon
Type.Shotguns=cut head=0.25 hand=0.10 forearm=0.15 upperarm=0.30 foot=0.10 calf=0.15 thigh=0.35 torso=0.35 falloff=5-15:0.00 drop=0.20
Weapon.Girardi ES9=inherit
```

`Explosions`, `Vehicles`, `Gunshots`, `HealthShare`, `GunshotChance`, `PartThresholds` and
`Cut<Part>` from 1.0 are no longer used (the old body-part values become `Simple` the
first time). `OnlyHitLimb`, `PreciseCuts` and `TorsoBurstShare` from older versions are
not used either.

With logging on, it looks like:

```text
[INFO] overkill: Duke 556 (Rifles, 14 m) took 150 of 150 health (100% counted, bone 0x34C53E77) -> head blasted off: accepted
[INFO] overkill: headshot kill, advanced kill cam (0.15x)
[INFO] overkill: Vehicles (3 m) took 100 of 150 health (67% counted, bone 0x3314F242) -> left calf drops: accepted
[INFO] overkill: lost a leg, dying state (crawl and bleed out) over 15s
[INFO] overkill: body landed 0.43s after the cut (limb, 1 part(s), height 0.10) -> blood=1
[INFO] overkill: bled out
```

## Build

You need Visual Studio 2022 with the C++ x64 tools. Run `build.bat`; it produces
`overkill.asi`. All of Overkill's logic is in `overkill_core.hpp`, which
`overkill.cpp` wraps as a VISE plugin, a ViceHook script and a Kerosene addon. The VISE
SDK headers and Overkill's own declarations of the Kerosene addon ABI are in `include/`.

For Linux, run `./build.sh` (GCC or Clang with C++20); it puts the folder to install in
`dist/Overkill`. `.github/workflows/pengvin.yml` does the same for each published release and
adds the ZIP to it. `overkill_pengvin.cpp` runs the same core on PengVIn's mod interface, and
`overkill_os.hpp` and `overkill_linux.hpp` hold what differs between the systems.

## Credits

See [CREDITS.md](CREDITS.md). In short: the dismemberment request layout comes from
the fxceless/bbc-mods chainsaw research, by way of
WinterMeat's fork of ApolloVulpez's
[QuicksilverVI](https://github.com/ApolloVulpez/QuicksilverVI), which also supplied the ragdoll request.
The three bullet-dismemberment switches were found by Ridz in GoreVI; Overkill writes
them anew against the game's code. VISE is by letilav0 and contributors.

## License

GPL-3.0-only (see [LICENSE](LICENSE)). The VISE SDK headers in `include/` keep their
MIT license ([LICENSES/VISE-MIT.txt](LICENSES/VISE-MIT.txt)).

This is an unofficial single-player community mod. It is not affiliated with or
endorsed by Rockstar Games or Take-Two. It contains no game code or assets.
