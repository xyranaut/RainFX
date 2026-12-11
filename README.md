# RainFX for SA

Rain you can see, for SA (PC, 1.0 US): puddles that form as it rains,
drops on the screen that follow you, not the camera, and blood on the screen
when someone is hurt close to you.

**Status: v0.x, being tried in the game.**

## What it does

**Puddles.** As it rains, the roads and pavements get wet and puddles form
where you look. The harder and longer it rains, the more and bigger they
get, a few at a time, all around you. They show the sky faintly, as a puddle does (wet ground
darkens, a puddle gives back a little of the light above it, never a mirror),
with rings where the rain falls in them. After the rain they shrink and dry
over a few minutes. At night the game's own reflections of lights on wet
roads still play over them. Grass, sand and dirt stay as they are, and so do
places under a roof or a bridge.

**Drops on the screen**, when the rain reaches the camera: small and clear,
with a thin rim and a glint, not bubbles. How many depends on you, not on the
camera:

| Where you are | Drops |
|---|---|
| On foot | some |
| On a bike, a quad or a BMX | more |
| In an open-top car (a convertible with its roof down, a BF Injection, a Bandito, a Feltzer) | more |
| On a boat | a few more than on foot |
| In a closed car, a plane, a helicopter | none |
| Under a roof, a bridge, in a tunnel | none |

They come faster the faster you go, and run down and aside with your own
movement. Turning the camera leaves them where they are: no streaks.

**Blood on the screen**, when someone is shot or cut within a few metres of
the camera (you too): dark red drops, more the closer it is, that gather,
run down slowly and fade after a few seconds. Never from behind the camera,
in a cutscene or under water. It has its own switch, apart from the rain's.

## Settings

`RainFX.ini`, next to the plugin:

| Section | Key | What it does | Default |
|---|---|---|---|
| Puddles | Enabled | Puddles on or off | 1 |
| Puddles | Count | The most puddles at once | 60 |
| Puddles | Reflection | How much of the sky they show, 0 to 1 | 0.6 |
| Puddles | Darken | How much darker the ground under one is, 0 to 1 | 0.35 |
| Puddles | Ripples | Rings where the rain falls in them | 1 |
| Drops | Enabled | Drops on the screen on or off | 1 |
| Drops | Amount | How many, 1 as made (0 to 4) | 1.0 |
| Drops | Size | How big, 1 as made (0.25 to 3) | 1.0 |
| Blood | Enabled | Blood on the screen on or off | 1 |
| Test | ForceRain | A rain strength (0 to 1) to try it in any weather | 0 |

## Installing

Put `RainFX.asi` and `RainFX.ini` in the game's folder (or its `scripts`
folder) with an ASI loader. Other plugins that draw drops on the screen (Rain
Droplets, SkyGfx's water drops and the like) are best left out: two sets of
drops at once.

[MacAndreas](https://github.com/Mac-Andreas/app) builds it from this source
and ships it.

## Building

A 32-bit Windows DLL:

```
cmake -S . -B build -A Win32
cmake --build build --config Release
```

Each push builds it on GitHub; a tag makes a release.

## Credits

The idea comes from Rain Mods by TrushinVlad, updated by ArtemQa146 (puddles
and drops on the screen as a CLEO script). RainFX is its own code.

## Licence

MIT (`LICENSE`).
