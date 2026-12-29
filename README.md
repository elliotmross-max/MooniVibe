# MooniVibe

A stereo phase shifter for Ableton Move, as a [Schwung](https://github.com/charlesvestal/schwung) audio effect.

**Status: working.** Builds for the Move, installs from the module tarball, and runs on hardware. One page of eight knobs, fifteen parameters.

**The manual: [PDF](docs/MooniVibe-manual.pdf)** — what it is, every control, and the part substitutions that give it its character.

---

## What it is

Four all-pass stages whose corner frequencies are swept by a lamp-driven LFO.
The sweep moves a comb of notches through the signal. The photocells are
deliberately mismatched, so the stages never move quite together, and Stereo
Spread offsets the two channels.

```
  ┌── in ──► allpass 1 ──► allpass 2 ──► allpass 3 ──► allpass 4 ──┐
  │            ▲              ▲              ▲              ▲      │
  │            └──── lamp-driven photocells, a set per side ───────┘
  │                                                                │
  └─────────────────────► mix ◄────────────────────────────────────┘
                            │
                            ▼
                          out (stereo)
```

**Four all-pass stages** sweep a comb of notches through the signal — that is
the phasing. **Six stages** is available for a deeper, more vocal sweep.

**A lamp drives the sweep.** The two channels follow the same LFO, offset by
**Stereo Spread**, and a bias control sets where the sweep sits at rest. The
lamp takes about 12 ms to brighten and 25 ms to darken on the Stock grade, so
fast sweeps lean and hang.

**Every part is swappable**, which is the point of the instrument:

- **Capacitor** sets the corner frequency — Stock 220n, Dark 100n, Mid 47n, Bright 22n (smaller is higher)
- **Lamp** sets how evenly the photocells match and how the lamp lags — Matched, Stock, Wide, Drift
- **Cell Mismatch** sets how much of that mismatch is applied
- **Drive Res** sets how hard the signal hits the circuit — Clean 100k, Stock 47k, Hot 22k, Slam 10k
- **Diodes** adds clipping — None, Silicon, Germanium, LED

The combinations are where the character comes from. A slow, matched, clean
sweep is a gentle chorus; a fast, drifting one with germanium clipping is
something else entirely.

**Mode** switches between Vibrato and Chorus. Vibrato is the phase-shifted path
alone, so **Mix** only acts in Chorus. **Speed** runs from 0.02 Hz to 12 Hz.

## The page

Eight knobs, and the rest in the parameter menu:

| Knob | What it does |
|---|---|
| Speed | lamp sweep rate, 0.02–12 Hz |
| Intensity | sweep depth |
| Mix | dry/wet balance |
| Output | level |
| Lamp LFO | second LFO rate |
| Lamp Bias | where the sweep sits at rest |
| Capacitor | all-pass corner frequency |
| Lamp | how evenly the photocells match |

Also available: Mode (Vibrato / Chorus), Drive Res, Diodes, Stages (4 or 6),
LFO Shape (Sine / Triangle / Soft Square), Stereo Spread, Cell Mismatch.

## Web panel

With the module installed, open Schwung Manager at `http://move.local:7700`,
go to **Remote UI** and pick the slot that holds MooniVibe. The panel has all
fifteen parameters on four pages:

- **VIBE** — the notches where the sweep rests and at its two ends
- **SWEEP** — the first notch moving over time, left and right
- **CELLS** — how far each photocell travels, and how fast
- **DRIVE** — what the input resistor and diodes do to a test tone

## Installing on Move

Install from Schwung Manager, or from the release tarball:

```shell
scp moonivibe-module.tar.gz ableton@move.local:/data/UserData/
ssh ableton@move.local 'tar -xzf /data/UserData/moonivibe-module.tar.gz \
  -C /data/UserData/schwung/modules/audio_fx/'
```

The tarball's top level is `moonivibe/`. Extract it into the folder **above**
the module folder, not into the module folder itself.

Reboot the Move, then add MooniVibe to a Signal Chain slot.

## Building

To cross-compile for the Move and deploy:

```shell
bash scripts/build.sh
```

`build.sh` writes `build/moonivibe-module.tar.gz`, whose top level is
`moonivibe/`. Install it as above.

## Testing

```shell
bash scripts/test.sh
```

This builds the plugin for your own machine and checks how it behaves, and that
`module.json` and the web panel list the same parameters as the plugin.

## Notes

The effect can be subtle at low Intensity and Mix settings. That is the
circuit, not a fault: a phase shifter sums the swept signal back against the
dry one, and the notches only deepen as the two combine. Raise Intensity for a
wider sweep and Mix for more of the wet signal.

## Files

```
src/moonivibe.c              the effect: all-pass stages and the lamp model
src/moonivibe.h              types and the stage struct
src/moonivibe_meta.h         chain_params and ui_hierarchy
src/schwung_moonivibe.c      the plugin wrapper
module.json                  the manifest
help.json                    the on-device help text
web_ui.html                  the web panel, with remote-ui.css, .js and schema
scripts/build.sh             cross-compile and package
scripts/test.sh              the tests in tests/
vendor/schwung/plugin_api_v1.h  Schwung's header, vendored
docs/MooniVibe-manual.pdf    the manual
tools/build_manual.py        rebuilds the manual
```

## Credits and licensing

Original code, MIT. No third-party source is copied. Schwung's plugin API
header is MIT, © Charles Vestal and contributors, and is vendored verbatim in
`vendor/schwung/`.

Thanks to [Schwung](https://github.com/charlesvestal/schwung) for the module
platform, and to the other effect modules whose layout conventions were
followed here.
