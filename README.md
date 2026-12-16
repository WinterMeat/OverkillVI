# Overkill VI

A [VISE](https://github.com/letilav0/VISE) plugin for **GTA VI 1.0.2.1** that makes
heavy damage tear people apart, piece by piece. A bullet, a car or a blast takes off
the exact piece it hits: a hand, a forearm, an upper arm, a foot, a calf, a thigh or
the head. A direct hit from a tank shell, rocket or grenade blows the whole body apart.
People who lose a limb go down conscious, crawling and writhing, and bleed out. Your
best kills get a kill cam: a quick slow-motion sweep, or an advanced one where time
freezes at the kill and the camera flies to the victim.

It uses the game's own dismemberment, injury, ragdoll, camera and blood-pool systems,
so everything you see is the game's native effect. It adds no models, textures or sounds.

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

Every game tick, Overkill reads the health of every ped in the world. If a ped loses
a large share of their health in a single hit (50% by default), Overkill checks what
did it:

- **Explosion:** an explosion within 8 m of the ped (tank shells, rockets, grenades,
  sticky bombs, exploding cars and so on).
- **Vehicle:** the ped was hit by any vehicle (run over or rammed).
- **Gunshot or anything else:** any other cause, such as gunshots or melee.

Overkill then reads which bone the game recorded for the hit and decides what
comes off:

| The hit | What comes off |
| --- | --- |
| An explosion within 3 m of the body (a direct hit) | Head, both arms and both legs |
| A hit on the head | The head |
| A hit on a hand, forearm, upper arm, foot, calf or thigh | That piece (and everything beyond it) |
| A hit on the torso | Nothing; a big enough hit puts them into the dying state |

Hits on fingers, toes or the face count as the nearest piece. A ped can lose more
than one piece over several hits (a hand, then a leg); nothing comes off twice. The
player is never affected.

On top of that, gunshots also go through the game's own bullet dismemberment, which
Overkill switches on fully: every hit that the game's roll lets through (75% by default)
takes the piece it hit, even on bodies that have been dead for a while.

### What happens next

| Lost | Result |
| --- | --- |
| The head, or the whole body | Dead at once. No more headless runners. |
| An arm or a leg, or badly hurt | Down in the game's injured state: conscious, crawling and writhing, bleeding out over 15 seconds, with blood spreading underneath. |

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

- GTA VI **1.0.2.1**, running under VODKA or larp with **VISE** installed.
- Overkill checks the game code it calls at startup. On any other build it turns
  itself off and logs why, instead of risking a crash.
- Don't run it together with GoreVI: both switch on the same parts of the game's
  bullet dismemberment.

## Install

1. Download `OverkillVI-0.5.0.zip` from
   [Releases](https://github.com/WinterMeat/OverkillVI/releases/latest).
2. Copy `overkill.asi`, and optionally `overkill.ini`, into your VISE `plugins`
   folder (for VODKA: `%LOCALAPPDATA%\VODKA\plugins`). When updating, keep your
   existing `overkill.ini`: new settings get their defaults.
3. Start the game. VISE only loads new plugins at startup, so restart if the game
   is already running.

`vise.log` should contain:

```text
[INFO] overkill 0.5.0: dismemberment signatures verified; explosions=1 vehicles=1 gunshots=1 share=0.50 kill_cam=1 dying=1
[INFO] loaded plugin 'overkill.asi'
```

## Updating from Quicksilver

Quicksilver World Controls 0.3.0 to 0.4.1 had Overkill built in. If you used that, you can
keep it or remove it: when both are installed, `overkill.asi` does the work and the
built-in copy stands down (no double cuts or double blood), and both use the same
`plugins\overkill.ini`. `vise.log` then shows:

```text
[INFO] overkill (bundled): standalone overkill.asi is loaded; the bundled copy stands down
```

## Settings

Open the VISE menu (F4 or Insert) and go to **Extensions & Custom Menus > Overkill**;
the kill cam rows are on **Extensions & Custom Menus > Overkill: Kill cam**.
Changes apply immediately and are saved to `plugins\overkill.ini`. Rows marked
"(press)" step through their values each time you press them.

| Setting | INI key | Default | What it does |
| --- | --- | --- | --- |
| Overkill dismemberment | `Enabled` | `true` | Master switch. |
| Explosions tear bodies apart | `Explosions` | `true` | Explosion kills and heavy explosion hits. |
| Hard vehicle hits take off what they hit | `Vehicles` | `true` | Being run over or rammed hard. |
| Gunshots and other big hits count | `Gunshots` | `true` | Gunshots, melee and any other cause, using the same damage threshold. |
| Damage needed (press) | `HealthShare` | `0.50` | Share of max health one hit must remove before anything comes off. Lower values mean more cuts. |
| Lost heads kill, lost limbs bleed out | `FatalCuts` | `true` | Off: peds keep whatever health the hit left them. |
| (INI only) | `BleedOutSeconds` | `15` | How long a maimed ped takes to bleed out (2 to 120). |
| Maimed peds crawl and die slowly | `DyingState` | `true` | Off: maimed peds lie limp while they bleed out. |
| (INI only) | `DyingInjuryLevel` | `5` | The game's injury level held while dying (0 to 6). |
| Kill cam (slow motion and camera) | `KillCam` | `true` | Master switch for the kill cam: off means no slowdown and no camera. |
| Kill cam range (press) | `KillCamRange` | `60` | How far away a driving, explosion or bleed-out kill can be: 30, 60, 100, 200 or 500 m (INI: 10 to 2000). Gunshot kills count at any distance. |
| Kill cam on driving kills / headshots / other gunshot kills / explosion kills / bleed-outs | `KillCamDriving`, `KillCamHeadshot`, `KillCamGunshot`, `KillCamExplosion`, `KillCamBleedOut` | see [Kill cam](#kill-cam) | Which kills set it off. |
| ... advanced kill cam (off: basic) | `KillCam<Kind>Advanced` | headshots `true`, others `false` | Advanced: time freezes, the camera flies in, then slow motion. Basic: the quicker slow-motion sweep. |
| ... chance (press) | `KillCam<Kind>Chance` | see [Kill cam](#kill-cam) | How likely it is for that kind of kill: 0, 10, 25, 50, 75, 90 or 100%. |
| ... length (press) | `KillCam<Kind>Seconds` | `1.5` | How long it stays on the victim: 0.75, 1, 1.5, 2, 3, 4 or 5 seconds (INI: 0.3 to 6). |
| (INI only) | `KillSlowMoSpeed` | `0.15` | Game speed during the kill cam (0.05 to 0.9). |
| (INI only) | `KillSlowMoSeconds` | `0.65` | Shortest slow-motion hold, in seconds. |
| (INI only) | `KillSlowMoRecover` | `0.25` | Seconds to ease back to normal speed. |
| (INI only) | `KillSlowMoCooldown` | `2` | Seconds before the next kill cam can start. |
| Blood pools where they land | `BloodPools` | `true` | Blood on the floor where cut bodies land, and under those bleeding out. |
| (INI only) | `BloodAmount` | `6` | Pools for a whole-body burst (1 to 20); a single piece leaves fewer. |
| (INI only) | `FullLimbs` | `true` | Bullets take the whole piece they hit, not a partial cut. |
| (INI only) | `PostMortem` | `true` | Bullets can still cut bodies that have been dead a while. |
| (INI only) | `GunshotChance` | `75` | Chance (0 to 100) that a bullet hit dismembers. 0 keeps the game's own roll. |
| (INI only) | `ExplosionRadius` | `8.0` | How close an explosion must be to count, in metres. |
| (INI only) | `DirectBlastRadius` | `3.0` | An explosion this close (in metres) tears the whole body apart. |
| Log each burst | `Logging` | `false` | Writes one line per cut, per kill cam, per landing and per bleed-out to `vise.log`. |

`OnlyHitLimb`, `PreciseCuts` and `TorsoBurstShare` from older versions are no longer
used: cuts always take the piece that was hit.

With logging on, it looks like:

```text
[INFO] overkill: gunshot/hit took 150 of 150 health (bone 0x34C53E77) -> head: accepted
[INFO] overkill: headshot kill, advanced kill cam (0.15x)
[INFO] overkill: vehicle took 100 of 150 health (bone 0x3314F242) -> left calf: accepted
[INFO] overkill: lost a leg, dying state (crawl and bleed out) over 15s
[INFO] overkill: body landed 0.43s after the cut (limb, 1 part(s), height 0.10) -> blood=1
[INFO] overkill: bled out
```

## Build

You need Visual Studio 2022 with the C++ x64 tools. Run `build.bat`; it produces
`overkill.asi`. All of Overkill's logic is in `overkill_core.hpp`, which
`overkill.cpp` wraps as a VISE plugin. The VISE
SDK headers are in `include/`.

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
