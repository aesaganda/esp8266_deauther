#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""Build the embedded web assets for the ESP8266 Deauther firmware.

The script is intentionally self-contained (Python standard library only):
  * minifies HTML/CSS with the vendored css-html-js-minify helpers,
  * gzips every asset deterministically (mtime=0, maximum compression),
  * regenerates esp8266_deauther/webfiles.h in a stable order,
  * supports a read-only --check mode for CI.

Usage:
  python3 utils/web_converter/webConverter.py
  python3 utils/web_converter/webConverter.py --check
  python3 utils/web_converter/webConverter.py --repopath /path/to/repo
"""

import argparse
import gzip
import json
import sys
import types
from pathlib import Path


# The vendored minifier package imports optional helpers from "anglerfish"
# at module import time. We only need its pure HTML/CSS minifiers, so provide
# a tiny stub when anglerfish is not installed. This keeps the build script
# usable without any third-party packages or network access.
try:  # pragma: no cover - exercised implicitly in environments without it
    import anglerfish  # noqa: F401
except ModuleNotFoundError:
    _stub = types.ModuleType("anglerfish")

    def _noop(*_args, **_kwargs):
        return None

    for _name in (
        "check_encoding",
        "check_folder",
        "make_logger",
        "make_post_exec_msg",
        "set_process_name",
        "set_single_instance",
        "walk2list",
        "beep",
        "set_terminal_title",
    ):
        setattr(_stub, _name, _noop)

    sys.modules["anglerfish"] = _stub

SCRIPT_DIR = Path(__file__).resolve().parent
sys.path.insert(0, str(SCRIPT_DIR))

from css_html_js_minify.css_minifier import css_minify  # noqa: E402
from css_html_js_minify.html_minifier import html_minify  # noqa: E402


HTML_FILES = [
    "index.html",
    "scan.html",
    "info.html",
    "ssids.html",
    "attack.html",
    "settings.html",
    "ids.html",
]

JS_FILES = [
    "ssids.js",
    "site.js",
    "attack.js",
    "scan.js",
    "settings.js",
    "ids.js",
]

# Keep the historical language order so regeneration produces a minimal diff.
LANG_FILES = [
    "hu.lang",
    "ja.lang",
    "nl.lang",
    "fi.lang",
    "cn.lang",
    "ru.lang",
    "pl.lang",
    "uk.lang",
    "de.lang",
    "it.lang",
    "en.lang",
    "fr.lang",
    "in.lang",
    "ko.lang",
    "ro.lang",
    "da.lang",
    "ptbr.lang",
    "cs.lang",
    "tlh.lang",
    "es.lang",
    "th.lang",
]

WEB_ROUTE_EXTS = {".html", ".css", ".js", ".lang"}


def discover_files(directory: Path, preferred_order, suffix: str):
    """Return files matching *suffix* in preferred order, then sorted extras."""
    present = {p.name: p for p in directory.glob(f"*{suffix}") if p.is_file()}
    ordered = []
    for name in preferred_order:
        if name in present:
            ordered.append(present.pop(name))
    ordered.extend(present[name] for name in sorted(present))
    return ordered


def gzip_bytes(data: bytes) -> bytes:
    """Deterministic gzip: fixed mtime, best compression, no filename."""
    return gzip.compress(data, compresslevel=9, mtime=0)


def array_name(filename: str) -> str:
    return filename.replace(".", "")


def minify_html(path: Path) -> bytes:
    text = path.read_bytes().decode("utf-8")
    return html_minify(text, comments=False).encode("utf-8")


def minify_css(path: Path) -> bytes:
    text = path.read_bytes().decode("utf-8")
    return css_minify(text).encode("utf-8")


def read_lang(path: Path) -> bytes:
    """Validate a .lang file as JSON before embedding it into the firmware."""
    try:
        data = json.loads(path.read_text(encoding="utf-8"))
    except Exception as exc:
        raise ValueError(f"invalid language JSON: {path.name}: {exc}")

    if not isinstance(data, dict) or "lang" not in data:
        raise ValueError(f"invalid language JSON: {path.name}: missing 'lang' key")

    return path.read_bytes()


def render_webfiles(entries) -> str:
    """Render esp8266_deauther/webfiles.h from asset entries.

    Each entry is a dict with: rel_path, array_name, gz bytes, route, kind.
    The exact boilerplate matches the historical converter output so that
    existing firmware code (copyWebFiles + sendProgmem routes) keeps working.
    """
    lines = [
        "#ifndef webfiles_h",
        "#define webfiles_h",
        "",
        "// comment that out if you want to save program memory and know how to upload the web files to the SPIFFS manually",
        "#define USE_PROGMEM_WEB_FILES ",
        "",
        "#ifdef USE_PROGMEM_WEB_FILES",
    ]

    for entry in entries:
        hexes = ", ".join(f"0x{byte:02x}" for byte in entry["gz"])
        lines.append(f"const char {entry['array_name']}[] PROGMEM = {{{hexes}}};")

    lines.extend(["#endif", "", "void copyWebFiles(bool force){", "#ifdef USE_PROGMEM_WEB_FILES",
                  "if(settings::getWebSettings().use_spiffs){"])

    for entry in entries:
        name = entry["array_name"]
        rel = entry["rel_path"]
        indent = "    " if rel == "LICENSE" else "  "
        lines.append(
            f'{indent}if(!LittleFS.exists("/web/{rel}.gz") || force) '
            f'progmemToSpiffs({name}, sizeof({name}), "/web/{rel}.gz");'
        )

    lines.extend(["}", "#endif", "}", "", "#endif", ""])
    return "\n".join(lines)


def collect_entries(repo: Path):
    web_src = repo / "web_interface"
    entries = []

    def add(rel_path, path, transform, route_prefix):
        data = transform(path)
        base = path.name
        entries.append({
            "rel_path": rel_path,
            "array_name": array_name(base),
            "gz": gzip_bytes(data),
            "route": route_prefix + base,
            "kind": path.suffix.lstrip("."),
        })

    for path in discover_files(web_src, HTML_FILES, ".html"):
        add(path.name, path, minify_html, "/")
    for path in discover_files(web_src, [], ".css"):
        add(path.name, path, minify_css, "/")
    for path in discover_files(web_src / "js", JS_FILES, ".js"):
        add(f"js/{path.name}", path, lambda p: p.read_bytes(), "/js/")
    for path in discover_files(web_src / "lang", LANG_FILES, ".lang"):
        add(f"lang/{path.name}", path, read_lang, "/lang/")

    license_path = repo / "LICENSE"
    entries.append({
        "rel_path": "LICENSE",
        "array_name": "LICENSE",
        "gz": gzip_bytes(license_path.read_bytes()),
        "route": "/LICENSE",
        "kind": "license",
    })
    return entries


def expected_outputs(repo: Path):
    """Return (assets rel_path -> bytes, webfiles.h text)."""
    entries = collect_entries(repo)
    outputs = {f"{entry['rel_path']}.gz": entry["gz"] for entry in entries}
    return outputs, render_webfiles(entries)


def main():
    parser = argparse.ArgumentParser(description="Build deterministic embedded web assets for esp8266_deauther")
    parser.add_argument(
        "--repopath",
        type=str,
        default=None,
        help="Path to the repository root (defaults to two levels above this script)",
    )
    parser.add_argument(
        "--check",
        action="store_true",
        help="Verify that generated files are up to date without writing anything",
    )
    parser.add_argument("--quiet", action="store_true", help="Only print problems and the final summary")
    args = parser.parse_args()

    repo = Path(args.repopath).resolve() if args.repopath else SCRIPT_DIR.parent.parent
    data_dir = repo / "esp8266_deauther" / "data" / "web"
    webfiles = repo / "esp8266_deauther" / "webfiles.h"

    if not (repo / "web_interface").is_dir():
        parser.error(f"web_interface directory not found under {repo}")

    outputs, header = expected_outputs(repo)

    existing = {}
    if data_dir.is_dir():
        for path in data_dir.rglob("*.gz"):
            existing[path.relative_to(data_dir).as_posix()] = path.read_bytes()

    problems = []
    for rel, expected in outputs.items():
        actual = existing.get(rel)
        if actual is None:
            problems.append(f"missing: esp8266_deauther/data/web/{rel}")
        elif actual != expected:
            problems.append(f"out of date: esp8266_deauther/data/web/{rel}")

    for rel in sorted(set(existing) - set(outputs)):
        problems.append(f"unexpected generated file: esp8266_deauther/data/web/{rel}")

    try:
        actual_header = webfiles.read_text(encoding="utf-8")
    except FileNotFoundError:
        actual_header = None
    if actual_header != header:
        problems.append("out of date: esp8266_deauther/webfiles.h")

    if args.check:
        if problems:
            print("Web assets are NOT up to date:")
            for problem in problems:
                print(f"  - {problem}")
            print("Run: python3 utils/web_converter/webConverter.py")
            return 1
        print(f"Web assets OK ({len(outputs)} gzip files + webfiles.h)")
        return 0

    if problems and not args.quiet:
        print("Updating generated web assets...")

    data_dir.mkdir(parents=True, exist_ok=True)
    written = 0
    for rel, expected in outputs.items():
        path = data_dir / rel
        path.parent.mkdir(parents=True, exist_ok=True)
        if existing.get(rel) != expected:
            path.write_bytes(expected)
            written += 1

    for rel in sorted(set(existing) - set(outputs)):
        (data_dir / rel).unlink()

    if actual_header != header:
        webfiles.write_text(header, encoding="utf-8", newline="\n")
        written += 1

    print(f"Web assets built: {len(outputs)} gzip files, {written} file(s) updated, webfiles.h regenerated")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
