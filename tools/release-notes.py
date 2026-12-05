#!/usr/bin/env python3
"""The notes of an apps release on GitHub: what changed since the previous
release first, then every app in a table that opens on a click.

Usage: tools/release-notes.py NEW_INDEX [PREVIOUS_INDEX] > notes.md

Both are zeroos-apps.index files. Only the newest app level is compared:
it is what devices on the newest ZeroOS get. With no previous index (the
first release) every app is new.
"""
import sys


def read(path):
    """{abi: {app: {"name", "version", "summary"}}}, and the built-for line."""
    apps, built, cur = {}, "", None
    try:
        lines = open(path, encoding="utf-8").read().splitlines()
    except OSError:
        return apps, built
    for line in lines + [""]:
        if line.startswith("# built-for "):
            built = line[len("# built-for "):]
        if not line.strip():
            if cur and "app" in cur:
                abi = cur.get("abi", "")
                apps.setdefault(abi, {})[cur["app"]] = cur
            cur = None
            continue
        if line.startswith("#") or "=" not in line:
            continue
        k, v = line.split("=", 1)
        if k == "app":
            if cur and "app" in cur:
                apps.setdefault(cur.get("abi", ""), {})[cur["app"]] = cur
            cur = {}
        if cur is not None:
            cur[k] = v
    return apps, built


def plain(version):
    # 1.5.1-abi4 -> 1.5.1: the level is the same on both sides.
    return version.rsplit("-abi", 1)[0]


def main():
    new, built = read(sys.argv[1])
    old, _ = read(sys.argv[2]) if len(sys.argv) > 2 else ({}, "")
    if not new:
        print("No apps.")
        return
    abi = max(new, key=lambda a: int(a) if a.isdigit() else -1)
    now, before = new[abi], old.get(abi, {})

    changed, added, removed = [], [], []
    for app, e in now.items():
        if app not in before:
            added.append(e)
        elif before[app].get("version") != e.get("version"):
            changed.append((before[app], e))
    for app, e in before.items():
        if app not in now:
            removed.append(e)

    name = lambda e: e.get("name") or e.get("app", "")
    out = ["## Changed in this release", ""]
    for e in sorted(added, key=name):
        out.append(f"- **{name(e)} {plain(e.get('version', ''))}** (new): {e.get('summary', '')}".rstrip(": "))
    for a, b in sorted(changed, key=lambda p: name(p[1])):
        out.append(f"- **{name(b)}** {plain(a.get('version', ''))} → {plain(b.get('version', ''))}")
    for e in sorted(removed, key=name):
        out.append(f"- **{name(e)}** removed")
    if not (added or changed or removed):
        out.append("No app changed: the same apps, built again"
                   + (f" for ZeroOS {built.split('release=')[1].split()[0]}." if "release=" in built else "."))
    out += ["", f"Built for ZeroOS {built}." if built else "", "",
            "<details><summary>Every app in this release</summary>", "",
            "| App | Version |", "| --- | --- |"]
    for e in sorted(now.values(), key=name):
        out.append(f"| {name(e)} | {e.get('version', '')} |")
    out += ["", "</details>"]
    print("\n".join(out))


if __name__ == "__main__":
    main()
