#!/usr/bin/env python3
"""For tests only, never in a program that is handed out. After debug-windows.py and debug-scene.py. Usage: <this> <source folder> [undo]

Everything that the game lays on the ground, and everything that stands on it, in one picture. Console commands:
  ground-marks <x1> <y1> <x2> <y2> <kind>      these squares are marked: white, red, blue, track (the lines of a track, another direction on every square), dot (the corners, for landscaping), zone (the thin squares of the zoning).
                                               Several may be there at once; without numbers all go away
  ground-industries <x> <y> [<wide>]           every type of industry with its first layout, finished, row by row, each with a sign that says its number. Lines beginning with GROUND say which
  ground-industry <type> <layout> <x> <y>      one of them
  ground-road-mouth <x> <y> [<kind of road>]   a mouth on a slope, for a road; scene-mouth makes those for rails
  ground-kind <x1> <y1> <x2> <y2> <grass|rough|rocks|desert|snow> [<density>]       what lies on these squares. snow: on what is there
"""
import sys
undo = "undo" in sys.argv; root = sys.argv[1]
def sub(path, a, b):
    p = root + "/" + path; s = open(p, encoding="utf-8").read()
    if undo: a, b = b, a
    assert s.count(a) == 1, (path, s.count(a), a[:70]); open(p, "w", encoding="utf-8").write(s.replace(a, b))

sub("src/viewport.cpp", '''static void DrawTileSelection(const TileInfo *ti)
{
''', '''struct GroundMark { Rect area; std::string kind; }; /*PX_PARTS*/
std::vector<GroundMark> _ground_marks;
static void DrawTileSelection(const TileInfo *ti)
{
	for (const GroundMark &mark : _ground_marks) {
		const int x = TileX(ti->tile), y = TileY(ti->tile);
		if (x < mark.area.left || x > mark.area.right || y < mark.area.top || y > mark.area.bottom) continue;
		if (mark.kind == "white") DrawTileSelectionRect(ti, PAL_NONE);
		if (mark.kind == "red") DrawTileSelectionRect(ti, PALETTE_SEL_TILE_RED);
		if (mark.kind == "blue") DrawTileSelectionRect(ti, PALETTE_SEL_TILE_BLUE);
		if (mark.kind == "track") DrawAutorailSelection(ti, static_cast<HighLightStyle>((x + 2 * y) % 6), PAL_NONE);
		if (mark.kind == "zone") DrawZoningSquare(ti, SPR_ZONING_INNER_HIGHLIGHT_LIGHT_BLUE, true);
		if (mark.kind == "dot") DrawSelectionSprite(SPR_DOT, PAL_NONE, ti, (ti->tileh & SLOPE_N) ? TILE_HEIGHT : 0, FoundationPart::Normal);
	}
''')
sub("src/industry_cmd.cpp", '''/**
 * Build/Fund an industry
''', '''/* PX_PARTS debug-ground begin */
bool GroundMakeIndustry(IndustryType type, size_t layout, TileIndex tile)
{
	const IndustrySpec *spec = GetIndustrySpec(type);
	if (!spec->enabled || spec->layouts.size() <= layout || !Industry::CanAllocateItem()) return false;
	AutoRestoreBackup<CompanyID> as(_current_company, OWNER_DEITY);
	Industry *i = Industry::Create(tile);
	DoCreateNewIndustry(i, tile, type, spec->layouts[layout], layout, ClosestTownFromTile(tile, UINT_MAX), OWNER_NONE, 0x1234);
	for (TileIndex t : i->location) if (i->TileBelongsToIndustry(t)) { SetIndustryCompleted(t); MarkTileDirtyByTile(t); }
	return true;
}
/* PX_PARTS debug-ground end */
/**
 * Build/Fund an industry
''')
sub("src/console_cmds.cpp", '''static bool ConStorm(std::span<std::string_view> argv)
{
''', '''/* PX_PARTS debug-ground */
#include "underground_road_cmd.h"
#include "rail_map.h"
struct GroundMark { Rect area; std::string kind; };
extern std::vector<GroundMark> _ground_marks;
bool GroundMakeIndustry(IndustryType type, size_t layout, TileIndex tile);
static bool ConGroundMarks(std::span<std::string_view> argv)
{
	if (argv.size() < 6) _ground_marks.clear(); else _ground_marks.push_back({{SceneNumber(argv[1]), SceneNumber(argv[2]), SceneNumber(argv[3]), SceneNumber(argv[4])}, std::string{argv[5]}});
	MarkWholeScreenDirty(); return true;
}
static bool ConGroundIndustry(std::span<std::string_view> argv)
{
	if (argv.size() < 5) return false;
	Debug(misc, 0, "GROUND {}: {}", argv[1], GroundMakeIndustry(static_cast<IndustryType>(SceneNumber(argv[1])), SceneNumber(argv[2]), SceneTile(argv[3], argv[4])));
	return true;
}
static bool ConGroundIndustries(std::span<std::string_view> argv)
{
	if (argv.size() < 3) return false;
	const int x0 = SceneNumber(argv[1]), y0 = SceneNumber(argv[2]), wide = argv.size() > 3 ? SceneNumber(argv[3]) : 5; int n = 0;
	for (IndustryType type = 0; type < NUM_INDUSTRYTYPES; type++) {
		const IndustrySpec *spec = GetIndustrySpec(type);
		if (!spec->enabled || spec->layouts.empty()) continue;
		const TileIndex tile = TileXY(x0 + (n % wide) * 9, y0 + (n / wide) * 9);
		const bool made = GroundMakeIndustry(type, 0, tile);
		Debug(misc, 0, "GROUND {} | {} | own set {} | layouts {} | at {} {} | {}", type, GetString(spec->name), spec->grf_prop.HasGrfFile(), spec->layouts.size(), TileX(tile), TileY(tile), made);
		AutoRestoreBackup<CompanyID> as(_current_company, _local_company);
		Command<Commands::PlaceSign>::Do(DoCommandFlag::Execute, TileAddXY(tile, -1, -1), fmt::format("{}", type)); n++;
	}
	MarkWholeScreenDirty(); return true;
}
static bool ConGroundRoadMouth(std::span<std::string_view> argv)
{
	if (argv.size() < 3) return false;
	AutoRestoreBackup<CompanyID> as(_current_company, _local_company);
	SceneSay(Command<Commands::RoadUndergroundPortal>::Do(DoCommandFlag::Execute, SceneTile(argv[1], argv[2]), static_cast<uint8_t>(argv.size() > 3 ? SceneNumber(argv[3]) : 0), INT16_MIN), fmt::format("road mouth at {}x{}", argv[1], argv[2])); return true;
}
static bool ConGroundKind(std::span<std::string_view> argv)
{
	if (argv.size() < 6) return false;
	const int density = argv.size() > 6 ? SceneNumber(argv[6]) : 3; const std::string_view k = argv[5];
	for (TileIndex t : TileArea(SceneTile(argv[1], argv[2]), SceneTile(argv[3], argv[4]))) {
		if (!IsTileType(t, TileType::Clear)) { AutoRestoreBackup<CompanyID> as(_current_company, _local_company); Command<Commands::LandscapeClear>::Do(DoCommandFlag::Execute, t); }
		if (!IsTileType(t, TileType::Clear)) continue;
		if (k == "snow") { if (!IsSnowTile(t)) MakeSnow(t, density); else SetClearGroundDensity(t, GetClearGround(t), density); }
		else MakeClear(t, k == "rough" ? ClearGround::Rough : k == "rocks" ? ClearGround::Rocks : k == "desert" ? ClearGround::Desert : ClearGround::Grass, density);
	}
	MarkWholeScreenDirty(); return true;
}
static bool ConStorm(std::span<std::string_view> argv)
{
''')
sub("src/console_cmds.cpp", '''	IConsole::CmdRegister("scene-list", ConSceneList);''', '''	IConsole::CmdRegister("ground-road-mouth", ConGroundRoadMouth); IConsole::CmdRegister("ground-marks", ConGroundMarks); IConsole::CmdRegister("ground-industry", ConGroundIndustry); IConsole::CmdRegister("ground-industries", ConGroundIndustries); IConsole::CmdRegister("ground-kind", ConGroundKind);
	IConsole::CmdRegister("scene-list", ConSceneList);''')
