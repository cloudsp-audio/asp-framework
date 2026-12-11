# Third-party notices

This project uses the following code and assets by other people. Each keeps its own licence.

## Included in this repository

| Name | Where | Licence |
|---|---|---|
| HIIR 1.50 by Laurent de Soras (halfband filters) | `third_party/hiir/` | WTFPL version 2, `third_party/hiir/license.txt` |
| Manrope font (Regular, Bold, ExtraBold), The Manrope Project Authors | `third_party/fonts/manrope/` | SIL Open Font License 1.1, `third_party/fonts/manrope/OFL.txt` |

HIIR is copied unchanged from its 1.50 release, except that the coefficient header for 8x
oversampling and the `oversampling.txt` notes are left out, because this repository's
oversampling stops at 4x. Its test programs and project files were never included. The Manrope font is embedded in the plugins' user interface.

## Downloaded when you build

These are fetched by CMake at pinned versions (see `cmake/AspDependencies.cmake`). None is
changed.

| Name | Version | Licence |
|---|---|---|
| [JUCE](https://github.com/juce-framework/JUCE) | 9.0.5 | AGPLv3 or the commercial JUCE licence; this project uses it under the AGPLv3 |
| VST3 SDK by Steinberg (inside JUCE) | as shipped with JUCE 9.0.5 | MIT |
| [clap-juce-extensions](https://github.com/free-audio/clap-juce-extensions) | commit `3837f4a` | MIT |
| [CLAP](https://github.com/free-audio/clap) and [clap-helpers](https://github.com/free-audio/clap-helpers) (inside clap-juce-extensions) | as pinned by clap-juce-extensions | MIT |
| [Catch2](https://github.com/catchorg/Catch2) (tests only) | v3.8.1 | Boost Software License 1.0 |

The full licence texts of JUCE, the VST3 SDK, CLAP, clap-juce-extensions, Manrope and HIIR are
embedded in every plugin and shown under **Licences & Credits** in its about box.

VST is a registered trademark of Steinberg Media Technologies GmbH.
