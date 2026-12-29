# SCP - Containment Breach for 3DS (unofficial port)

A native Nintendo 3DS port of [SCP - Containment Breach](https://github.com/regalis11/scpcb),
rewritten in C on citro3d, with toned-down visuals for the hardware.

## Status

The whole game is in: every room, item, creature and room event of the original, from the intro to
both gates and their endings. [PORT_STATUS.md](PORT_STATUS.md) lists what has been seen working in an
emulator and what is only coded so far.

- **Facility:** the original map generator with seeds, all 96 rooms, streamed in around the player,
  with elevators, levers, security cameras, monitors, decals, smoke and room ambience.
- **Places:** the intro, the pocket dimension, SCP-860's forest, the maintenance tunnels,
  dimension 1499, Gate A and Gate B.
- **Creatures:** 173, 106, 096, 049 and its zombies, 939, 966, 066, 372, 513-1, 035, 1048, 1048-A,
  860-2, the 1499 people, the SCP-008 surgeon, guards, Nine-Tailed Fox and their helicopters.
- **Items:** all of them, with the original effects, messages, batteries, SCP-914 recipes, SCP-294
  drinks and SCP-1025 diseases.
- **Game:** Safe, Euclid, Keter and Custom difficulty, named saves, 37 achievements, options,
  credits and the original console.

**Different from the PC game**

- Some map seeds give another map than on PC.
- Saves from v1.2 and older don't load in v1.3.

**Visual cuts:** textures are 128 px (256 px for lightmaps), there's no dynamic lighting or bump
mapping, and black fog limits the view to about 6 m.

## Building

Needs devkitPro with devkitARM, libctru, citro3d and citro2d; Python 3 with Pillow and numpy;
and ffmpeg on `PATH` for the audio.

```
git clone --depth 1 https://github.com/regalis11/scpcb.git upstream
py -3 tools/convert.py      # rooms, models, items, textures, menu art -> romfs/
py -3 tools/audio.py        # sounds and music -> romfs/sfx/ (IMA ADPCM)
make                        # from the devkitPro MSYS2 shell; make DEBUG=1 adds debug keys
```

Run `scpcb3ds.3dsx` in Azahar, or on hardware through the Homebrew Launcher. Sound on hardware
needs the dumped DSP firmware at `sdmc:/3ds/dspfirm.cdc`. The build is about 285 MB and
targets the New 3DS.

## Controls

| Input | Action |
|---|---|
| Circle Pad | Move |
| C-Stick | Look |
| LOOK tab (touch screen) | Drag on the bottom screen to look, with USE and BLINK buttons. For the Old 3DS |
| A or L | Use: press a door button, pick up an item, pull a lever |
| X or R | Blink (hold to keep your eyes closed) |
| Y or D-Pad Up | Sprint |
| B or D-Pad Down | Crouch |
| Touch screen | Inventory: tap an item to hold it, tap it twice to use it, drag it to combine. Keypads, documents, S-NAV map |
| START | Pause menu |

To use a keycard, tap it in the inventory to hold it, then press A at the door's slot.

`make DEBUG=1` adds SELECT for noclip; in noclip, D-Pad Left/Right jumps between doors and
D-Pad Up takes the next item.

## Roadmap

![Roadmap](docs/img/roadmap.png)

## License and credits

SCP - Containment Breach was created by Joonas "Regalis" Rikkonen and contributors,
and is based on the works of the SCP Foundation community (http://www.scp-wiki.net/).
The game and its source code are licensed under
[Creative Commons Attribution-ShareAlike 3.0](http://creativecommons.org/licenses/by-sa/3.0/),
and this port is distributed under the same license. The HUD font is an original 5x7 pixel
font made for this port.
