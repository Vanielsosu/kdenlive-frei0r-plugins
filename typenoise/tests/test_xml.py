#!/usr/bin/env python3
"""Validate the Kdenlive generator XML wrapper xml/typenoise.xml (stdlib only)."""
import os
import sys
import xml.dom.minidom

XML_PATH = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "xml", "typenoise.xml")


def fail(msg):
    print("FAIL: %s" % msg)
    sys.exit(1)


def main():
    path = os.path.normpath(XML_PATH)
    if not os.path.isfile(path):
        fail("missing file: %s" % path)

    try:
        dom = xml.dom.minidom.parse(path)
    except Exception as exc:
        fail("cannot parse %s: %s" % (path, exc))

    root = dom.documentElement
    if root.tagName != "generator":
        fail("root element is <%s>, expected <generator>" % root.tagName)

    for attr, expected in (
        ("tag", "typenoise"),
        ("id", "typenoise"),
        ("type", "audio;video"),
        ("updateonduration", "1"),
    ):
        got = root.getAttribute(attr)
        if got != expected:
            fail("generator attribute %s=%r, expected %r" % (attr, got, expected))

    for child_tag in ("name", "description", "author"):
        nodes = [c for c in root.childNodes if getattr(c, "tagName", None) == child_tag]
        if not nodes:
            fail("missing <%s> child" % child_tag)
        text = "".join(n.firstChild.data if n.firstChild else "" for n in nodes).strip()
        if not text:
            fail("<%s> is empty" % child_tag)

    params = [c for c in root.childNodes if getattr(c, "tagName", None) == "parameter"]
    if len(params) != 6:
        fail("expected 6 <parameter> children, found %d" % len(params))

    names = [p.getAttribute("name") for p in params]
    if names != ["0", "1", "2", "3", "4", "5"]:
        fail("parameter name attributes are %r, expected ['0'..'5'] in order" % names)

    by_name = {p.getAttribute("name"): p for p in params}

    style = by_name["1"]
    if style.getAttribute("type") != "list":
        fail("param 1 type=%r, expected 'list'" % style.getAttribute("type"))
    paramlist = style.getAttribute("paramlist").split(";")
    if paramlist != ["clean", "typewriter", "terminal", "handwriting", "comic"]:
        fail("param 1 paramlist=%r" % paramlist)

    volume = by_name["2"]
    if volume.getAttribute("type") != "constant":
        fail("param 2 type=%r, expected 'constant'" % volume.getAttribute("type"))
    try:
        vol = float(volume.getAttribute("default"))
    except ValueError:
        fail("param 2 default is not a float: %r" % volume.getAttribute("default"))
    if abs(vol - 0.8) > 1e-6:
        fail("param 2 default=%r, expected 0.8" % vol)

    if by_name["0"].getAttribute("type") != "keywords":
        fail("param 0 type=%r, expected 'keywords'" % by_name["0"].getAttribute("type"))
    if by_name["3"].getAttribute("type") != "keywords":
        fail("param 3 type=%r, expected 'keywords'" % by_name["3"].getAttribute("type"))

    print("OK: 1 generator XML wrapper validated")
    print("validated: %s" % path)
    sys.exit(0)


if __name__ == "__main__":
    main()
