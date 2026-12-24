#!/usr/bin/env python3
"""Only for tests: after a new world is made, writes what it has to the file PX_WORLD names: how many industries of each type, which types are missing though the
game wanted one, and the towns.   debug-industries.py <source> [undo]"""
import sys
src, undo = sys.argv[1], len(sys.argv) > 2
P = src + "/src/genworld.cpp"
A = "		if (_network_dedicated) Debug(net, 3, \"Map generated, starting game\");\n"
B = A + '''		if (const char *px = getenv("PX_WORLD"); px != nullptr) { /* PX_PARTS debug-industries */
			extern void PxWorldReport(const char *path);
			PxWorldReport(px);
		}
'''
Q = src + "/src/industry_cmd.cpp"
C = "/**\n * Is an industry with the spec a raw industry?\n"
D = '''/* PX_PARTS debug-industries begin */
#include <cstdio>
#undef fopen
void PxWorldReport(const char *path)
{
	FILE *f = std::fopen(path, "w");
	if (f == nullptr) return;
	for (IndustryType it = 0; it < NUM_INDUSTRYTYPES; it++) {
		bool force;
		uint32_t chance = GetScaledIndustryGenerationProbability(it, std::nullopt, &force);
		size_t n = Industry::GetIndustryTypeCount(it);
		if (n == 0 && (chance == 0 || !force)) continue;
		std::fprintf(f, "%s|%s|%d\\n", n == 0 ? "MISSING" : "ok", GetString(GetIndustrySpec(it)->name).c_str(), (int)n);
	}
	int towns = 0, large = 0; uint most = 0;
	for (const Town *t : Town::Iterate()) { towns++; if (t->cache.population >= 1200) large++; most = std::max<uint>(most, t->cache.population); }
	std::fprintf(f, "towns|%d|of them above 1200: %d, largest %u\\n", towns, large, most);
	std::fclose(f);
}
/* PX_PARTS debug-industries end */

''' + C
for p, a, b in ((P, A, B), (Q, C, D)):
    s = open(p).read()
    if undo: s = s.replace(b, a)
    else: assert s.count(a) == 1 and b not in s, (p, s.count(a)); s = s.replace(a, b)
    open(p, "w").write(s)
