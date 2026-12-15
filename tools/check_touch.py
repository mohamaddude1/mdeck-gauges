#!/usr/bin/env python3
"""Regression guard: Gauges bridge policy in release/package.args.

Bridge unified at 1.20. Touch is OPTIONAL (--bridge-optional), not
required: a manager/unit without touch must still launch the app,
driven by the controller fallback (wheel/tilt/push/BACK/OPTION/MENU).
Controller therefore stays REQUIRED in --bridge-uses. Status and
live-settings are optional; the
declared --setting rows mirror the OPTIONS menu within the manager
limits (<=12 settings, <=6 choices each, manifest <=2048 bytes --
manager tools/package.py + docs/app-bridge.md).
"""
import pathlib, re, sys
root = pathlib.Path(__file__).resolve().parent.parent
lines = (root / "release/package.args").read_text().splitlines()
args = {}
i = 0
while i < len(lines):
    if lines[i].startswith("--") and i + 1 < len(lines):
        args.setdefault(lines[i], []).append(lines[i + 1]); i += 2
    else:
        i += 1
uses = args["--bridge-uses"][0].split(",")
optional = args.get("--bridge-optional", [""])[0].split(",")
bridge = tuple(int(x) for x in args["--bridge"][0].split("."))
assert bridge == (1, 20), f"bridge must be unified at 1.20, got {bridge}"
assert "show" in uses and "controller" in uses, \
    "show+controller required (controller is the no-touch fallback)"
assert "touch" in optional and "touch" not in uses, \
    "touch must be optional, not required"
for cap in ("status", "live-settings", "diag", "car-data"):
    assert cap in optional and cap not in uses, f"{cap} must be optional"
assert args["--bridge-diag"][0] == "12:read,13:read,18:read,40:read", \
    "diag policy must be twin DME + EGS + BDC voltage read-only"
# Declared settings: manager package.py validation rules.
settings = args.get("--setting", [])
assert 1 <= len(settings) <= 12, f"at most 12 settings, got {len(settings)}"
key_re = re.compile(r"[a-z][a-z0-9_]{0,15}\Z")
label_re = re.compile(r"[ -{}~]{1,24}\Z")
choice_re = re.compile(r"[a-z0-9_-]{1,12}\Z")
keys = set()
for setting in settings:
    parts = setting.split("|")
    choices = parts[3].split(",") if len(parts) == 4 else []
    assert len(parts) == 4 and key_re.fullmatch(parts[0]) \
        and parts[0] not in keys and label_re.fullmatch(parts[1]) \
        and parts[1] == parts[1].strip() \
        and 1 <= len(choices) <= 6 and len(set(choices)) == len(choices) \
        and all(choice_re.fullmatch(c) for c in choices) \
        and parts[2] in choices, f"invalid setting: {setting}"
    keys.add(parts[0])
assert keys == {"units", "dme_mode", "delta_alert", "warnings", "peaks"}, \
    f"settings must mirror OPTIONS rows, got {sorted(keys)}"
# If a sibling manager checkout exists, validate with its bridge rules.
mgr = root.parent / "manager/tools"
bridge_text = ""
if (mgr / "bridge.py").exists():
    sys.path.insert(0, str(mgr)); import bridge as b
    bridge_text = b.requirement(args["--bridge"][0], args["--bridge-uses"][0],
                  args.get("--bridge-optional", [""])[0],
                  cds=args.get("--bridge-cds", [""])[0],
                  diag=args.get("--bridge-diag", [""])[0])
# Manifest budget (package.py: <=2048 bytes incl. settings). Estimate
# with the coordinator's next sequence and worst-case token/digests;
# stored_* lines are for the compressed (NBTMGR2) form.
manifest = (
    f"app={args['--app'][0]}\npackage={'0'*32}\nversion=0.8.5\n"
    f"sequence=99999\nplatform=qnx6.5-armv7le\n"
    f"compat={args['--compat'][0]}\nsize=9999999\nsha256={'0'*64}\n"
    f"stored_size=9999999\nstored_sha256={'0'*64}\n"
    + bridge_text
    + "".join(f"setting={s}\n" for s in settings)
    + "".join(f"property={p}\n" for p in args.get("--property", []))
    + "".join(f"text={t}\n" for t in args.get("--text", [])))
assert len(manifest.encode()) <= 2048, \
    f"manifest estimate {len(manifest.encode())} > 2048 bytes"
print(f"{root.name}: bridge 1.20 OK (uses={args['--bridge-uses'][0]}, "
      f"optional={args.get('--bridge-optional',[''])[0]}, "
      f"{len(settings)} settings, manifest est. "
      f"{len(manifest.encode())}/2048 bytes)")
