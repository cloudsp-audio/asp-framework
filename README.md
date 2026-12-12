# ASP Framework

**ASP** stands for **Analog Simulation Project**: a series of free plugins by ClouDSP that model
classic analog studio equipment from the circuit up.

This repository is the shared code behind those plugins: circuit parts for the sound models, the DSP
extras every plugin has (input and output trims, dry/wet mix, latency compensation, oversampling
up to 4x), and the plugin shell and user interface they share (presets, settings, A/B compare,
top bar, about box).

![The shared top bar with the preset browser open](plugins/docs/images/top-bar.png)

*The top bar and preset browser every ASP plugin gets from this framework, shown here on ASP
Pullteq P-A1.*

This repository is not a plugin on its own. Each ASP plugin lives in its own repository and
includes this one as a git submodule in its `framework/` folder. The first one is
[asp-pullteq-pa1](https://github.com/cloudsp-audio/asp-pullteq-pa1).

Version: 1.0.0

## What is inside

| Folder | What it holds |
|---|---|
| `core/components/` | Circuit parts and real-time helpers for the sound models. Plain C++20, no JUCE. |
| `plugins/common/dsp/` | Trims, dry/wet mix, latency pad and oversampling (1x, 2x, 4x). No JUCE. |
| `plugins/common/shell/` | Presets, user settings, A/B compare and parameter text (JUCE). |
| `plugins/common/ui/` | Top bar, menus, preset browser and about box (JUCE). |
| `tests/` | Tests for the parts above (Catch2). |
| `third_party/` | HIIR halfband filters and the Manrope font. |
| `cmake/` | Where JUCE, clap-juce-extensions and Catch2 come from (pinned versions). |

See [docs/architecture.md](docs/architecture.md) for how the parts fit together.

## Supported platforms

Windows 10 and 11 (x64), macOS 12 or newer (Apple silicon and Intel), Linux (x64). The plugins
built on top of it ship as VST3 and CLAP.

## Build

You need:

- CMake 3.25 or newer and Git.
- A C++20 compiler: Visual Studio 2022 or newer (Windows), Xcode 14 or newer (macOS), GCC 11+ or
  Clang 14+ (Linux).
- Python 3 (optional, for `scripts/build.py`).

JUCE is downloaded automatically (version 9.0.5). If you already have JUCE, set the `JUCE_DIR`
environment variable to its folder to skip the download.

### Windows

Open "Developer PowerShell for VS" (or any terminal where `cmake` and `git` work), then:

```
git clone https://github.com/cloudsp-audio/asp-framework.git
cd asp-framework
cmake -B build
cmake --build build --config Release --parallel 4
```

### macOS

```
git clone https://github.com/cloudsp-audio/asp-framework.git
cd asp-framework
cmake -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --config Release --parallel 4
```

### Linux

Install the packages JUCE needs first (Ubuntu/Debian):

```
sudo apt-get update
sudo apt-get install -y build-essential cmake git libasound2-dev libjack-jackd2-dev \
  libcurl4-openssl-dev libfreetype-dev libfontconfig1-dev libx11-dev libxcomposite-dev \
  libxcursor-dev libxext-dev libxi-dev libxinerama-dev libxrandr-dev libxrender-dev \
  libglu1-mesa-dev mesa-common-dev
```

Then:

```
git clone https://github.com/cloudsp-audio/asp-framework.git
cd asp-framework
cmake -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --config Release --parallel 4
```

### Options

| Option | Default | Meaning |
|---|---|---|
| `ASP_BUILD_UI` | `ON` | Build the shared user interface library (needs JUCE). |
| `ASP_BUILD_TESTS` | `ON` | Build the tests (downloads Catch2). Run them with `ctest --test-dir build -C Release`. |
| `JUCE_DIR` | empty | Path to a JUCE checkout. Empty means "download JUCE 9.0.5". |

Example: `cmake -B build -DASP_BUILD_TESTS=OFF`.

Or use the script, which runs the same commands: `python scripts/build.py --tests`.

## Contributing

Issues and pull requests are welcome. Please read [CONTRIBUTING.md](CONTRIBUTING.md) first.
`main` holds the released versions; `develop` holds the next one.

## Licence

GNU Affero General Public License version 3 (AGPL-3.0), see [LICENSE](LICENSE). Third-party code
and its licences are listed in [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md).
