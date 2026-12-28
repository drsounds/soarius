# Soarius

![Soarius](docs/screenshot.png)

An arpeggiator with a grid, as a MIDI plugin for your DAW. Hold a chord, and Soarius plays its notes in
the order you draw. It sends MIDI to a channel you choose and makes no sound of its own.

For Windows, as VST 3, CLAP and an app. **[Download it from Releases](https://github.com/drsounds/soarius/releases).**

## The grid

Each row is a note of the chord you hold, not a fixed pitch: row 1 is the first note, row 2 the second,
and so on. Time goes from left to right through one bar. Draw once, and the pattern fits every chord.

| To | Do this |
| --- | --- |
| Add a note | Click an empty place. Keep the button down and drag to make it longer |
| Remove a note | Click it, or drag over several with the right button |
| Move a note | Drag it |
| Change its length | Drag its right end |
| Change how loud it is | Drag in **Velocity** below the grid |
| Begin with something | **Fill bar**: up, down, up and down, down and up, outside in, random or whole chords |

Several notes at the same time are fine.

**Variation.** The pattern has one to eight bars, shown small above the grid, and starts over after the last.
**+** adds a bar that begins as a copy of the one before, so you only change what should be different.
**Copy** and **Paste** work between bars.

## Playing

1. Put Soarius on an instrument track and play or draw chords there. It is listed as an instrument because
   many hosts only take MIDI from those.
2. On another track with a synthesizer, choose Soarius' track as the MIDI input and turn on monitoring. In
   Ableton Live that is **MIDI From** → the track → **Soarius**, with **Monitor** on **In**. In CLAP hosts
   it is a note effect and can stand before the synthesizer on the same track.

The app takes chords from a MIDI keyboard, chosen under **File → Preferences**, or from the computer's: A is
C, W is C#, S is D and so on, Z and X change octave. It sends to a MIDI port, such as one made by
[loopMIDI](https://www.tobias-erichsen.de/software/loopmidi.html). It doesn't keep the pattern when it is
closed; a DAW keeps it with the project.

## Settings

| Setting | |
| --- | --- |
| Time signature | How long a bar of the grid is, 4/4 from the start |
| Grid | Where new notes snap to: 1/4 to 1/32, with triplets. Notes that are there keep their time |
| Bars | How many bars there are before the pattern starts over |
| Pattern follows | **The song**: the pattern lies along the song's bars while it plays. **Each chord**: it starts from the first bar with every new chord. When the song stands still it always starts with the chord |
| First note is | The lowest key, or the one pressed first |
| Extra rows | What rows above the chord's last note play: the chord an octave up, the same notes again, or nothing |
| Note length | How much of its length in the grid a note sounds |
| Octave | Moves everything by octaves |
| Key velocity | How much it matters how hard the keys are pressed |
| Hold | Goes on after you let go, until the next chord or until the song stops. The sustain pedal does the same while it is down |
| Input channel | Where the chords come from. Notes on other channels pass through |
| Output channel | Where the arpeggio goes. Wheels and controllers go along |
| Host's tempo, Tempo | The DAW's tempo or one of its own. While the pattern follows a playing song, it is always the DAW's |

They are dragged, or typed after a click. A right click puts one back. The host can automate all of them but
the grid.

## Downloads

Each build of `main` is on the [Releases page](https://github.com/drsounds/soarius/releases):

- `Soarius-…-setup.exe`: an installer for the VST 3 plugin, the CLAP plugin and the app.
- `Soarius-….zip`: the same files to copy yourself. `README.txt` in it says where they go.

A tag such as `v0.1.0`, the version in `config.h`, makes a release without a build number. The files of a
pull request are at the bottom of its run under Actions. They aren't signed, so Windows warns about an
unknown publisher the first time. The interface needs a graphics driver with OpenGL 2, which every ordinary
Windows PC has.

## Building

Needs CMake and Visual Studio 2022. Everything else is downloaded, at fixed versions.

    cmake -S . -B build -A x64
    cmake --build build --config Release
    ctest --test-dir build -C Release
    cmake --install build --config Release --prefix stage

It also builds on Linux, to work on it there.

- `src/engine`: the pattern and the arpeggiator. No plugin or interface in it.
- `src/plugin`, `src/ui`: the [iPlug2](https://github.com/iPlug2/iPlug2) plugin and what it draws.
- `tests/engine_test.cpp` tests the arpeggiator, `tests/plugin_test.cpp` plays the built CLAP plugin as a
  DAW would.

## Licence

Copyright 2026 drsounds. Free software under the [GNU General Public License, version 3](LICENSE). What it is
built with has licences of its own, which come with each download.
