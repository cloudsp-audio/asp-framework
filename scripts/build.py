"""Configure and build this repository in Release mode with CMake.

    python scripts/build.py            # build into build/
    python scripts/build.py --tests    # also build the tests

Extra arguments after "--" go to the CMake configure step, for example:
    python scripts/build.py -- -DJUCE_DIR=/path/to/JUCE
"""

import argparse
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
BUILD_DIR = ROOT / "build"


def run(command):
    print("+", " ".join(command), flush=True)
    if subprocess.run(command).returncode != 0:
        sys.exit("BUILD FAILED")


def main():
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("--tests", action="store_true", help="also build the tests")
    parser.add_argument("cmake_arguments", nargs="*", help="passed to the configure step")
    arguments = parser.parse_args()

    configure = ["cmake", "-S", str(ROOT), "-B", str(BUILD_DIR), "-DCMAKE_BUILD_TYPE=Release"]
    configure.append(f"-DASP_BUILD_TESTS={'ON' if arguments.tests else 'OFF'}")
    run(configure + arguments.cmake_arguments)
    run(["cmake", "--build", str(BUILD_DIR), "--config", "Release", "--parallel", "4"])

    plugins = [p for p in BUILD_DIR.rglob("*") if p.suffix in (".vst3", ".clap", ".component")
               and "_artefacts" in str(p) and not any(q.suffix == ".vst3" for q in p.parents)]
    for plugin in sorted(plugins):
        print(f"BUILT {plugin}")
    print("BUILD OK")


if __name__ == "__main__":
    main()
