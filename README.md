# Overkill VI

A [VISE](https://github.com/letilav0/VISE) plugin for **GTA VI 1.0.2.1** that makes
heavy damage tear people apart. A direct hit from a tank shell, rocket or grenade
blows them to pieces. A big hit on an arm, leg or head (a gunshot, a car, a blast)
takes off just that limb. A headshot that takes the head kills on the spot, someone
who loses a leg drops and bleeds out on the floor, and blood pools where the bodies land.

It uses the game's own dismemberment, ragdoll and blood-pool systems, so everything
you see is the game's native effect. It adds no models, textures or sounds.

Overkill is also bundled into
[Quicksilver World Controls](https://github.com/WinterMeat/QuickSilverVI-TheBoys)
0.3.0 and later. Install either one: see [Overkill and Quicksilver](#overkill-and-quicksilver).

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
| A hit anywhere on an arm or leg | That whole arm or leg |
| An explosion or vehicle hit to the torso that takes 90% of max health | Head, both arms and both legs |
| Any other hit to the torso, including gunshots | Nothing |
| Anything else | Nothing |

Hits on fingers, toes or the face count as the nearest limb. A ped can lose more
than one limb over several hits (an arm, then a leg); nothing comes off twice. The
player is never affected.

### What happens next

| Lost | Result |
| --- | --- |
| The head, or the whole body | Dead at once. No more headless runners. |
| A leg | Drops to the floor and stays down, bleeding out over 15 seconds, with blood spreading underneath. |
| An arm | Survivable. |

Wherever a body lands after a cut, the game's blood pools spread on the floor around
it: the most for a whole-body burst, less for a single limb.

## Requirements

- GTA VI **1.0.2.1**, running under VODKA or larp with **VISE** installed.
- Overkill checks the game code it calls at startup. On any other build it turns
  itself off and logs why, instead of risking a crash.

## Install

1. Download `OverkillVI-0.3.2.zip` from
   [Releases](https://github.com/WinterMeat/OverkillVI/releases/latest).
2. Copy `overkill.asi`, and optionally `overkill.ini`, into your VISE `plugins`
   folder (for VODKA: `%LOCALAPPDATA%\VODKA\plugins`). When updating, keep your
   existing `overkill.ini`: new settings get their defaults.
3. Start the game. VISE only loads new plugins at startup, so restart if the game
   is already running.

`vise.log` should contain:

```text
[INFO] overkill 0.3.2: dismemberment signatures verified; explosions=1 vehicles=1 gunshots=1 share=0.50 only_hit_limb=1
[INFO] loaded plugin 'overkill.asi'
```

## Overkill and Quicksilver

There are two ways to get Overkill:

- **Overkill on its own:** this plugin, `overkill.asi`.
- **Quicksilver with Overkill bundled:** Quicksilver World Controls 0.3.0 and later
  contain the same Overkill code. Nothing else to install.

Both use the same `plugins\overkill.ini` and the same **Overkill** menu page, so your
settings carry over either way. If both are installed, the standalone `overkill.asi`
does the work and Quicksilver's bundled copy stands down (no double cuts or double
blood). `vise.log` then shows:

```text
[INFO] overkill (bundled): standalone overkill.asi is loaded; the bundled copy stands down
```

## Settings

Open the VISE menu (F4 or Insert) and go to **Extensions & Custom Menus > Overkill**.
Changes apply immediately and are saved to `plugins\overkill.ini`:

| Setting | INI key | Default | What it does |
| --- | --- | --- | --- |
| Overkill dismemberment | `Enabled` | `true` | Master switch. |
| Only the hit limb comes off | `OnlyHitLimb` | `true` | Off: every cut removes head, arms and legs, as in 0.1.0. |
| Explosions tear bodies apart | `Explosions` | `true` | Explosion kills and heavy explosion hits. |
| Hard vehicle hits tear bodies apart | `Vehicles` | `true` | Being run over or rammed hard. |
| Gunshots and other big hits count | `Gunshots` | `true` | Gunshots, melee and any other cause, using the same damage threshold. |
| Damage needed | `HealthShare` | `0.50` | Share of max health one hit must remove before anything comes off. Lower values mean more cuts. |
| Headshots kill, lost legs bleed out | `FatalCuts` | `true` | Off: peds keep whatever health the hit left them, as before 0.3. |
| (INI only) | `BleedOutSeconds` | `15` | How long someone who lost a leg takes to bleed out (2 to 120). |
| Blood pools where they land | `BloodPools` | `true` | Blood on the floor where cut bodies land, and under those bleeding out. |
| (INI only) | `BloodAmount` | `6` | Pools for a whole-body burst (1 to 20); a single limb leaves fewer. |
| (INI only) | `PreciseCuts` | `false` | Experimental: cut at the hand, forearm, calf or foot that was hit, not the whole limb. The game may not show these cuts. |
| (INI only) | `ExplosionRadius` | `8.0` | How close an explosion must be to count, in metres. |
| (INI only) | `DirectBlastRadius` | `3.0` | An explosion this close (in metres) tears the whole body apart. |
| (INI only) | `TorsoBurstShare` | `0.90` | Share of max health an explosion or vehicle hit to the torso must remove to tear the whole body apart. |
| Log each burst | `Logging` | `false` | Writes one line per burst (with the part hit), per ignored big hit, per landing and per bleed-out to `vise.log`. |

With logging on, it looks like:

```text
[INFO] overkill: gunshot/hit took 150 of 150 health (bone 0x34C53E77) -> head: accepted
[INFO] overkill: vehicle took 100 of 150 health (bone 0x3314F242) -> left leg: accepted
[INFO] overkill: lost a leg, bleeding out over 15s
[INFO] overkill: body landed 1.29s after the cut (limb, 1 part(s), height 0.34) -> blood=1
[INFO] overkill: bled out
```

## Build

You need Visual Studio 2022 with the C++ x64 tools. Run `build.bat`; it produces
`overkill.asi`. All of Overkill's logic is in `overkill_core.hpp`, which
`overkill.cpp` wraps as a VISE plugin and Quicksilver includes directly. The VISE
SDK headers are in `include/`.

## Credits

See [CREDITS.md](CREDITS.md). In short: the dismemberment request layout comes from
the fxceless/bbc-mods chainsaw research, by way of
[Quicksilver World Controls](https://github.com/WinterMeat/QuickSilverVI-TheBoys)
(a fork of ApolloVulpez's QuicksilverVI), which also supplied the ragdoll request.
VISE is by letilav0 and contributors.

## License

GPL-3.0-only (see [LICENSE](LICENSE)). The VISE SDK headers in `include/` keep their
MIT license ([LICENSES/VISE-MIT.txt](LICENSES/VISE-MIT.txt)).

This is an unofficial single-player community mod. It is not affiliated with or
endorsed by Rockstar Games or Take-Two. It contains no game code or assets.
