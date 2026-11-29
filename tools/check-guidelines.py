#!/usr/bin/env python3
"""Checks the deck pages (data/web/) against Fiji-chan's style guide (the bot repo's DESIGN.md and
docs/style-guide/components.json). The same CSS rules as the bot's tools/guidelines.py:

- [colour] colours come from tokens: no #hex, rgb(), hsl() in a component's properties.
- [radius] corners come from --r-* (or 0, 50%, inherit).
- [type]   font sizes come from --fs-* (or em/% relative to them).
- [font]   font families come from --font-*.
- [caps]   no capitals or letter-spacing on UI text.
- [dialog] no browser confirm() or alert(): the guide's dialog asks instead.
- [tokens] the token block in style.css is the bot's app/web/static/tokens.css, value for value (checked when the
           twitchbot repo is checked out next to this one).

A ratchet: tools/guidelines-baseline.json lists the breaks that existed when the checks arrived. A new break fails,
and so does a baseline line that no longer happens (remove it when you fix it).

    python3 tools/check-guidelines.py                    # check (exit 1 on a new or a fixed break)
    python3 tools/check-guidelines.py --update-baseline  # rewrite the baseline (only when the rules change)"""
from __future__ import annotations

import json
import re
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
WEB = ROOT / "data/web"
CSS = WEB / "style.css"
BASELINE = ROOT / "tools/guidelines-baseline.json"
BOT_TOKENS = ROOT.parent / "twitchbot/app/web/static/tokens.css"
COLOUR = re.compile(r"#[0-9a-fA-F]{3,8}\b|\brgba?\(|\bhsla?\(")
TYPE_OK = re.compile(r"^(var\(--fs-[a-z0-9-]+\)|inherit|[0-9.]+(em|%))$")
RADIUS_OK = re.compile(r"^(0|50%|inherit|var\(--r-[a-z-]+\)|calc\(var\(--r-[^)]*\).*\))$")


def strip_comments(text: str) -> str:
    return re.sub(r"/\*.*?\*/", "", text, flags=re.S)


def rules(text: str) -> list[tuple[str, str, str]]:
    """(at-rule, selector, body) for every style rule, also inside @media / @supports."""
    text, out = strip_comments(text), []

    def walk(chunk: str, at: str) -> None:
        i = 0
        while (open_ := chunk.find("{", i)) >= 0:
            head, depth, j = chunk[i:open_].strip(), 1, open_ + 1
            while j < len(chunk) and depth:
                depth += {"{": 1, "}": -1}.get(chunk[j], 0)
                j += 1
            body = chunk[open_ + 1:j - 1]
            if head.startswith(("@media", "@supports")):
                walk(body, head)
            elif head and not head.startswith("@"):
                out.append((at, head, body.strip()))
            i = j

    walk(text, "")
    return out


def css_breaks(text: str) -> list[str]:
    out = []
    for at, sel, body in rules(text):
        decls = [d.strip() for d in body.split(";") if d.strip()]
        if decls and all(d.startswith("--") for d in decls):
            continue  # a token block
        where = f"{at} {sel}".strip() if at else sel
        for decl in decls:
            prop, _, value = decl.partition(":")
            prop, value = prop.strip().lower(), value.strip()
            if prop.startswith("--") or prop.startswith("src"):
                continue
            plain = re.sub(r"var\([^)]*\)", "", value)
            if COLOUR.search(plain) and not prop.removeprefix("-webkit-").startswith("mask") and "url(" not in value:
                out.append(f"colour | {where} | {prop}: {value}")
            if "radius" in prop and any(p and not RADIUS_OK.match(p) for p in re.split(r"\s+(?![^(]*\))", value)):
                out.append(f"radius | {where} | {prop}: {value}")
            if prop == "font-size" and not TYPE_OK.match(value):
                out.append(f"type | {where} | {prop}: {value}")
            if prop == "font":
                size = re.search(r"(?:^|\s)([0-9.]+(?:px|rem))(?:/|\s)", value)
                if size:
                    out.append(f"type | {where} | {prop}: {value}")
                if not re.search(r"var\(--font-[a-z]+\)|inherit", value):
                    out.append(f"font | {where} | {prop}: {value}")
            if prop == "font-family" and not re.match(r"^(var\(--font-[a-z]+\)|inherit)$", value):
                out.append(f"font | {where} | {prop}: {value}")
            if prop == "text-transform" and value == "uppercase":
                out.append(f"caps | {where} | {prop}: {value}")
            if prop == "letter-spacing" and value not in ("0", "normal", "var(--name-track)"):
                out.append(f"caps | {where} | {prop}: {value}")
    return out


def page_breaks() -> list[str]:
    out = []
    for js in sorted(WEB.glob("*.js")):
        for n, line in enumerate(js.read_text(encoding="utf-8").splitlines(), 1):
            if re.search(r"(?<![.\w])(confirm|alert)\(", line):
                out.append(f"dialog | {js.name} | {line.strip()[:90]}")
    return out


def token_breaks() -> list[str]:
    """Every declaration of the bot's tokens.css appears in style.css with the same value."""
    if not BOT_TOKENS.is_file():
        return []
    ours = {}
    for at, sel, body in rules(CSS.read_text(encoding="utf-8")):
        for d in (d.strip() for d in body.split(";") if d.strip().startswith("--")):
            name, _, value = d.partition(":")
            ours[(at, sel, name.strip())] = " ".join(value.split())
    out = []
    for at, sel, body in rules(BOT_TOKENS.read_text(encoding="utf-8")):
        for d in (d.strip() for d in body.split(";") if d.strip().startswith("--")):
            name, _, value = d.partition(":")
            key = (at, sel, name.strip())
            if ours.get(key) != " ".join(value.split()):
                out.append(f"tokens | {sel} | {name.strip()} differs from the bot's tokens.css")
    return out


def main(argv: list[str]) -> int:
    breaks = sorted(set(css_breaks(CSS.read_text(encoding="utf-8")) + page_breaks() + token_breaks()))
    if "--update-baseline" in argv:
        BASELINE.write_text(json.dumps({
            "about": "Deck-page guideline breaks that existed when the checks arrived (tools/check-guidelines.py). "
                     "Each is a known deviation in the bot repo's components.json; remove its line when it is fixed.",
            "breaks": [b for b in breaks if not b.startswith("tokens |")]}, indent=1, ensure_ascii=False) + "\n",
            encoding="utf-8")
        print(f"wrote {len(breaks)} breaks to {BASELINE.relative_to(ROOT)}")
        return 0
    known = set(json.loads(BASELINE.read_text(encoding="utf-8"))["breaks"])
    new, gone = sorted(set(breaks) - known), sorted(known - set(breaks))
    for b in new:
        print("NEW   " + b)
    for b in gone:
        print("FIXED " + b + "  (remove it from tools/guidelines-baseline.json)")
    if new or gone:
        return 1
    print(f"guidelines: no new breaks ({len(known)} known)")
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
