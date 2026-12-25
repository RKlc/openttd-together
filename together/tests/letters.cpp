// Shapes texts the way the game does on Windows (Uniscribe), to find one that ends the program. For letters.sh:   letters.exe <seed> <number of random texts for each size> <file.ttf>=<name of the font>... [-- <file with a text in each line, UTF-8>]
#include <windows.h>
#include <usp10.h>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>
#include <random>
static std::wstring g_text; static const char *g_face = ""; static int g_size = 0; static const char *g_step = "";
static LONG WINAPI Fault(EXCEPTION_POINTERS *e)
{
	printf("CRASH %08lx in %s, %s at %d px, text:", e->ExceptionRecord->ExceptionCode, g_step, g_face, g_size); for (wchar_t c : g_text) printf(" %04X", c); printf("  \""); for (wchar_t c : g_text) putchar(c < 127 ? c : '?'); printf("\"\n"); fflush(stdout); ExitProcess(3);
}
static void Shape(HDC dc, SCRIPT_CACHE &cache, const std::wstring &t, bool rtl)
{
	g_text = t; std::vector<SCRIPT_ITEM> items(t.size() + 2); int n = 0; SCRIPT_CONTROL control{}; SCRIPT_STATE state{}; if (rtl) state.uBidiLevel = 1;
	g_step = "ScriptItemize"; if (FAILED(ScriptItemize(t.c_str(), (int)t.size(), (int)items.size() - 1, &control, &state, items.data(), &n))) return;
	for (int i = 0; i < n; i++) {
		int from = items[i].iCharPos, len = items[i + 1].iCharPos - from; std::vector<WORD> glyphs(len * 3 / 2 + 16), clusters(len); std::vector<SCRIPT_VISATTR> attr(glyphs.size()); int used = 0; SCRIPT_ANALYSIS sa = items[i].a;
		for (;;) {
			g_step = "ScriptShape"; HRESULT hr = ScriptShape(dc, &cache, t.c_str() + from, len, (int)glyphs.size(), &sa, glyphs.data(), clusters.data(), attr.data(), &used);
			if (hr == E_OUTOFMEMORY) { glyphs.resize(glyphs.size() * 2); attr.resize(glyphs.size()); continue; }
			if (hr == USP_E_SCRIPT_NOT_IN_FONT && sa.eScript != SCRIPT_UNDEFINED) { sa.eScript = SCRIPT_UNDEFINED; continue; }
			if (FAILED(hr)) break;
			std::vector<int> adv(used); std::vector<GOFFSET> off(used); ABC abc; g_step = "ScriptPlace"; ScriptPlace(dc, &cache, glyphs.data(), used, attr.data(), &sa, adv.data(), off.data(), &abc); break;
		}
	}
}
int main(int argc, char **argv)
{
	SetUnhandledExceptionFilter(Fault); std::mt19937 rng(atoi(argv[1])); int count = atoi(argv[2]); std::vector<std::string> faces; std::vector<std::wstring> fixed; bool text = false;
	for (int i = 3; i < argc; i++) {
		if (std::string(argv[i]) == "--") { text = true; continue; }
		if (text) {
			FILE *f = fopen(argv[i], "rb"); if (f == nullptr) { printf("no file %s\n", argv[i]); return 2; }
			char line[4096]; while (fgets(line, sizeof(line), f) != nullptr) { line[strcspn(line, "\r\n")] = 0; wchar_t wide[4096]; int n = MultiByteToWideChar(CP_UTF8, 0, line, -1, wide, 4096); if (n > 1) fixed.push_back(std::wstring(wide, n - 1)); }
			fclose(f); continue;
		}
		std::string a = argv[i]; size_t p = a.find('='); int got = AddFontResourceExA(a.substr(0, p).c_str(), FR_PRIVATE, nullptr); faces.push_back(a.substr(p + 1)); if (got == 0) printf("not loaded: %s\n", a.c_str());
	}
	auto letter = [&]() -> wchar_t { int k = rng() % 100; if (k < 62) return 32 + rng() % 95; if (k < 80) return 0xA0 + rng() % 0xE0; if (k < 88) return 0x300 + rng() % 0x70; if (k < 92) return 0x2000 + rng() % 0x70; if (k < 95) return 0x370 + rng() % 0x190; if (k < 97) return 0xE200 + rng() % 0x100; if (k < 98) return 0x5D0 + rng() % 0x100; return 1 + rng() % 0xFFFE; };
	for (const auto &face : faces) {
		g_face = face.c_str(); long done = 0;
		for (int size : {8, 10, 12, 15, 18, 20, 30, 40}) {
			g_size = size; HDC dc = CreateCompatibleDC(nullptr); HFONT font = CreateFontA(-size, 0, 0, 0, FW_NORMAL, 0, 0, 0, DEFAULT_CHARSET, 0, 0, 0, 0, face.c_str()); HGDIOBJ old = SelectObject(dc, font); char real[64]; GetTextFaceA(dc, 64, real); if (face != real) { printf("%s is not there, but %s\n", face.c_str(), real); break; }
			SCRIPT_CACHE cache = nullptr; for (const auto &t : fixed) { Shape(dc, cache, t, false); done++; }
			for (int i = 0; i < count; i++) { std::wstring t; int len = 1 + rng() % 40; if (rng() % 3 == 0) { for (int j = 0; j < len; j++) t += (wchar_t)(32 + rng() % 95); } else for (int j = 0; j < len; j++) t += letter(); Shape(dc, cache, t, rng() % 5 == 0); done++; }
			ScriptFreeCache(&cache); SelectObject(dc, old); DeleteObject(font); DeleteDC(dc);
		}
		printf("%-20s fine, %ld texts\n", face.c_str(), done); fflush(stdout);
	}
}
