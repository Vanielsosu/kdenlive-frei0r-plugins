#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Validate Kdenlive XML wrappers against tests/params.json (SPEC §5)."""
import json
import sys
import xml.etree.ElementTree as ET
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
NS = "{https://www.kdenlive.org}"


def fail(msg):
    print(f"FAIL: {msg}")
    sys.exit(1)


def attrs(el):
    """Lowercased attribute map (case-insensitive where reasonable)."""
    return {k.lower(): v for k, v in el.attrib.items()}


def local(tag):
    return tag.split("}", 1)[-1] if "}" in tag else tag


def child(el, name):
    for c in el:
        if local(c.tag) == name:
            return c
    return None


def children(el, name):
    return [c for c in el if local(c.tag) == name]


def text_of(el, name):
    c = child(el, name)
    if c is None or not (c.text or "").strip():
        fail(f"missing or empty <{name}>")
    return c.text.strip()


def check_common(el, label):
    for field in ("name", "description", "author"):
        text_of(el, field)


def check_params(params_els, expected, label):
    if len(params_els) != len(expected):
        fail(f"{label}: expected {len(expected)} parameters, got {len(params_els)}")
    for el, spec in zip(params_els, expected):
        a = attrs(el)
        name = a.get("name")
        ptype = a.get("type")
        default = a.get("default")
        if name != str(spec["index"]) or name != spec["name"]:
            fail(f"{label}: parameter name {name!r} != expected {spec['name']!r}")
        if ptype != spec["type"]:
            fail(f"{label}: param {name} type {ptype!r} != {spec['type']!r}")
        exp_default = spec["default"]
        if isinstance(exp_default, (int, float)) and not isinstance(exp_default, bool):
            try:
                got = float(default)
            except (TypeError, ValueError):
                fail(f"{label}: param {name} default {default!r} is not numeric")
            if abs(got - float(exp_default)) > 1e-6:
                fail(f"{label}: param {name} default {got} != {exp_default}")
        else:
            exp = str(exp_default)
            got = (default or "")
            if ptype == "color":
                # normalize hex case for comparison
                if got.lower() != exp.lower():
                    fail(f"{label}: param {name} color default {got!r} != {exp!r}")
            elif got != exp:
                fail(f"{label}: param {name} default {got!r} != {exp!r}")


def validate_emptysrc(manifest):
    spec = manifest["emptysrc"]
    tree = ET.parse(ROOT / spec["xml"])
    root = tree.getroot()
    if local(root.tag) != "generator":
        fail(f"emptysrc: root tag {root.tag!r} != 'generator'")
    a = attrs(root)
    if a.get("tag") != spec["tag"] or a.get("id") != spec["tag"]:
        fail(f"emptysrc: tag/id {a.get('tag')!r}/{a.get('id')!r} != {spec['tag']!r}")
    if "updateonduration" not in a:
        fail("emptysrc: missing updateonduration attribute")
    check_common(root, "emptysrc")
    params = children(root, "parameter")
    check_params(params, spec["params"], "emptysrc")


def validate_typetext(manifest):
    spec = manifest["typetext"]
    tree = ET.parse(ROOT / spec["xml"])
    root = tree.getroot()
    if local(root.tag) != "group" or not root.tag.startswith(NS):
        fail(f"typetext: root {root.tag!r} is not a namespaced group")
    effects = children(root, "effect")
    if len(effects) != 1:
        fail(f"typetext: expected exactly one effect child, got {len(effects)}")
    eff = effects[0]
    a = attrs(eff)
    if a.get("tag") != spec["tag"] or a.get("id") != spec["tag"]:
        fail(f"typetext: tag/id {a.get('tag')!r}/{a.get('id')!r} != {spec['tag']!r}")
    if a.get("type") != "video":
        fail(f"typetext: effect type {a.get('type')!r} != 'video'")
    check_common(eff, "typetext")

    params = children(eff, "parameter")
    check_params(params, spec["params"], "typetext")

    by_name = {attrs(p).get("name"): p for p in params}

    # animated progress parameter
    p0 = by_name.get("0")
    if p0 is None:
        fail("typetext: missing param 0")
    a0 = attrs(p0)
    if a0.get("type") != "animated":
        fail(f"typetext: param 0 type {a0.get('type')!r} != 'animated'")
    if a0.get("min") != "0" or a0.get("max") != "1000" or a0.get("factor") != "1000":
        fail(f"typetext: param 0 min/max/factor {a0.get('min')}/{a0.get('max')}/{a0.get('factor')} != 0/1000/1000")
    d0 = a0.get("default") or ""
    if "0=0" not in d0 or "%out=1" not in d0:
        fail(f"typetext: param 0 default {d0!r} must contain '0=0' and '%out=1'")

    # list params: paramlist values must match their default
    for name, p in by_name.items():
        ap = attrs(p)
        if ap.get("type") == "list":
            pl = ap.get("paramlist")
            if not pl:
                fail(f"typetext: list param {name} missing paramlist")
            values = pl.split(";")
            default = ap.get("default") or ""
            if default not in values:
                fail(f"typetext: list param {name} default {default!r} not in paramlist {pl!r}")

    # fontfamily and keywords params present
    if "10" not in by_name or attrs(by_name["10"]).get("type") != "fontfamily":
        fail("typetext: missing fontfamily param 10")
    if "11" not in by_name or attrs(by_name["11"]).get("type") != "keywords":
        fail("typetext: missing keywords param 11")


def main():
    manifest_path = ROOT / "tests" / "params.json"
    try:
        manifest = json.loads(manifest_path.read_text())
    except Exception as e:
        fail(f"cannot load tests/params.json: {e}")
    validate_emptysrc(manifest)
    validate_typetext(manifest)
    print("OK: 2 XML wrappers validated")


if __name__ == "__main__":
    main()
