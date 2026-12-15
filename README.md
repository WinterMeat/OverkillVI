# Overkill VI

A [VISE](https://github.com/letilav0/VISE) plugin for **GTA VI 1.0.2.1** that makes
heavy damage tear people apart. Hit someone directly with a tank shell, rocket or
grenade, or plough into them with a car, and they lose their head, arms and legs
instead of just falling over.

It uses the game's own dismemberment system, so the gore is the game's native
effect. It adds no models or textures.

## How it works

Every game tick, Overkill reads the health of every ped in the world. If a ped loses
a large share of their health in a single hit (50% by default), Overkill checks what
did it:

- **Explosion:** an explosion within 8 m of the ped (tank shells, rockets, grenades,
  sticky bombs, exploding cars and so on).
- **Vehicle:** the ped was hit by any vehicle (run over or rammed).

If either one matches, Overkill asks the game's dismemberment manager to remove the
head and both arms and legs. Explosions throw the pieces harder than vehicle hits.
The player is never affected, and ordinary gunfire is ignored unless you turn on
**Any huge hit**.

## Requirements

- GTA VI **1.0.2.1**, running under VODKA or larp with **VISE** installed.
- Overkill checks the game code it calls at startup. On any other build it turns
  itself off and logs why, instead of risking a crash.

## Install

1. Download `OverkillVI-0.1.0.zip` from
   [Releases](https://github.com/WinterMeat/OverkillVI/releases/latest).
2. Copy `overkill.asi`, and optionally `overkill.ini`, into your VISE `plugins`
   folder (for VODKA: `%LOCALAPPDATA%\VODKA\plugins`).
3. Start the game. VISE only loads new plugins at startup, so restart if the game
   is already running.

`vise.log` should contain:

```text
[INFO] overkill 0.1.0: dismemberment signatures verified; explosions=1 vehicles=1 any=0 share=0.50
[INFO] loaded plugin 'overkill.asi'
```

## Settings

Open the VISE menu (F4 or Insert) and go to **Extensions & Custom Menus > Overkill**.
Changes apply immediately and are saved to `plugins\overkill.ini`:

| Setting | INI key | Default | What it does |
| --- | --- | --- | --- |
| Overkill dismemberment | `Enabled` | `true` | Master switch. |
| Explosions tear bodies apart | `Explosions` | `true` | Explosion kills and heavy explosion hits. |
| Hard vehicle hits tear bodies apart | `Vehicles` | `true` | Being run over or rammed hard. |
| Any huge hit tears bodies apart | `AnyHeavyHit` | `false` | Any cause, if one hit takes `AnyHeavyHitShare` (90%) of health. Includes gunshots, so most headshots will burst. |
| Damage needed | `HealthShare` | `0.50` | Share of max health that one explosion or vehicle hit must remove. Lower values mean more bursts. |
| (INI only) | `ExplosionRadius` | `8.0` | How close an explosion must be, in metres. |
| Log each burst | `Logging` | `false` | Writes one line per burst, and per ignored big hit, to `vise.log`. |

With logging on, each burst looks like:

```text
[INFO] overkill: explosion took 150 of 150 health -> dismember accepted
```

## Build

You need Visual Studio 2022 with the C++ x64 tools. Run `build.bat`; it produces
`overkill.asi`. The VISE SDK headers are in `include/`.

## Credits

See [CREDITS.md](CREDITS.md). In short: the dismemberment request layout comes from
the fxceless/bbc-mods chainsaw research, by way of
[Quicksilver World Controls](https://github.com/WinterMeat/QuickSilverVI-TheBoys).
VISE is by letilav0 and contributors.

## License

GPL-3.0-only (see [LICENSE](LICENSE)). The VISE SDK headers in `include/` keep their
MIT license ([LICENSES/VISE-MIT.txt](LICENSES/VISE-MIT.txt)).

This is an unofficial single-player community mod. It is not affiliated with or
endorsed by Rockstar Games or Take-Two. It contains no game code or assets.
