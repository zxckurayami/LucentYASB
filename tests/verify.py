"""Validate both themes and an optional Windows release ZIP without installing it."""

import argparse
import json
import re
from pathlib import Path, PureWindowsPath
from zipfile import ZipFile

import yaml


ROOT = Path(__file__).resolve().parents[1]
SETUP = ("Install.ps1", "Restore.ps1", "Setup.Common.ps1",
         "Install-RU.cmd", "Install-EN.cmd", "Restore.cmd")
HELPER = "bin/YasbDesktopGlass.exe"
COMMAND = r'"%USERPROFILE%\.config\yasb\LiquidGlass\YasbDesktopGlass.exe" --launch'
LANGUAGES = {"ru": ("ru-RU", "Буфер", "Цвет"), "en": ("en-US", "Clipboard", "Color")}
LAYOUT = {
    "shortcuts": ["search", "folders", "clipboard", "color"],
    "today": ["clock", "player"],
    "monitor": ["cpu", "gpu", "memory", "traffic"],
    "sound": ["microphone", "volume", "notifications", "settings"],
}


def require(condition, message):
    if not condition:
        raise SystemExit(f"FAIL: {message}")


def check_paths(name, data):
    # MSVC can embed developer paths in both ANSI and wide-character diagnostics.
    data = data.replace(b"\x00", b"").replace(b"\\", b"/")
    require(not re.search(rb"(?i)(?:[a-z]:)?/+(?:users|home)/+[^/\s]+/", data),
            f"local user path in {name}")


def check_theme(lang, schema):
    folder = ROOT / "themes" / lang
    css = (folder / "styles.css").read_text(encoding="utf-8-sig")
    css = re.sub(r"/\*.*?\*/", "", css, flags=re.S)
    surfaces = {
        ".yasb-bar", ".clock-popup.calendar", ".audio-menu", ".microphone-menu",
        ".media-lite-menu", ".volume-slider-popup", ".cpu-popup", ".gpu-popup",
        ".memory-popup", ".traffic-menu", ".quick-launch-popup .container", ".tooltip",
    }
    backgrounds = {}
    for selectors, block in re.findall(r"([^{}]+)\{([^{}]*)\}", css):
        fills = re.findall(r"background(?:-color)?\s*:\s*([^;}]+)", block)
        if fills:
            for selector in selectors.split(","):
                backgrounds[selector.strip()] = fills[-1].strip()
    require(css.count("--panel:") == 1, f"{lang} needs a single glass tint")
    for selector in sorted(surfaces):
        require(backgrounds.get(selector) == "var(--panel)", f"{lang} mismatched glass on {selector}")
    for selector, fill in backgrounds.items():
        if re.fullmatch(r"(?:\.yasb-bar)?\.glass-(?:center|controls|monitor)", selector):
            require(fill == "var(--panel)", f"{lang} overrides the common bar style on {selector}")
    cfg = yaml.safe_load((folder / "config.yaml").read_text(encoding="utf-8-sig"))
    if schema:
        schema.validate(cfg)
    bars, widgets = cfg["bars"], cfg["widgets"]
    require({key: bar["widgets"] for key, bar in bars.items()} ==
            {key: {"center": ids} for key, ids in LAYOUT.items()}, f"{lang} bar layout")
    require(set(widgets) == {key for ids in LAYOUT.values() for key in ids},
            f"{lang} missing or unused widgets")
    opts = {key: widget["options"] for key, widget in widgets.items()}
    locale, clipboard, color = LANGUAGES[lang]
    require(opts["clock"]["locale"] == locale, f"{lang} clock locale")
    launch = opts["search"]["exec_options"]
    expected = COMMAND + (" en" if lang == "en" else "")
    require(launch["run_once"] and launch["run_cmd"] == expected, f"{lang} helper command")
    for key, width in (("clipboard", 674), ("color", 644)):
        opt = opts[key]
        popup, providers = opt["popup"], opt["providers"]
        require(widgets[key]["type"] == "yasb.quick_launch.QuickLaunchWidget" and
                opt["callbacks"]["on_left"] == "toggle_quick_launch" and
                (popup["width"], popup["height"]) == (width, 424), f"{lang} {key} routing")
        require({k: v["prefix"] for k, v in providers.items() if v["enabled"]} ==
                {"clipboard_history": clipboard, "color": color}, f"{lang} providers")
        require(not opt["remember_last_query"] and not providers["clipboard_history"]["show_preview"],
                f"{lang} clipboard privacy defaults")
    return bars, {key: (w["type"], opts[key].get("callbacks"),
                        [item["launch"] for item in opts[key].get("app_list", [])])
                  for key, w in widgets.items()}


def check_windhawk_guides():
    folder = ROOT / "docs" / "windhawk"
    preset = (folder / "LiquidGlass2.json").read_text(encoding="utf-8").strip()
    require(json.loads(preset).get("theme") == "LiquidGlass2", "wrong Windhawk theme")
    for name in ("README.md", "README.en.md"):
        guide = (folder / name).read_text(encoding="utf-8")
        blocks = re.findall(r"```json\n(.*?)\n```", guide, re.DOTALL)
        require(blocks == [preset], f"Windhawk settings differ in {name}")
    print("PASS: both Windhawk guides match LiquidGlass2.json")


def check_zip(path, files):
    with ZipFile(path) as archive:
        entries = {}
        for info in archive.infolist():
            name = info.filename.replace("\\", "/").rstrip("/")
            parts = name.split("/")
            require(not PureWindowsPath(name).anchor and ":" not in name and
                    all(part and part not in (".", "..") for part in parts),
                    f"unsafe ZIP path {name!r}")
            if info.is_dir():
                continue
            require(name.casefold() not in entries, f"duplicate ZIP entry {name}")
            entries[name.casefold()] = info
        require(entries, "empty ZIP")
        first = next(iter(entries)).split("/")[0] + "/"
        prefix = first if all(n.startswith(first) for n in entries) else ""
        members = {n[len(prefix):]: info for n, info in entries.items()}
        for name in [*files, HELPER]:
            require(name.lower() in members, f"missing {name} in ZIP")
            data = archive.read(members[name.lower()])
            check_paths(name, data)
            if name == HELPER:
                require(data.startswith(b"MZ"), f"invalid Windows executable {name}")
            else:
                require(data.replace(b"\r\n", b"\n") == files[name].replace(b"\r\n", b"\n"),
                        f"ZIP copy does not match {name}")
        require(archive.testzip() is None, "ZIP CRC error")
    print(f"PASS: {path.name} contains the helper, installers and matching themes")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--schema", type=Path, help="YASB 2.0.9 schema.json")
    parser.add_argument("--package", type=Path, help="LucentYASB release ZIP")
    args = parser.parse_args()
    check_windhawk_guides()
    schema = None
    if args.schema:
        from jsonschema import Draft202012Validator
        schema = Draft202012Validator(json.loads(args.schema.read_text(encoding="utf-8-sig")))
    files = {n: (ROOT / n).read_bytes() for n in SETUP}
    require(files["Setup.Common.ps1"].startswith(b"\xef\xbb\xbf"),
            "PowerShell 5.1 needs a UTF-8 BOM for Russian setup messages")
    for lang in LANGUAGES:
        for name in ("config.yaml", "styles.css"):
            key = f"themes/{lang}/{name}"
            files[key] = (ROOT / key).read_bytes()
    for key, data in files.items():
        require(data.strip(), f"empty {key}")
        check_paths(key, data)
    for source in (ROOT / "src").glob("*"):
        if source.suffix in (".cpp", ".h", ".rc"):
            check_paths(source.name, source.read_bytes())
    require(check_theme("ru", schema) == check_theme("en", schema), "RU/EN layout or actions differ")
    tints = {re.search(rb"--panel:\s*([^;]+)", files[f"themes/{lang}/styles.css"])[1]
             for lang in LANGUAGES}
    require(len(tints) == 1, "RU/EN glass tints differ")
    print("PASS: shared glass tint for all four bars, menus and tooltips")
    print("PASS: RU/EN, four bars, 14 widgets, matching actions and Quick Launch routing")
    if args.package:
        check_zip(args.package, files)


if __name__ == "__main__":
    main()
