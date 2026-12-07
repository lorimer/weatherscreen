#!/usr/bin/env python3
"""Static checks on src/web_page.h, for a machine with no Node.

shoot.py needs Playwright, Playwright needs Node, and Node is not installed here (see
the gotcha in CLAUDE.md), so the page's own JavaScript cannot be executed. This does
what can be done without running it, and it catches the three mistakes this file has
actually produced: a duplicate id that silently breaks tab switching, a selector for an
element that is not there, and an unbalanced brace in the script.

    python3 firmware/test/web/check_page.py        # exits non-zero on any failure
"""
import re
import sys
from collections import Counter
from pathlib import Path

SRC = Path(__file__).resolve().parent.parent.parent / "src" / "web_page.h"
raw = SRC.read_text()
m = re.search(r'R"HTML\((.*)\)HTML"', raw, re.S)
if not m:
    sys.exit("web_page.h: could not find the R\"HTML(...)HTML\" literal")
PAGE = m.group(1)
SCRIPT = re.search(r"<script>(.*)</script>", PAGE, re.S).group(1)

fails = []


def check(name, ok, detail=""):
    print(("PASS " if ok else "FAIL ") + name + (f"  -- {detail}" if detail and not ok else ""))
    if not ok:
        fails.append(name)


# ---- ids -------------------------------------------------------------------------
ids = re.findall(r'id="([^"]+)"', PAGE)
dup = [k for k, v in Counter(ids).items() if v > 1]
# A section id that collides with another element is the specific trap: the tab handler
# does $('#'+tab), and the first match wins.
check("ids are unique", not dup, f"duplicated: {dup}")

sel = set(re.findall(r"\$\('#([A-Za-z0-9_-]+)'\)", SCRIPT))
sel |= set(re.findall(r"\$\$\('#([A-Za-z0-9_-]+)[ ']", SCRIPT))
missing = sorted(s for s in sel if s not in ids)
check("every $('#x') has an element", not missing, f"no element: {missing}")

# ---- tabs ------------------------------------------------------------------------
tabs = re.findall(r'<button data-t="([^"]+)"', PAGE)
sections = re.findall(r'<section id="([^"]+)"', PAGE)
check("every nav tab has a section", all(t in sections for t in tabs),
      f"tabs {tabs} vs sections {sections}")
check("every section has a nav tab", all(s in tabs for s in sections),
      f"sections {sections} vs tabs {tabs}")

# ---- the raw string literal ------------------------------------------------------
check('page contains no )HTML" terminator', ')HTML"' not in PAGE)

# ---- script balance --------------------------------------------------------------
# Not a parser: a string-, comment- and regex-aware bracket counter. It will not find a
# type error, but an unclosed brace or a stray paren is exactly what hand-editing this
# file produces, and that breaks every tab at once.
def balance(js):
    stack, i, n = [], 0, len(js)
    pairs = {")": "(", "]": "[", "}": "{"}
    prev = ""   # last significant character, for telling division from a regex
    while i < n:
        c = js[i]
        two = js[i:i + 2]
        if two == "//":
            i = js.find("\n", i)
            if i < 0:
                break
            continue
        if two == "/*":
            i = js.find("*/", i) + 2
            continue
        if c in "\"'":
            q, i = c, i + 1
            while i < n and js[i] != q:
                i += 2 if js[i] == "\\" else 1
            i += 1
            prev = "'"
            continue
        if c == "`":
            i += 1
            depth = 0
            while i < n:
                if js[i] == "\\":
                    i += 2
                    continue
                if js[i : i + 2] == "${":
                    depth += 1
                    i += 2
                    continue
                if depth and js[i] == "}":
                    depth -= 1
                    i += 1
                    continue
                if js[i] == "`" and not depth:
                    break
                i += 1
            i += 1
            prev = "`"
            continue
        if c == "/" and prev in "(,=:[!&|?{};+*%~^<>" + "\n":
            i += 1                                   # regex literal
            while i < n and js[i] != "/":
                if js[i] == "\\":
                    i += 1
                elif js[i] == "[":                    # a / inside a class is literal
                    while i < n and js[i] != "]":
                        i += 2 if js[i] == "\\" else 1
                i += 1
            i += 1
            while i < n and js[i] in "gimsuy":
                i += 1
            prev = "/"
            continue
        if c in "([{":
            stack.append((c, i))
        elif c in ")]}":
            if not stack or stack[-1][0] != pairs[c]:
                return f"unexpected {c!r} at offset {i}"
            stack.pop()
        if not c.isspace():
            prev = c
        i += 1
    if stack:
        c, at = stack[-1]
        line = js.count("\n", 0, at) + 1
        return f"unclosed {c!r} opened on script line {line}"
    return None


err = balance(SCRIPT)
check("script brackets balance", err is None, err or "")

# ---- things the page needs from the API ------------------------------------------
# Keep the page and web.cpp from drifting apart: every status field the page reads has
# to be emitted, and every /api/ path it fetches has to be routed.
web = (SRC.parent / "web.cpp").read_text()
paths = sorted(set(re.findall(r"j\('(/api/[a-z]+)", SCRIPT)) |
               set(re.findall(r"fetch\('(/api/[a-z]+)", SCRIPT)))
unrouted = [p for p in paths if f'server.on("{p}"' not in web]
check("every /api path the page fetches is routed", not unrouted, f"not routed: {unrouted}")

# Images and other non-API endpoints the page points at, which is how the Screen view's
# /screen.bmp is kept from being a dead <img>.
assets = sorted(set(re.findall(r"['\"](/[a-z0-9_]+\.(?:bmp|png|jpg|ico))", PAGE)))
unrouted = [a for a in assets if f'server.on("{a}"' not in web]
check("every image endpoint is routed", not unrouted, f"not routed: {unrouted}")

exports = sorted(set(re.findall(r'href="(/export/[a-z.]+)"', PAGE)))
unexported = [p for p in exports if f'"{p}"' not in web]
check("every /export link is routed", not unexported, f"not routed: {unexported}")

print()
print("FAILED: " + ", ".join(fails) if fails else "all checks passed")
sys.exit(1 if fails else 0)
