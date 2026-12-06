# PlatformIO pre-build hook: regenerate the font header and logo pack from the
# shared assets in the repo root, then the web page and icon headers, so they
# never drift from their sources.
import os
import subprocess

Import("env")  # noqa: F821  (provided by PlatformIO)

tools = os.path.join(env.subst("$PROJECT_DIR"), "tools")  # noqa: F821
for script in ("convert_assets.py", "build_web.py"):
    subprocess.check_call([env.subst("$PYTHONEXE"), os.path.join(tools, script)])  # noqa: F821
