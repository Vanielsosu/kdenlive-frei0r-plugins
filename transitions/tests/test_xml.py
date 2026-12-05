#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Validate Kdenlive XML transition wrappers against tests/params.json (SPEC 8.4)."""
import glob
import json
import os
import sys
import xml.etree.ElementTree as ET

TOL = 1e-6
ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))


def fail(errors, msg):
    errors.append(msg)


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
    if len(files) != 10:
        fail(errors, "expected exactly 10 XML files, found %d" % len(files))

    seen_tags = set()
    for path in files:
        base = os.path.basename(path)
        if not base.startswith("frei0r_") or not base.endswith(".xml"):
            fail(errors, "%s: filename does not match frei0r_<tag>.xml" % base)
            continue
        tag = base[len("frei0r_"):-len(".xml")]
        seen_tags.add(tag)
        expected_service = "frei0r." + tag

        try:
            tree = ET.parse(path)
        except ET.ParseError as e:
            fail(errors, "%s: XML parse error: %s" % (base, e))
            continue
        root = tree.getroot()

        if root.tag != "transition":
            fail(errors, "%s: root tag is %r, expected 'transition'" % (base, root.tag))
            continue
        if root.get("tag") != expected_service:
            fail(errors, "%s: tag=%r, expected %r" % (base, root.get("tag"), expected_service))
        if root.get("id") != expected_service:
            fail(errors, "%s: id=%r, expected %r" % (base, root.get("id"), expected_service))
        if root.get("type") != "videotransition":
            fail(errors, "%s: type=%r, expected 'videotransition'" % (base, root.get("type")))

        for child in ("name", "description", "author"):
            el = root.find(child)
            if el is None or not (el.text or "").strip():
                fail(errors, "%s: missing or empty <%s>" % (base, child))

        plist = root.findall("parameter")
        if not plist:
            fail(errors, "%s: no <parameter> elements" % base)
            continue

        # First parameter: animated position.
        p0 = plist[0]
        if p0.get("type") != "animated":
            fail(errors, "%s: first parameter type=%r, expected 'animated'" % (base, p0.get("type")))
        if p0.get("name") != "position":
            fail(errors, "%s: first parameter name=%r, expected 'position'" % (base, p0.get("name")))
        if p0.get("default") != "0=0;%out=1":
            fail(errors, "%s: first parameter default=%r, expected '0=0;%%out=1'" % (base, p0.get("default")))
        if p0.get("min") != "0":
            fail(errors, "%s: first parameter min=%r, expected '0'" % (base, p0.get("min")))
        if p0.get("max") != "1000":
            fail(errors, "%s: first parameter max=%r, expected '1000'" % (base, p0.get("max")))
        if p0.get("factor") != "1000":
            fail(errors, "%s: first parameter factor=%r, expected '1000'" % (base, p0.get("factor")))

        rest = plist[1:]
        if tag not in params:
            fail(errors, "%s: tag %r missing from tests/params.json" % (base, tag))
            continue
        entry = params[tag]
        if entry.get("service") != expected_service:
            fail(errors, "%s: params.json service=%r, expected %r" % (base, entry.get("service"), expected_service))
        expected_params = entry.get("params", [])
        if len(rest) != len(expected_params):
            fail(errors, "%s: %d double parameters in XML, params.json lists %d"
                 % (base, len(rest), len(expected_params)))

        for i, (p, spec) in enumerate(zip(rest, expected_params)):
            idx = i + 1
            if p.get("type") != "double":
                fail(errors, "%s: param %d type=%r, expected 'double'" % (base, idx, p.get("type")))
            if p.get("name") != str(idx):
                fail(errors, "%s: param %d name=%r, expected %r" % (base, idx, p.get("name"), str(idx)))
            if p.get("min") != "0":
                fail(errors, "%s: param %d min=%r, expected '0'" % (base, idx, p.get("min")))
            if p.get("max") != "1":
                fail(errors, "%s: param %d max=%r, expected '1'" % (base, idx, p.get("max")))
            if p.get("factor") != "1":
                fail(errors, "%s: param %d factor=%r, expected '1'" % (base, idx, p.get("factor")))
            if spec.get("index") != idx:
                fail(errors, "%s: params.json index=%r for %r, expected %d"
                     % (base, spec.get("index"), spec.get("name"), idx))
            name_el = p.find("name")
            xml_label = (name_el.text or "").strip() if name_el is not None else ""
            if xml_label != spec.get("label"):
                fail(errors, "%s: param %d label=%r, params.json label=%r"
                     % (base, idx, xml_label, spec.get("label")))
            try:
                xml_default = float(p.get("default"))
            except (TypeError, ValueError):
                fail(errors, "%s: param %d default=%r is not a number" % (base, idx, p.get("default")))
                continue
            if abs(xml_default - float(spec.get("default"))) > TOL:
                fail(errors, "%s: param %d default=%r, params.json default=%r"
                     % (base, idx, xml_default, spec.get("default")))

    missing = set(params) - seen_tags
    for tag in sorted(missing):
        fail(errors, "params.json tag %r has no matching XML file" % tag)

    if errors:
        for e in errors:
            print("FAIL: %s" % e)
        return 1
    print("OK: 10 XML wrappers validated")
    return 0


if __name__ == "__main__":
    sys.exit(main())
