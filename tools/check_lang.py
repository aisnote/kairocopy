"""check_lang.py: every Chinese text the window shows (src/gui/app.cpp) is in the table of src/gui/lang.cpp, passed
through T(), and each row's three languages have the same {1}..{9}. Exit 1 with what is wrong.
usage: python tools/check_lang.py"""
import os, re, sys
sys.stdout.reconfigure(encoding="utf-8")

root = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..")
app = open(os.path.join(root, "src", "gui", "app.cpp"), encoding="utf-8").read()
lang = open(os.path.join(root, "src", "gui", "lang.cpp"), encoding="utf-8").read()
cjk = re.compile(r"[　-ヿ一-鿿＀-￯]")
lit = re.compile(r'L"((?:[^"\\]|\\.)*)"')
NAMES = {"中文", "日本語"}            # the language menu: each in its own language

rows = re.findall(r'\{L"((?:[^"\\]|\\.)*)",\s*L"((?:[^"\\]|\\.)*)",\s*L"((?:[^"\\]|\\.)*)"\}', lang)
table = {zh: (en, ja) for zh, en, ja in rows}
bad = []
for zh, (en, ja) in table.items():
    want = sorted(set(re.findall(r"\{(\d)\}", zh)))
    for name, s in (("en", en), ("ja", ja)):
        if sorted(set(re.findall(r"\{(\d)\}", s))) != want:
            bad.append(f"placeholders differ ({name}): {zh!r} -> {s!r}")
        if cjk.search(s) and name == "en" and "来自源" not in s:
            bad.append(f"Chinese left in English: {s!r}")

lines = app.split("\n")
for n, line in enumerate(lines, 1):
    if line.strip().startswith("//"):
        continue
    for m in lit.finditer(line):
        s = m.group(1)
        if not cjk.search(s) or s in NAMES:
            continue
        if s not in table:
            bad.append(f"app.cpp:{n}: not in the table: {s!r}")
        # inside T( ... ): on this line, or a call begun on an earlier line
        before = "\n".join(lines[max(0, n - 4):n - 1]) + "\n" + line[:m.start()]
        if "T(" not in before:
            bad.append(f"app.cpp:{n}: not passed through T(): {s!r}")
rules = open(os.path.join(root, "src", "core", "rules.cpp"), encoding="utf-8").read()
for arr in re.findall(r'static const char\* n\[\] = \{([^}]*)\}', rules):
    for s in re.findall(r'"([^"]+)"', arr):
        if cjk.search(s) and s not in table:
            bad.append(f"category not in the table: {s!r}")
print("\n".join(bad) if bad else f"ok: {len(table)} texts")
sys.exit(1 if bad else 0)
