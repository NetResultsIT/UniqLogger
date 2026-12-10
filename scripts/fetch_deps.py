#!/usr/bin/env python3
# Fetch the dependencies listed in lib/deps.json into lib/src/ext with git, for a build without the company scripts
"""Usage: python3 scripts/fetch_deps.py (from the repository root)

Clones each dependency of lib/deps.json at its tag or branch (depth 1) into lib/<rel_dest_dir>, the folder the build
uses when there is no lib/depspath.pri. A folder that already exists is left as it is. Exit codes: 0 ok, 1 a clone
failed, 2 not run from the repository root.
"""
import json
import os
import subprocess
import sys


def main():
    if not os.path.isfile("lib/deps.json"):
        print("run it from the repository root")
        return 2
    with open("lib/deps.json", encoding="utf-8") as f:
        deps = json.load(f)["deps"]
    for dep in deps:
        dest = os.path.join("lib", dep["rel_dest_dir"])
        if os.path.exists(dest):
            print(f"{dep['name']}: {dest} exists, left as it is")
            continue
        print(f"{dep['name']}: {dep['url']} at {dep['branch_or_tag']} into {dest}")
        rc = subprocess.run(["git", "-c", "advice.detachedHead=false", "clone", "--quiet", "--depth", "1", "--branch", dep["branch_or_tag"],
                             dep["url"], dest]).returncode
        if rc != 0:
            print(f"{dep['name']}: git clone failed ({rc})")
            return 1
    return 0


if __name__ == "__main__":
    sys.exit(main())
