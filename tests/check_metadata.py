#!/usr/bin/env python3
"""Fails when module.json or the browser panel drifts from the plugin.

usage: check_metadata.py <program that prints the metadata> <module.json>
                         [remote-ui-schema.json]
"""
import json
import subprocess
import sys

params = json.loads(subprocess.check_output([sys.argv[1]]))
hierarchy = json.loads(subprocess.check_output([sys.argv[1], "hierarchy"]))
with open(sys.argv[2]) as f:
    manifest = json.load(f)["capabilities"]

problems = []
if manifest.get("chain_params") != params:
    problems.append("module.json chain_params differs from the plugin's")
if manifest.get("ui_hierarchy") != hierarchy:
    problems.append("module.json ui_hierarchy differs from the plugin's")

engine = {p["key"]: p for p in params}
for level in hierarchy["levels"].values():
    for item in level.get("knobs", []):
        if item not in engine:
            problems.append(f"ui_hierarchy knob {item} is not a parameter")

if len(sys.argv) > 3:
    with open(sys.argv[3]) as f:
        schema = json.load(f)
    panel = {p["key"]: p for p in schema["params"]}
    placed = [k for page in schema["pages"] for sub in page["sub"]
              for k in sub["cells"] if k]
    for key in sorted(set(engine) - set(panel)):
        problems.append(f"{key}: the plugin has it, the panel does not")
    for key in sorted(set(panel) - set(engine)):
        problems.append(f"{key}: the panel has it, the plugin does not")
    for key in sorted(set(engine) - set(placed)):
        problems.append(f"{key}: on no page of the panel")
    for key in sorted(set(placed) - set(panel)):
        problems.append(f"{key}: on a page but not in the parameter list")
    for key in sorted(set(engine) & set(panel)):
        for field in ("type", "min", "max", "default", "options"):
            if engine[key].get(field) != panel[key].get(field):
                problems.append(f"{key}: {field} is {engine[key].get(field)!r} in "
                                f"the plugin but {panel[key].get(field)!r} in the panel")

for line in problems:
    print("metadata:", line)
print(f"metadata: {len(params)} parameters, {len(problems)} problems")
sys.exit(1 if problems else 0)
