# Contributing to asp-framework

Thank you for helping. Bug reports, ideas and pull requests are all welcome.

## Issues

Open an issue for any bug or idea. For a bug, please say:

- your operating system and its version,
- your DAW (host) and its version,
- the plugin format (VST3 or CLAP) and the plugin version,
- what you did, what you expected, and what happened instead.

## Branches

- `main` is the stable branch. Every release is a tag on `main`.
- `develop` is where the next version is built.

Send pull requests to `develop`, never to `main`.

## Pull requests

1. Fork the repository and create a branch from `develop`.
2. Keep each pull request small and about one thing.
3. Format C++ code with `clang-format` (the `.clang-format` files in the tree set the style):

   ```
   clang-format -i path/to/File.cpp path/to/File.h
   ```

4. Make sure the project still builds (see the README).
5. Describe what you changed and why.

## How changes are merged

This repository is generated from a private source repository. When a pull request is accepted, a
maintainer applies the change to that source and publishes it again, so your commit may land in a
slightly different form. You are credited in the pull request and in `CHANGELOG.md`.

## Licence

By contributing you agree that your work is released under the GNU Affero General Public License
version 3 (see `LICENSE`).
