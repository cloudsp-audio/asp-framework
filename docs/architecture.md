# Architecture

The ASP plugins are split into two kinds of repository:

- **asp-framework** (this one): everything every plugin shares.
- **One repository per plugin** (for example `asp-pullteq-pa1`): the sound model of one device,
  its plugin wrapper, its front panel and its presets. It includes this repository as a git
  submodule in `framework/`.

## Layers

```
plugin repository                      asp-framework
-----------------                      -------------
core/devices/<id>/      sound model    core/components/       circuit parts, real-time helpers
plugins/devices/<id>/   plugin wrapper plugins/common/dsp/    trims, mix, latency pad, oversampling
  ui/                   front panel    plugins/common/shell/  presets, settings, A/B, parameter text
  presets/              presets        plugins/common/ui/     top bar, menus, preset browser, about
```

- `core/` is plain C++20 with no JUCE. Every sound model implements `DeviceProcessor`
  (`core/components/DeviceProcessor.h`), so it can be tested and run without a plugin host.
- `plugins/common/dsp/` wraps any `DeviceProcessor` with the extras. It is also plain C++20.
  `OversampledDevice` runs the model at 1x, 2x or 4x, using HIIR halfband filters (zero latency)
  or linear-phase FIR filters.
- `plugins/common/shell/` and `plugins/common/ui/` use JUCE. They hold what the plugin wrapper and
  the front panel need besides the model.

## Build

The top-level `CMakeLists.txt` adds `core`, `plugins/common/dsp`, and (with JUCE) the shared UI
library and the tests. `cmake/AspDependencies.cmake` pins the third-party code: JUCE (or your own
checkout through `JUCE_DIR`), clap-juce-extensions and Catch2.

A plugin repository sets `ANALOG_FRAMEWORK_DIR` to its `framework/` folder, adds the framework's
`core`, adds its own `core/devices/<id>/` sources to the same core library, then adds its plugin
folder.

## Real-time rules

Nothing on the audio thread allocates memory, takes a lock, or touches files or the network.
Settings that change the sound are smoothed so switching never clicks.
