#!/usr/bin/env python3
"""Builds tools/demos.cpp with the SDK's zig and renders the five demo WAVs into build/demos/."""
import os
import subprocess
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from run_tests import PROJ, compiler  # noqa: E402

exe = os.path.join(PROJ, "build", "demos.exe" if os.name == "nt" else "demos")
out = os.path.join(PROJ, "build", "demos")
os.makedirs(out, exist_ok=True)
subprocess.check_call(compiler() + ["-std=c++17", "-O2", "-I" + os.path.join(PROJ, "src"), os.path.join(PROJ, "tools", "demos.cpp"), "-o", exe])
sys.exit(subprocess.call([exe, out]))
