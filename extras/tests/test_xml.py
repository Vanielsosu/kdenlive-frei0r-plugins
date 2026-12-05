#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Validate the 2 Kdenlive XML wrappers against tests/params.json (stdlib only)."""
import glob
import json
import os
import sys
import xml.etree.ElementTree as ET

TOL = 1e-6
ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))


def strip_ns(tag):
    """Return the local tag name, dropping any {namespace} prefix."""
    if tag.startswith("{"):
        return tag.split("}", 1)[1]
    return tag


def ns_of(root):
    """Namespace URI of root (or '' if none)."""
    t = root.tag
    return t[1:].split("}", 1)[0] if t.startswith("{") else ""


def find_child(el, tag):
    """Find a direct child by local name, namespace-aware."""
    ns = ns_of(el)
    for child in el:
        if strip_ns(child.tag) == tag:
            return child
    return None


def main():
    errors = []
    params_path = os.path.join(ROOT, "tests", "params.json")
    try:
        with open(params_path) as f:
            params = json.load(f)
    except Exception as e:
        print("FAIL: cannot load tests/params.json: %s" % e)
        return 1

    files = sorted(glob.glob(os.path.join(ROOT, "xml", "*.xml")))
    if len(files) != 2:
        errors.append("expected exactly 2 XML files in xml/, found %d" % len(files))

    seen_tags = set()
    for path in files:
        base = os.path.basename(path)
        if not base.startswith("frei0r_") or not base.endswith(".xml"):
            errors.append("%s: filename does not match frei0r_<tag>.xml" % base)
            continue
        tag = base[len("frei0r_"):-len(".xml")]
        seen_tags.add(tag)
        if tag not in params:
            errors.append("%s: tag %r missing from tests/params.json" % (base, tag))
            continue
        entry = params[tag]
        expected_service = entry.get("service")
        kind = entry.get("kind")
        expected_root = "transition" if kind == "transition" else "effect"
        expected_type = "videotransition" if kind == "transition" else "video"

        try:
            tree = ET.parse(path)
        except ET.ParseError as e:
            errors.append("%s: XML parse error: %s" % (base, e))
            continue
        root = tree.getroot()

        if strip_ns(root.tag) != expected_root:
            errors.append("%s: root tag is %r, expected %r" % (base, root.tag, expected_root))
            continue
        if root.get("tag") != expected_service:
            errors.append("%s: tag=%r, expected %r" % (base, root.get("tag"), expected_service))
        if root.get("id") != expected_service:
            errors.append("%s: id=%r, expected %r" % (base, root.get("id"), expected_service))
        if root.get("type") != expected_type:
            errors.append("%s: type=%r, expected %r" % (base, root.get("type"), expected_type))

        for child in ("name", "description", "author"):
            el = find_child(root, child)
            if el is None or not (el.text or "").strip():
                errors.append("%s: missing or empty <%s>" % (base, child))

        plist = [p for p in root if strip_ns(p.tag) == "parameter"]
        expected_params = entry.get("params", [])
        if len(plist) != len(expected_params):
            errors.append("%s: %d <parameter> elements in XML, params.json lists %d"
                          % (base, len(plist), len(expected_params)))

        for i, (p, spec) in enumerate(zip(plist, expected_params)):
            idx = spec.get("index")
            if p.get("name") != str(spec.get("name")):
                errors.append("%s: param %d name=%r, expected %r"
                              % (base, idx, p.get("name"), str(spec.get("name"))))
            if kind == "transition":
                if idx == 0:
                    # First parameter: animated position.
                    if p.get("type") != "animated":
                        errors.append("%s: first parameter type=%r, expected 'animated'" % (base, p.get("type")))
                    if p.get("default") != "0=0;%out=1":
                        errors.append("%s: first parameter default=%r, expected '0=0;%%out=1'" % (base, p.get("default")))
                    if p.get("min") != "0":
                        errors.append("%s: first parameter min=%r, expected '0'" % (base, p.get("min")))
                    if p.get("max") != "1000":
                        errors.append("%s: first parameter max=%r, expected '1000'" % (base, p.get("max")))
                    if p.get("factor") != "1000":
                        errors.append("%s: first parameter factor=%r, expected '1000'" % (base, p.get("factor")))
                else:
                    if p.get("type") != "double":
                        errors.append("%s: param %d type=%r, expected 'double'" % (base, idx, p.get("type")))
                    if p.get("min") != "0":
                        errors.append("%s: param %d min=%r, expected '0'" % (base, idx, p.get("min")))
                    if p.get("max") != "1":
                        errors.append("%s: param %d max=%r, expected '1'" % (base, idx, p.get("max")))
                    if p.get("factor") != "1":
                        errors.append("%s: param %d factor=%r, expected '1'" % (base, idx, p.get("factor")))
            else:
                # lagsim: all parameters animated.
                if p.get("type") != "animated":
                    errors.append("%s: param %d type=%r, expected 'animated'" % (base, idx, p.get("type")))
                if p.get("min") != "0":
                    errors.append("%s: param %d min=%r, expected '0'" % (base, idx, p.get("min")))
                if p.get("max") != "1":
                    errors.append("%s: param %d max=%r, expected '1'" % (base, idx, p.get("max")))
                if p.get("factor") != "1":
                    errors.append("%s: param %d factor=%r, expected '1'" % (base, idx, p.get("factor")))

            name_el = find_child(p, "name")
            xml_label = (name_el.text or "").strip() if name_el is not None else ""
            if xml_label != spec.get("label"):
                errors.append("%s: param %d label=%r, params.json label=%r"
                              % (base, idx, xml_label, spec.get("label")))
            if kind == "transition" and idx == 0:
                continue  # animated position default already checked above
            try:
                xml_default = float(p.get("default"))
            except (TypeError, ValueError):
                errors.append("%s: param %d default=%r is not a number" % (base, idx, p.get("default")))
                continue
            if abs(xml_default - float(spec.get("default"))) > TOL:
                errors.append("%s: param %d default=%r, params.json default=%r"
                              % (base, idx, xml_default, spec.get("default")))

    missing = set(params) - seen_tags
    for tag in sorted(missing):
        errors.append("params.json tag %r has no matching XML file" % tag)

    if errors:
        for e in errors:
            print("FAIL: %s" % e)
        return 1
    print("OK: 2 XML wrappers validated")
    return 0


if __name__ == "__main__":
    sys.exit(main())
