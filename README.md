# MooniVibe

A stereo phase shifter for Ableton Move, as a [Schwung](https://github.com/charlesvestal/schwung) audio effect.

**Status: working.** Builds for the Move, installs from the module tarball, and runs on hardware. One page of eight knobs, fifteen parameters.

**The manual: [PDF](docs/MooniVibe-manual.pdf)** — what it is, every control, and the part substitutions that give it its character.

---

## What it is

Four all-pass stages whose corner frequencies are swept by a lamp-driven LFO.
The sweep moves a comb of notches through the signal, and the two channels are
swept by deliberately mismatched photocells, so they never sit on top of each
other.

```
  ┌── in ──► allpass 1 ──► allpass 2 ──► allpass 3 ──► allpass 4 ──┐
  │            ▲              ▲              ▲              ▲      │
  │            └──── lamp-driven photocells, one pair per side ────┘
  │                                                                │
  └─────────────────────► mix ◄────────────────────────────────────┘
                            │
                            ▼
                          out (stereo)
```

**Four all-pass stages** sweep a comb of notches through the signal — that is
the phasing. **Six stages** is available for a deeper, more vocal sweep.

**The lamp pair drives the sweep.** Two LFOs, one per channel, with a bias
control that sets where the sweep sits at rest. **Cell Mismatch** widens the
difference between the channels, from Matched to Drift.

**Every part is swappable**, which is the point of the instrument:

- **Capacitor** sets the corner frequency — Stock 220n, Dark 100n, Mid 47n, Bright 22n
- **Lamp** sets how closely the two channels track — Matched, Stock, Wide, Drift
- **Drive Res** sets how hard the lamp is pushed — Clean 100k, Stock 47k, Hot 22k, Slam 10k
- **Diodes** adds clipping — None, Silicon, Germanium, LED

The combinations are where the character comes from. A slow, matched, clean
sweep is a gentle chorus; a fast, drifting one with germanium clipping is
something else entirely.

**Mode** switches between Vibrato and Chorus. **Stereo Spread** offsets the two
channels. **Speed** runs from 0.02 Hz to 12 Hz.

## The page

Eight knobs, and the rest on the second position:

| Knob | What it does |
|---|---|
| Speed | lamp sweep rate, 0.02–12 Hz |
| Intensity | sweep depth |
| Mix | dry/wet balance |
| Output | level |
| Lamp LFO | second LFO rate |
| Lamp Bias | where the sweep sits at rest |
| Capacitor | all-pass corner frequency |
| Lamp | how closely the channels track |

Also available: Mode (Vibrato / Chorus), Drive Res, Diodes, Stages (4 or 6),
LFO Shape (Sine / Triangle / Soft Square), Stereo Spread, Cell Mismatch.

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
bash scripts/install.sh
```

`build.sh` stages into `dist/moonivibe/` and tars from `dist/`, so the
tarball's top level is `moonivibe/`.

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
scripts/build.sh             cross-compile and package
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
