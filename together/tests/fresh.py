"""Names the fields behind the FRESH lines of fresh.sh. Runs inside gdb:

    LOGS="a.log b.log" gdb -q -batch -x fresh.py /opt/px/net2/openttd

A line says: this pool, an object of this size, this many bytes from this offset still hold the fill byte. A field is
named when all of its bytes do; gaps between fields are left out. LOGS2 are logs made with another byte: then only
fields that held the fill byte in both are named, which leaves out values that are that byte by chance.
"""
import gdb, os, re, collections
TYPES = {"Vehicle": ["Train", "RoadVehicle", "Ship", "Aircraft", "EffectVehicle", "DisasterVehicle"], "Stations": ["Station", "Waypoint"], "Station": ["Station", "Waypoint"], "Template": ["TemplateVehicle"], "TemplatePool": ["TemplateVehicle"], "Orders": ["OrderPoolItem"], "Order": ["OrderPoolItem"]}
SKIP = {"SpriteGroup", "NetworkClientSocket", "ClientInfo", "NetworkClientInfo", "NetworkAdminSocket"}
def leaves(t, base, path, out):
    t = t.strip_typedefs()
    if t.code in (gdb.TYPE_CODE_STRUCT, gdb.TYPE_CODE_UNION):
        for f in t.fields():
            if not hasattr(f, "bitpos"): continue
            if f.is_base_class: leaves(f.type, base + f.bitpos // 8, path, out)
            elif f.bitsize: out.append((base + f.bitpos // 8, max(1, (f.bitpos % 8 + f.bitsize + 7) // 8), path + (f.name or "?") + " (bits)"))
            else: leaves(f.type, base + f.bitpos // 8, path + (f.name or "") + ".", out)
    elif t.code == gdb.TYPE_CODE_ARRAY:
        n = t.range()[1] + 1; e = t.target()
        if n > 64 or e.strip_typedefs().sizeof <= 2: out.append((base, t.sizeof, path.rstrip(".") + "[%d]" % n))
        else:
            for i in range(n): leaves(e, base + i * e.sizeof, path.rstrip(".") + "[%d]." % i, out)
    else: out.append((base, t.sizeof, path.rstrip(".")))
def read(names):
    found = collections.OrderedDict()
    for log in names.split():
        for l in open(log, errors="replace"):
            m = re.search(r"FRESH (.+?) (\d+) (\d+) (\d+)", re.sub(r"[^\x20-\x7e]", "", l))
            if m: found.setdefault((m.group(1), int(m.group(2))), []).append((int(m.group(3)), int(m.group(4))))
    return found
found = read(os.environ["LOGS"]); second = read(os.environ.get("LOGS2", ""))
for (pool, size), places in found.items():
    if pool in SKIP: continue
    named = None
    for name in TYPES.get(pool, [pool]):
        try: t = gdb.lookup_type(name)
        except gdb.error: continue
        if t.sizeof == size: named = t; break
    if named is None: print("%s of %d bytes: no such type; %d places" % (pool, size, len(places))); continue
    fields = []; leaves(named, 0, "", fields)
    covered = lambda pl: {(o, s, p) for o, s, p in fields if s > 0 and any(a <= o and o + s <= a + n for a, n in pl)}
    hit = sorted(covered(places) & covered(second.get((pool, size), [])) if second else covered(places))
    print("%s (%d bytes): %s" % (named.name, size, "; ".join(p for o, s, p in hit) or "nothing but gaps"))
