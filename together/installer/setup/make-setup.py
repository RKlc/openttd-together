#!/usr/bin/env python3
"""Makes the setup file for Windows out of the finished game and the list of its files. README.md in the folder above says how it fits in.

    make-setup.py <game> <files-win64.txt> <openttd.cfg> <out.exe> [--fast]

<game> is the folder that make.py lays out, <files-win64.txt> what release/release.py wrote for it, <openttd.cfg> the settings for the first start. The setup file brings what is ours, but for the large
pictures of the land. Those, and the graphics that come from elsewhere, are fetched by the game at its first start. The same files give the same setup file. Needs makensis (NSIS 3), Pillow and NumPy. With --fast nothing is packed.
"""
import glob, os, re, shutil, subprocess, sys, tempfile
HERE = os.path.dirname(os.path.abspath(__file__)); SOURCE = os.path.join(HERE, "..", "..", ".."); sys.path.insert(0, HERE)
game, listed, settings, out = [os.path.abspath(p) for p in sys.argv[1:5]]; fast = "--fast" in sys.argv

LATER = re.compile(r"baseset/(ground_(?!things)\w+|field_\w+|excavation_floor|excavation_earth)\.dat$|newgrf/older-sets/CZTR_(?!NTU).+\.grf$")     # nobody sees land or an older set before the first start is over. That of NTU and the hay are small and lie among the small files
about, parts, files, later = {}, [], [], []
for line in open(listed, encoding="utf-8").read().split("\n")[1:-2]:
    word, rest = line.split(" ", 1)
    if word == "part": size, _, _, address = rest.split(" ", 3); parts.append([int(size), "/openttd-together/" in address.split(" ")[0], []])
    elif word in ("file", "run"): size, checksum, part, path = rest.split(" ", 3); files.append((path, int(size), parts[int(part) - 1])); files[-1][2][2].append(path); later.append((int(part), size, checksum, path))
    else: about.setdefault(word, rest)
for part in parts:
    if any(LATER.match(path) for path in part[2]): assert len(part[2]) == 1, "nothing else may lie in the part of a large picture"; part[1] = False
version = about["version"]; numbers = [int(n) for n in re.findall(r"\d+", version)] + [0] * 4
fetch = sum(size for size, brings, _ in parts if not brings); whole = sum(size for _, size, _ in files); needs = whole + 300_000_000     # the largest part is packed and unpacked at the same time
assert files[-1][0].endswith(".exe"), "the program has to come last"

with tempfile.TemporaryDirectory() as work:
    folder = None; lines = []; count = brought = 0
    for path, size, part in files:
        if not part[1]: continue
        assert "$" not in path and '"' not in path and os.path.getsize(os.path.join(game, path)) == size, path
        if os.path.dirname(path) != folder: folder = os.path.dirname(path); lines.append('SetOutPath "$INSTDIR%s"' % ("\\" + folder.replace("/", "\\") if folder else ""))
        lines.append('File "%s"' % os.path.join(game, path)); count += 1; brought += size
    open(work + "/together-files.nsh", "w").write("\n".join(lines) + "\n")
    # every file of every version so far with its size, for a game in another folder that goes
    known = {(path, str(size)) for path, size, _ in files}
    for path in [HERE + "/before-6.2.txt", *glob.glob(SOURCE + "/together/release/versions/*.txt")]:
        known |= {(x[4], x[1]) for x in (line.split(" ", 4) for line in open(path, encoding="utf-8").read().splitlines()) if x[0] in ("file", "run") and len(x) == 5}
    assert not any(re.search(r"(^|/)\.\.?(/|$)|^/|[\\:*?\"]|^(save|scenario|screenshot|recording|blueprint|crash|update)/|\.cfg$", path) for path, _ in known), "a list names what does not belong to the game"
    open(work + "/known.txt", "w").write("".join("%s %s\n" % (size, path.replace("/", "\\")) for path, size in sorted(known)))
    open(work + "/later.txt", "w").write("".join("%d\n%d\n%s\n%s\n%s\n" % (part, parts[part - 1][0], size, checksum, path) for part, size, checksum, path in sorted(later) if not parts[part - 1][1]))     # what the game fetches by itself
    shutil.copy(listed, work + "/files.txt"); shutil.copy(settings, work + "/openttd.cfg"); shutil.copy(os.path.join(SOURCE, "os/windows/openttd.ico"), work + "/openttd.ico")
    subprocess.run([sys.executable, HERE + "/strip.py", SOURCE, work], check=True)
    always_on = open(settings, encoding="utf-8").read().split("[newgrf-static]")[1].split("=")[0].strip(); assert always_on.count("|") == 2, "one set is in every game: " + always_on
    names = dict(ALWAYS_ON=always_on, VERSION=version, VERSION_4=".".join(str(n) for n in numbers[:4]), SERIAL=about["serial"], NEEDS_MB=needs // 1_048_576, NEEDS_GB="%.0f" % (needs / 1e9 + 0.05), FETCH_BYTES=fetch,
        SIZE_KB=whole // 1024, SIZE_GB="%.1f" % (whole / 1e9), STAGE=work, HERE=HERE, OUT=out)
    subprocess.run(["makensis", "-V2", "-WX", *["-D%s=%s" % x for x in names.items()], *(["-DFAST"] if fast else []), HERE + "/together.nsi"], check=True, cwd=work, env=dict(os.environ, SOURCE_DATE_EPOCH="0"))
print("%s: version %s, %d files with %d bytes in %d bytes; the game needs %s GB and fetches %.2f GB" % (os.path.basename(out), version, count, brought, os.path.getsize(out), names["NEEDS_GB"], fetch / 1e9))
