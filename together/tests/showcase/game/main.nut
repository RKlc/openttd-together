/* Builds everything a graphics setup draws, side by side. Each line "SPOT <name> <x> <y> <zoom>" is a place for a
 * picture, each line "ITEM <what>" says what was built, "FAIL <what> <why>" what was not. "DONE" ends the list. */
class Showcase extends GSController {
	c = null;       // the company that builds
	function Start();
}

function T(x, y) { return GSMap.GetTileIndex(x, y); }
function Spot(name, x, y, zoom) { GSLog.Info("SPOT " + name + " " + x + " " + y + " " + zoom); }
function Item(s) { GSLog.Info("ITEM " + s); }
function Fail(s) { GSLog.Info("FAIL " + s + ": " + GSError.GetLastErrorString()); }

function Showcase::Money()
{
	GSCompany.ChangeBankBalance(this.c, 2000000000, GSCompany.EXPENSES_OTHER, GSMap.TILE_INVALID);
}

/* A rail line along x from x0 to x1 (both included). */
function RailX(x0, x1, y) { for (local x = x0; x <= x1; x++) GSRail.BuildRailTrack(T(x, y), GSRail.RAILTRACK_NE_SW); }
function RailY(x, y0, y1) { for (local y = y0; y <= y1; y++) GSRail.BuildRailTrack(T(x, y), GSRail.RAILTRACK_NW_SE); }

function BestRail()
{
	/* The rail type most engines have power on. */
	local best = null, n = -1;
	foreach (rt, _ in GSRailTypeList()) {
		local k = 0;
		foreach (e, _ in GSEngineList(GSVehicle.VT_RAIL)) if (!GSEngine.IsWagon(e) && GSEngine.HasPowerOnRail(e, rt)) k++;
		if (k > n) { n = k; best = rt; }
	}
	return best;
}

function Showcase::Bridges()
{
	local road = null;
	foreach (rt, _ in GSRoadTypeList(GSRoad.ROADTRAMTYPES_ROAD)) {
		Item("road type " + rt + " " + GSRoad.GetName(rt));
		if (road == null) road = rt;
	}
	foreach (rt, _ in GSRailTypeList()) Item("rail type " + rt + " " + GSRail.GetName(rt));
	GSRoad.SetCurrentRoadType(road);
	GSRail.SetCurrentRailType(BestRail());
	Item("rail type " + GSRail.GetName(GSRail.GetCurrentRailType()) + ", road type " + GSRoad.GetName(road));
	local i = 0;
	foreach (b, _ in GSBridgeList()) {
		local y = 20 + i * 4;
		local len = min(6, GSBridge.GetMaxLength(b) - 1);
		len = max(len, GSBridge.GetMinLength(b) - 1);
		/* along x: rail at x 20, road at x 45; along y: rail at y 120, road at y 150 */
		RailX(16, 19, y); RailX(20 + len + 1, 20 + len + 4, y);
		if (!GSBridge.BuildBridge(GSVehicle.VT_RAIL, b, T(20, y), T(20 + len, y))) Fail("rail bridge " + b);
		GSRoad.BuildRoad(T(41, y), T(44, y)); GSRoad.BuildRoad(T(45 + len + 1, y), T(45 + len + 4, y));
		if (!GSBridge.BuildBridge(GSVehicle.VT_ROAD, b, T(45, y), T(45 + len, y))) Fail("road bridge " + b);
		GSRoad.BuildRoad(T(44, y), T(45, y)); GSRoad.BuildRoad(T(45 + len, y), T(45 + len + 1, y));
		local x = 20 + i * 4;
		RailY(x, 116, 119); RailY(x, 120 + len + 1, 120 + len + 4);
		if (!GSBridge.BuildBridge(GSVehicle.VT_RAIL, b, T(x, 120), T(x, 120 + len))) Fail("rail bridge y " + b);
		GSRoad.BuildRoad(T(x, 146), T(x, 149)); GSRoad.BuildRoad(T(x, 150 + len + 1), T(x, 150 + len + 4));
		if (!GSBridge.BuildBridge(GSVehicle.VT_ROAD, b, T(x, 150), T(x, 150 + len))) Fail("road bridge y " + b);
		GSRoad.BuildRoad(T(x, 149), T(x, 150)); GSRoad.BuildRoad(T(x, 150 + len), T(x, 150 + len + 1));
		Item("bridge " + b + " " + GSBridge.GetName(b, GSVehicle.VT_RAIL) + " / " + GSBridge.GetName(b, GSVehicle.VT_ROAD) + ", length " + (len + 1) + ", x row " + y + ", y column " + x);
		i++;
	}
	for (local k = 0; k < i; k += 3) {
		Spot("bridge-rail-x-" + k, 23, 20 + k * 4 + 4, 1);
		Spot("bridge-road-x-" + k, 48, 20 + k * 4 + 4, 1);
		Spot("bridge-rail-y-" + k, 20 + k * 4 + 4, 123, 1);
		Spot("bridge-road-y-" + k, 20 + k * 4 + 4, 153, 1);
	}
}

/* Every engine that can be bought, each on its own track with three wagons, so that every wagon is seen as well. */
function Showcase::Trains()
{
	local engines = [], wagons = [];
	foreach (e, _ in GSEngineList(GSVehicle.VT_RAIL)) {
		if (!GSEngine.IsBuildable(e)) continue;
		if (GSEngine.IsWagon(e)) wagons.push(e); else engines.push(e);
	}
	local rails = [BestRail()];
	foreach (rt, _ in GSRailTypeList()) rails.push(rt);
	Item(engines.len() + " engines, " + wagons.len() + " wagons");
	local n = 0, w = 0;
	foreach (e in engines) {
		local rail = null;
		foreach (rt in rails) if (GSEngine.HasPowerOnRail(e, rt)) { rail = rt; break; }
		if (rail == null) { Fail("no track for " + GSEngine.GetName(e)); continue; }
		local bx = 10 + (n / 110) * 34, y = 12 + (n % 110) * 2;
		GSRail.SetCurrentRailType(rail);
		if (!GSRail.BuildRailDepot(T(bx, y), T(bx + 1, y))) { Fail("depot"); n++; continue; }
		RailX(bx + 1, bx + 28, y);
		local v = GSVehicle.BuildVehicle(T(bx, y), e);
		if (!GSVehicle.IsValidVehicle(v)) { Fail("engine " + GSEngine.GetName(e)); n++; continue; }
		local names = "";
		for (local k = 0; k < 3 && wagons.len() > 0; k++) {
			local e2 = wagons[w % wagons.len()]; w++;
			local g = GSVehicle.BuildVehicle(T(bx, y), e2);
			if (!GSVehicle.IsValidVehicle(g)) { Fail("wagon " + GSEngine.GetName(e2)); continue; }
			if (!GSVehicle.MoveWagonChain(g, 0, v, GSVehicle.GetNumWagons(v) - 1)) { Fail("coupling " + GSEngine.GetName(e2) + " to " + GSEngine.GetName(e)); GSVehicle.SellVehicle(g); continue; }
			names += " + " + GSEngine.GetName(e2);
		}
		if (!GSVehicle.StartStopVehicle(v)) Fail("start " + GSEngine.GetName(e) + names);
		Item("train at " + bx + "," + y + ": " + GSEngine.GetName(e) + names);
		n++;
	}
	for (local k = 0; k < n; k += 7) Spot("train-" + k, 10 + (k / 110) * 34 + 14, 12 + (k % 110) * 2 + 7, 1);
}

/* Every kind of track: straight, signals, a crossing, a branch, a slope, a station and a depot. */
function Showcase::RailTypes()
{
	local road = null, i = 0;
	foreach (rt, _ in GSRoadTypeList(GSRoad.ROADTRAMTYPES_ROAD)) if (road == null) road = rt;
	GSRoad.SetCurrentRoadType(road);
	GSRoad.BuildRoad(T(30, 8), T(30, 160));
	foreach (rt, _ in GSRailTypeList()) {
		local y = 12 + i * 6;
		GSRail.SetCurrentRailType(rt);
		GSTile.RaiseTile(T(18, y), GSTile.SLOPE_ELEVATED);
		GSRail.BuildRailDepot(T(11, y), T(12, y));
		RailX(12, 34, y);
		if (!GSRail.BuildRailStation(T(35, y), GSRail.RAILTRACK_NE_SW, 2, 4, GSStation.STATION_NEW)) Fail("station on " + GSRail.GetName(rt));
		RailX(39, 42, y);
		/* a branch */
		GSRail.BuildRailTrack(T(25, y), GSRail.RAILTRACK_NE_SE); GSRail.BuildRailTrack(T(25, y + 1), GSRail.RAILTRACK_NW_SW); RailX(26, 29, y + 1); RailX(31, 34, y + 1);
		foreach (x in [13, 15, 21, 23]) GSRail.BuildSignal(T(x, y), T(x + 1, y), GSRail.SIGNALTYPE_PBS);
		GSRail.BuildSignal(T(27, y), T(28, y), GSRail.SIGNALTYPE_NORMAL); GSRail.BuildSignal(T(28, y + 1), T(27, y + 1), GSRail.SIGNALTYPE_PBS_ONEWAY);
		Item("track " + rt + " " + GSRail.GetName(rt) + " at y " + y);
		i++;
	}
	for (local k = 0; k < i; k += 2) { Spot("track-" + k, 18, 12 + k * 6 + 3, 1); Spot("track-st-" + k, 32, 12 + k * 6 + 3, 1); }
}

/* Every airport, and every aircraft flying between two of them. */
function Showcase::Airports()
{
	local x = 10, y = 10, high = 0, ports = [];
	for (local t = 0; t < 128; t++) {
		if (!GSAirport.IsValidAirportType(t) || !GSAirport.IsAirportInformationAvailable(t)) continue;
		local w = GSAirport.GetAirportWidth(t), h = GSAirport.GetAirportHeight(t);
		if (x + w > 120) { x = 10; y += high + 4; high = 0; }
		local paid = GSAccounting();
		local down = 0;   // the land is not flat everywhere: a few tiles further it may be
		while (down <= 12 && !GSAirport.BuildAirport(T(x, y + down), t, GSStation.STATION_NEW)) down += 2;
		if (down <= 12) {
			Item("airport " + t + " " + w + "x" + h + " at " + x + "," + (y + down) + " catchment " + GSAirport.GetAirportCoverageRadius(t) + " cost " + paid.GetCosts());
			ports.push([T(x, y + down), t, w * h]); Spot("airport-" + t, x + w / 2, y + down + h / 2, 1);
		} else { Fail("airport " + t + " " + w + "x" + h); down = 0; }
		x += w + 4; high = max(high, h + down);
	}
	local big = []; foreach (p in ports) if (p[2] >= 30) big.push(p);
	if (big.len() < 2) big = ports;
	local n = 0;
	foreach (e, _ in GSEngineList(GSVehicle.VT_AIR)) {
		if (!GSEngine.IsBuildable(e) || big.len() < 2) continue;
		if (GSController.GetSetting("limit") > 0 && n >= GSController.GetSetting("limit")) break;
		local heli = GSEngine.GetPlaneType(e) == GSAirport.PT_HELICOPTER, kind = GSController.GetSetting("kind");
		if ((kind == 1 && heli) || (kind == 2 && !heli)) continue;
		local a = big[n % big.len()], b = big[(n + 1) % big.len()];
		local hangar = GSAirport.GetHangarOfAirport(a[0]);
		local v = GSVehicle.BuildVehicle(hangar, e);
		if (!GSVehicle.IsValidVehicle(v)) { Fail("aircraft " + GSEngine.GetName(e)); continue; }
		GSOrder.AppendOrder(v, a[0], GSOrder.OF_NONE); GSOrder.AppendOrder(v, b[0], GSOrder.OF_NONE);
		GSVehicle.StartStopVehicle(v); Item((heli ? "helicopter " : "plane ") + v + " " + GSEngine.GetName(e)); n++;
		GSController.Sleep(40);
	}
	Item(n + " aircraft");
}

function Showcase::Ships()
{
	/* open water: the first place where 24 x 24 tiles are all water */
	local sx = GSMap.GetMapSizeX(), sy = GSMap.GetMapSizeY(), at = null;
	for (local y = 2; y < sy - 26 && at == null; y += 6) for (local x = 2; x < sx - 26 && at == null; x += 6) {
		local ok = true;
		for (local k = 0; k < 24 && ok; k += 3) for (local l = 0; l < 24 && ok; l += 3) if (!GSTile.IsWaterTile(T(x + k, y + l))) ok = false;
		if (ok) at = [x, y];
	}
	if (at == null) { Fail("no open water"); return; }
	local x = at[0], y = at[1], n = 0;
	if (!GSMarine.BuildWaterDepot(T(x + 10, y + 10), T(x + 11, y + 10))) Fail("ship depot");
	if (!GSMarine.BuildWaterDepot(T(x + 10, y + 14), T(x + 10, y + 15))) Fail("ship depot y");
	foreach (k in [2, 6, 18, 21]) GSMarine.BuildBuoy(T(x + k, y + 4));
	foreach (e, _ in GSEngineList(GSVehicle.VT_WATER)) {
		if (!GSEngine.IsBuildable(e)) continue;
		local v = GSVehicle.BuildVehicle(T(x + 10, y + 10), e);
		if (!GSVehicle.IsValidVehicle(v)) { Fail("ship " + GSEngine.GetName(e)); continue; }
		GSOrder.AppendOrder(v, T(x + (n % 2 ? 2 : 18), y + 4), GSOrder.OF_NONE); GSOrder.AppendOrder(v, T(x + (n % 2 ? 21 : 6), y + 4), GSOrder.OF_NONE);
		GSVehicle.StartStopVehicle(v); Item("ship " + GSEngine.GetName(e)); n++;
		GSController.Sleep(60);
	}
	Item(n + " ships at " + x + "," + y);
	Spot("ships-depot", x + 11, y + 11, 1); Spot("ships-a", x + 6, y + 4, 1); Spot("ships-b", x + 18, y + 4, 1);
	local docks = 0;
	for (local ty = 3; ty < sy - 3 && docks < 6; ty++) for (local tx = 3; tx < sx - 3 && docks < 6; tx++) {
		if (!GSTile.IsCoastTile(T(tx, ty))) continue;
		if (GSMarine.BuildDock(T(tx, ty), GSStation.STATION_NEW)) { docks++; Item("dock at " + tx + "," + ty); Spot("dock-" + docks, tx, ty, 1); tx += 25; }
	}
	if (docks == 0) Fail("no dock");
}

/* Every kind of road and tram track, with a stop, a depot, a bend and a slope, and every vehicle on one of them. */
function Showcase::Roads()
{
	local i = 0, streets = [];
	foreach (kind in [GSRoad.ROADTRAMTYPES_ROAD, GSRoad.ROADTRAMTYPES_TRAM]) foreach (rt, _ in GSRoadTypeList(kind)) {
		local y = 12 + i * 5;
		GSRoad.SetCurrentRoadType(rt);
		GSTile.RaiseTile(T(40, y), GSTile.SLOPE_ELEVATED);
		if (!GSRoad.BuildRoad(T(12, y), T(60, y))) Fail("road " + GSRoad.GetName(rt));
		GSRoad.BuildRoad(T(24, y), T(24, y + 2)); GSRoad.BuildRoad(T(24, y + 2), T(30, y + 2)); GSRoad.BuildRoad(T(30, y), T(30, y + 2));
		local depot = GSRoad.BuildRoadDepot(T(11, y), T(12, y));
		if (depot) GSRoad.BuildRoad(T(11, y), T(12, y)); else Fail("road depot " + GSRoad.GetName(rt));
		GSRoad.BuildDriveThroughRoadStation(T(18, y), T(19, y), GSRoad.ROADVEHTYPE_BUS, GSStation.STATION_NEW);
		GSRoad.BuildDriveThroughRoadStation(T(34, y), T(35, y), GSRoad.ROADVEHTYPE_TRUCK, GSStation.STATION_NEW);
		Item((kind == GSRoad.ROADTRAMTYPES_TRAM ? "tram track " : "road ") + rt + " " + GSRoad.GetName(rt) + " at y " + y);
		if (depot) streets.push([rt, T(11, y)]);
		i++;
	}
	local n = 0;
	foreach (e, _ in GSEngineList(GSVehicle.VT_ROAD)) {
		if (!GSEngine.IsBuildable(e)) continue;
		local done = false;
		for (local k = 0; k < streets.len() && !done; k++) {
			local s = streets[(n + k) % streets.len()];
			if (!GSEngine.HasPowerOnRoad(e, s[0])) continue;
			local v = GSVehicle.BuildVehicle(s[1], e);
			if (!GSVehicle.IsValidVehicle(v)) { Fail("road vehicle " + GSEngine.GetName(e)); break; }
			GSVehicle.StartStopVehicle(v); Item("road vehicle " + GSEngine.GetName(e) + " on " + GSRoad.GetName(s[0])); done = true;
		}
		if (!done) Fail("no road for " + GSEngine.GetName(e));
		n++;
	}
	Item(n + " road vehicles");
	for (local k = 0; k < i; k += 3) { Spot("road-" + k, 20, 12 + k * 5 + 5, 1); Spot("road-b-" + k, 36, 12 + k * 5 + 5, 1); }
}

function OpenWater(size)
{
	local sx = GSMap.GetMapSizeX(), sy = GSMap.GetMapSizeY();
	for (local y = 2; y < sy - size - 2; y += 4) for (local x = 2; x < sx - size - 2; x += 4) {
		local ok = true;
		for (local k = 0; k <= size && ok; k += 3) for (local l = 0; l <= size && ok; l += 3) if (!GSTile.IsWaterTile(T(x + k, y + l))) ok = false;
		if (ok) return [x, y];
	}
	return null;
}

function Showcase::Objects()
{
	local x = 8, y = 8, n = 0, sea = OpenWater(40), wx = 0, wy = 0;
	if (sea != null) Item("open water at " + sea[0] + "," + sea[1]);
	foreach (o, _ in GSObjectTypeList()) {
		if (y > 245) break;
		local ok = false;
		for (local k = 0; k < 12 && !ok && y < 246; k++) {
			ok = GSObjectType.BuildObject(o, 0, T(x, y));
			if (ok) { n++; Item("object " + o + " " + GSObjectType.GetName(o) + " at " + x + "," + y); }
			else if (GSError.GetLastErrorString() == "ERR_MARINE_MUST_BE_BUILT_ON_WATER") break;
			x += 6; if (x > 246) { x = 8; y += 7; }
		}
		if (!ok && sea != null && wy < 38) {
			ok = GSObjectType.BuildObject(o, 0, T(sea[0] + 2 + wx, sea[1] + 2 + wy));
			if (ok) { n++; Item("object " + o + " " + GSObjectType.GetName(o) + " on water at " + (sea[0] + 2 + wx) + "," + (sea[1] + 2 + wy)); wx += 6; if (wx > 36) { wx = 0; wy += 6; } }
		}
		if (!ok) Fail("object " + o + " " + GSObjectType.GetName(o));
	}
	Item(n + " objects");
	if (sea != null) for (local py = 6; py < 40; py += 12) for (local px = 8; px < 42; px += 14) Spot("objects-sea-" + px + "-" + py, sea[0] + px, sea[1] + py, 1);
	for (local py = 12; py < y + 7; py += 14) for (local px = 16; px < 246; px += 18) if (py < y || px < x) Spot("objects-" + px + "-" + py, px, py, 1);
}

function Showcase::Industries()
{
	local x = 10, y = 10, n = 0;
	for (local k = 0; k < 30; k++) if (GSTown.FoundTown(T(200 + k % 6, 200 + k / 6), GSTown.TOWN_SIZE_LARGE, true, GSTown.ROAD_LAYOUT_BETTER_ROADS, null)) break;
	foreach (t, _ in GSTownList()) for (local k = 0; k < 6; k++) GSTown.ExpandTown(t, 40);
	foreach (t, _ in GSIndustryTypeList()) {
		local ok = false;
		for (local k = 0; k < 64 && !ok; k++) ok = GSIndustryType.BuildIndustry(t, T(x + k % 8, y + k / 8));
		if (!ok) for (local k = 0; k < 2500 && !ok; k++) {
			local tx = 175 + k % 50, ty = 175 + k / 50;
			ok = GSIndustryType.BuildIndustry(t, T(tx, ty));
			if (ok) { n++; Item("industry " + GSIndustryType.GetName(t) + " in the town at " + tx + "," + ty); Spot("industry-" + n, tx + 1, ty + 1, 1); }
			if (ok) { ok = null; break; }
		}
		if (ok == null) continue;
		if (ok) { n++; Item("industry " + GSIndustryType.GetName(t) + " at " + x + "," + y); Spot("industry-" + n, x + 5, y + 5, 1); x += 18; if (x > 230) { x = 10; y += 18; } }
		else Fail("industry " + GSIndustryType.GetName(t));
	}
	Item(n + " industries");
}

function Showcase::Towns()
{
	local places = [[60, 60, GSTown.ROAD_LAYOUT_3x3], [180, 60, GSTown.ROAD_LAYOUT_BETTER_ROADS], [60, 180, GSTown.ROAD_LAYOUT_2x2], [180, 180, GSTown.ROAD_LAYOUT_RANDOM]];
	foreach (i, p in places) {
		local ok = false;
		for (local k = 0; k < 40 && !ok; k++) ok = GSTown.FoundTown(T(p[0] + k % 7, p[1] + k / 7), GSTown.TOWN_SIZE_LARGE, true, p[2], null);
		if (!ok) { Fail("town " + i); continue; }
	}
	GSController.Sleep(10);
	foreach (t, _ in GSTownList()) {
		if (GSTown.GetPopulation(t) < 700) continue;
		for (local k = 0; k < 12; k++) GSTown.ExpandTown(t, 40);
		local at = GSTown.GetLocation(t), x = GSMap.GetTileX(at), y = GSMap.GetTileY(at);
		Item("town " + GSTown.GetName(t) + " " + GSTown.GetPopulation(t) + " at " + x + "," + y);
		Spot("town-" + t + "-centre", x, y, 0); Spot("town-" + t + "-wide", x, y, 1); Spot("town-" + t + "-east", x - 9, y + 3, 1); Spot("town-" + t + "-south", x + 9, y + 5, 1);
	}
}

/* Road works on streets of which only the tram track is left. Such a tile must not get a type of road without any road on it: clearing it would then end the game for everybody. */
function Showcase::RoadWorks()
{
	local town = null, tiles = [];
	for (local k = 0; k < 40 && !GSTown.FoundTown(T(100 + k % 7, 100 + k / 7), GSTown.TOWN_SIZE_LARGE, true, GSTown.ROAD_LAYOUT_3x3, null); k++);
	GSController.Sleep(10);
	foreach (t, _ in GSTownList()) if (town == null || GSTown.GetPopulation(t) > GSTown.GetPopulation(town)) town = t;
	for (local k = 0; k < 6; k++) GSTown.ExpandTown(town, 40);
	local at = GSTown.GetLocation(town), cx = GSMap.GetTileX(at), cy = GSMap.GetTileY(at);
	local tram = GSRoadTypeList(GSRoad.ROADTRAMTYPES_TRAM).Begin(), road = GSRoadTypeList(GSRoad.ROADTRAMTYPES_ROAD).Begin();
	{
		local mode = GSCompanyMode(this.c);
		for (local y = cy - 7; y <= cy + 7; y++) for (local x = cx - 7; x <= cx + 7; x += 2) {
			if (!GSRoad.IsRoadTile(T(x, y)) || !GSRoad.IsRoadTile(T(x + 1, y))) continue;
			GSRoad.SetCurrentRoadType(tram); if (!GSRoad.BuildRoadFull(T(x, y), T(x + 1, y))) continue;
			GSRoad.SetCurrentRoadType(road); GSRoad.RemoveRoadFull(T(x, y), T(x + 1, y));
			foreach (t in [T(x, y), T(x + 1, y)]) if (GSRoad.HasRoadTramType(t, GSRoad.ROADTRAMTYPES_TRAM) && !GSRoad.HasRoadTramType(t, GSRoad.ROADTRAMTYPES_ROAD)) tiles.push(t);
		}
	}
	if (tiles.len() == 0) Fail("road works: no tile with nothing but tram track"); else Item("road works: " + tiles.len() + " tiles of " + GSTown.GetName(town) + " with nothing but tram track");
	for (local month = 0; month < 7; month++) {
		{ local mode = GSCompanyMode(this.c); this.Money(); GSTown.PerformTownAction(town, GSTown.TOWN_ACTION_ROAD_REBUILD); }
		GSController.Sleep(74 * 30);
	}
	/* HasRoadType asks for the type that the tile names, HasRoadTramType for pieces of road. */
	local wrong = 0, bare = 0, mode = GSCompanyMode(this.c);
	foreach (t in tiles) { local named = false; foreach (rt, _ in GSRoadTypeList(GSRoad.ROADTRAMTYPES_ROAD)) if (GSRoad.HasRoadType(t, rt)) named = true; if (named && !GSRoad.HasRoadTramType(t, GSRoad.ROADTRAMTYPES_ROAD)) wrong++; }
	if (wrong > 0) Fail("road works: " + wrong + " tiles have a type of road, but no road"); else Item("road works: no tile has a type of road without a road");
	/* Even such a tile, from an older saved game, has to be bare afterwards: half of them by the tool for tram track, half by dynamite. Where road works go on it takes up to 55 days more. */
	for (local day = 0; day < 110; day++) {
		foreach (i, t in tiles) { if (GSTile.IsBuildable(t)) continue; GSRoad.SetCurrentRoadType(tram); if (i % 2 == 0) { GSRoad.RemoveRoadFull(t, t + 1); GSRoad.RemoveRoadFull(t, t - 1); } else GSTile.DemolishTile(t); }
		GSController.Sleep(74);
	}
	foreach (t in tiles) if (GSTile.IsBuildable(t)) bare++;
	if (bare < tiles.len()) Fail("road works: only " + bare + " tiles are bare"); else Item("road works: all " + bare + " tiles are bare");
}

/* Lines that only depots join: two back to back, or up to five in a row, with a station on either side. Without vehicle.drive_through_train_depot no train gets to the other station.
 * One line with one train for every engine, and rings with signals, three pairs of depots side by side and five trains one behind the other. */
function Showcase::Train(depot, e, wagons, first, stops)
{
	local v = GSVehicle.BuildVehicle(depot, e);
	if (!GSVehicle.IsValidVehicle(v)) return null;
	for (local k = 0, tried = 0; k < 3 && tried < 12 && wagons.len() > 0; tried++) {
		local g = GSVehicle.BuildVehicle(depot, wagons[(first + tried) % wagons.len()]);
		if (!GSVehicle.IsValidVehicle(g)) continue;
		if (GSVehicle.MoveWagonChain(g, 0, v, GSVehicle.GetNumWagons(v) - 1)) k++; else GSVehicle.SellVehicle(g);
	}
	foreach (s in stops) if (!GSOrder.AppendOrder(v, s[0], s[1])) Fail("order for " + GSEngine.GetName(e));
	if (GSVehicle.StartStopVehicle(v)) return v;
	GSVehicle.SellWagonChain(v, 0); return null;      // only the half of a train that needs the other one
}

/* Is all of this land flat and free? */
function Clear(x0, y0, x1, y1)
{
	for (local y = y0; y <= y1; y++) for (local x = x0; x <= x1; x++) if (!GSTile.IsBuildable(T(x, y)) || GSTile.GetSlope(T(x, y)) != GSTile.SLOPE_FLAT) return false;
	return true;
}

/* Counts how often trains come out on the other side, by the game's own calendar: a script sleeps on while the game stands still for a player who joins. */
function Showcase::Through(lines, days)
{
	local from = GSDate.GetCurrentDate(), all = 0, through = 0;
	foreach (l in lines) l.passes = 0;
	while (GSDate.GetCurrentDate() < from + days) {
		foreach (l in lines) {
			if (!GSVehicle.IsValidVehicle(l.v)) continue;
			local at = GSVehicle.GetLocation(l.v), x = GSMap.GetTileX(at), side = x < l.a ? 1 : x > l.b ? 2 : 0;
			if (side == 0 || side == l.side || GSMap.GetTileY(at) > l.y) continue;
			if (l.side != 0 && !(l.ring && side == 1)) l.passes++;
			l.side = side;
		}
		GSController.Sleep(15);
	}
	foreach (l in lines) { all += l.passes; if (l.passes > 0) through++; }
	Item("through the depots: " + through + " of " + lines.len() + " trains, " + all + " times in " + days + " days, until " + GSDate.GetYear(GSDate.GetCurrentDate()) + "-" + GSDate.GetMonth(GSDate.GetCurrentDate()));
}

/* In a loaded game, such as one over the network: builds nothing and goes on counting. */
function Showcase::DoublesAgain()
{
	local lines = [];
	foreach (v, _ in GSVehicleList()) {
		local n = GSOrder.GetOrderCount(v), a = n > 1 ? GSOrder.GetOrderDestination(v, 1) : GSMap.TILE_INVALID; if (!GSMap.IsValidTile(a)) continue;
		lines.push({v = v, a = GSMap.GetTileX(a), b = n == 4 ? GSMap.GetTileX(GSOrder.GetOrderDestination(v, 3)) : GSMap.GetTileX(a) + 1, y = GSMap.GetTileY(a) + 2, ring = n != 4, side = 0, passes = 0, name = GSVehicle.GetName(v)});
	}
	Item(lines.len() + " trains from before");
	while (lines.len() > 0) this.Through(lines, 60);
}

function Showcase::Doubles()
{
	if (GSVehicleList().Count() > 0) return this.DoublesAgain();
	local engines = [], wagons = [], rails = [BestRail()], lines = [], n = 0, go = GSOrder.OF_NONE, places = [], halves = 0;
	for (local y = 8; y < 110; y += 2) for (local x = 6; x < 225; x += 24) places.push([x, y]);
	foreach (e, _ in GSEngineList(GSVehicle.VT_RAIL)) if (GSEngine.IsBuildable(e)) { if (GSEngine.IsWagon(e)) wagons.push(e); else engines.push(e); }
	foreach (rt, _ in GSRailTypeList()) rails.push(rt);
	foreach (e in engines) {
		local rail = null; foreach (rt in rails) if (GSEngine.HasPowerOnRail(e, rt)) { rail = rt; break; }
		if (rail == null) continue;
		GSRail.SetCurrentRailType(rail);
		while (places.len() > 0 && !Clear(places[0][0], places[0][1], places[0][0] + 22, places[0][1])) places.remove(0);
		if (places.len() == 0) { Fail("no room for " + GSEngine.GetName(e)); continue; }
		local x = places[0][0], y = places[0][1], more = n % 4, a = x + 9, b = a + 1 + more; n++; places.remove(0);      // a and b: the first and the last depot
		RailX(x + 4, a - 1, y); RailX(b + 1, b + 5, y);
		local ok = GSRail.BuildRailDepot(T(a, y), T(a - 1, y)) && GSRail.BuildRailDepot(T(b, y), T(b + 1, y));
		for (local k = 1; k <= more; k++) ok = GSRail.BuildRailDepot(T(a + k, y), T(a + k + ((n / 4) % 2 == 0 ? -1 : 1), y)) && ok;
		ok = GSRail.BuildRailStation(T(x, y), GSRail.RAILTRACK_NE_SW, 1, 4, GSStation.STATION_NEW) && GSRail.BuildRailStation(T(b + 6, y), GSRail.RAILTRACK_NE_SW, 1, 4, GSStation.STATION_NEW) && ok;
		if (!ok) { Fail("line " + n); continue; }
		local v = this.Train(T(a, y), e, wagons, n * 3, [[T(x, y), go], [T(a, y), go], [T(b + 6, y), go], [T(b, y), go]]);
		if (v == null) { halves++; continue; }
		lines.push({v = v, a = a, b = b, y = y, ring = false, side = 0, passes = 0, name = GSEngine.GetName(e) + " on " + GSRail.GetName(rail) + ", " + (more + 2) + " depots"});
	}
	Item(lines.len() + " lines with one train each; " + halves + " engines do not go alone");
	GSRail.SetCurrentRailType(rails[0]);
	local strong = []; foreach (e in engines) if (GSEngine.HasPowerOnRail(e, rails[0])) strong.push(e);
	local S = GSRail.SIGNALTYPE_PBS_ONEWAY, first = places.len() > 0 ? places[0][1] + 4 : 114, rings = 0;
	for (local y0 = first; y0 + 9 < 246 && rings < 12; y0 += 2) for (local x0 = 4; x0 < 190 && rings < 12; x0 += 6) {
		/* driven along y0 with x, back along y1 */
		local x1 = x0 + 56, y1 = y0 + 8; if (!Clear(x0, y0, x1, y0 + 2) || !Clear(x0, y1, x1, y1) || !Clear(x0, y0, x0, y1) || !Clear(x1, y0, x1, y1)) continue;
		local xb = x0 + 14, xd = xb + 12, xm = xd + 10, xs = x0 + 24; rings++;
		RailX(x0 + 1, xd - 1, y0); RailX(xd + 2, x1 - 1, y0); RailX(x0 + 1, x1 - 1, y1); RailY(x0, y0 + 1, y1 - 1); RailY(x1, y0 + 1, y1 - 1);
		GSRail.BuildRailTrack(T(x0, y0), GSRail.RAILTRACK_SW_SE); GSRail.BuildRailTrack(T(x1, y0), GSRail.RAILTRACK_NE_SE); GSRail.BuildRailTrack(T(x1, y1), GSRail.RAILTRACK_NW_NE); GSRail.BuildRailTrack(T(x0, y1), GSRail.RAILTRACK_NW_SW);
		foreach (r in [0, 1]) {
			local p = xb + 3 * r, q = xm + 3 * (1 - r), y = y0 + r;
			GSRail.BuildRailTrack(T(p, y), GSRail.RAILTRACK_NE_SE); GSRail.BuildRailTrack(T(p, y + 1), GSRail.RAILTRACK_NW_SW); RailX(p + 1, xd - 1, y + 1);
			RailX(xd + 2, q - 1, y + 1); GSRail.BuildRailTrack(T(q, y + 1), GSRail.RAILTRACK_NW_NE); GSRail.BuildRailTrack(T(q, y), GSRail.RAILTRACK_SW_SE);
		}
		foreach (r in [0, 1, 2]) {
			if (!GSRail.BuildRailDepot(T(xd, y0 + r), T(xd - 1, y0 + r)) || !GSRail.BuildRailDepot(T(xd + 1, y0 + r), T(xd + 2, y0 + r))) Fail("depots of ring " + rings);
			GSRail.BuildSignal(T(xd + 7, y0 + r), T(xd + 7 - 1, y0 + r), S);
		}
		GSRail.BuildSignal(T(xb - 2, y0), T(xb - 2 - 1, y0), S);
		for (local x = xm + 10; x < x1 - 2; x += 7) GSRail.BuildSignal(T(x, y0), T(x - 1, y0), S);
		if (!GSRail.BuildRailStation(T(xs, y1), GSRail.RAILTRACK_NE_SW, 1, 5, GSStation.STATION_NEW)) Fail("station of ring " + rings);
		for (local x = x1 - 3; x > x0 + 3; x -= 7) if (x > xs + 6 || x < xs - 3) GSRail.BuildSignal(T(x, y1), T(x + 1, y1), S);
		GSRail.BuildSignal(T(xs + 5, y1), T(xs + 5 + 1, y1), S); GSRail.BuildSignal(T(xs - 1, y1), T(xs - 1 + 1, y1), S);
		for (local k = 0; k < 5; k++) {
			local e = strong[(rings * 5 + k) % strong.len()], d = T(xd, y0 + k % 3), v = this.Train(d, e, wagons, rings * 15 + k * 3, [[T(xs, y1), go], [d, k < 3 ? go : GSOrder.OF_GOTO_NEAREST_DEPOT]]);
			if (v != null) lines.push({v = v, a = xd, b = xd + 1, y = y0 + 2, ring = true, side = 0, passes = 0, name = GSEngine.GetName(e) + " in ring " + rings});
		}
		Spot("ring-" + rings, xd, y0 + 2, 0);
	}
	Item(rings + " rings with up to five trains each");
	this.Through(lines, 110);
	foreach (l in lines) if (l.passes == 0) Fail("never through: " + l.name);
}

/* Builds nothing: leads to the largest towns, the highest hill and an industry of a normally made map. */
function Showcase::Tour()
{
	local towns = GSTownList(), n = 0;
	towns.Valuate(GSTown.GetPopulation); towns.Sort(GSList.SORT_BY_VALUE, false);
	Item(towns.Count() + " towns");
	foreach (t, pop in towns) {
		local at = GSTown.GetLocation(t); Item("town " + GSTown.GetName(t) + " " + pop);
		Spot("tour-town-" + n + "-near", GSMap.GetTileX(at), GSMap.GetTileY(at), 0); Spot("tour-town-" + n, GSMap.GetTileX(at), GSMap.GetTileY(at), 1); Spot("tour-land-" + n, GSMap.GetTileX(at), GSMap.GetTileY(at), 2);
		if (++n == 3) break;
	}
	local best = 0, bx = 0, by = 0, sx = GSMap.GetMapSizeX(), sy = GSMap.GetMapSizeY();
	for (local y = 4; y < sy - 4; y += 5) for (local x = 4; x < sx - 4; x += 5) { local h = GSTile.GetMaxHeight(T(x, y)); if (h > best) { best = h; bx = x; by = y; } }
	Item("highest " + best + " at " + bx + "," + by); Spot("tour-hill", bx, by, 2);
	n = 0;
	foreach (i, _ in GSIndustryList()) { local at = GSIndustry.GetLocation(i); Item("industry " + GSIndustry.GetName(i)); if (n < 2) Spot("tour-industry-" + n, GSMap.GetTileX(at), GSMap.GetTileY(at), 1); n++; }
}

function Showcase::Start()
{
	GSController.SetCommandDelay(1);
	GSController.Sleep(160); // two days: the company and its engines are set up by then
	this.c = GSCompany.ResolveCompanyID(GSCompany.COMPANY_FIRST);
	for (local i = 0; i < 20 && this.c == GSCompany.COMPANY_INVALID; i++) {
		foreach (n in [0, 1, 2, 3]) if (GSCompany.ResolveCompanyID(n) != GSCompany.COMPANY_INVALID) this.c = n;
		GSController.Sleep(20);
	}
	GSLog.Info("ITEM company " + this.c);
	this.Money();
	local s = GSController.GetSetting("section");
	if (s != 5 && s != 8 && s != 10) {
		/* As the map's own act, not a company's, levelling has no limit. Strips, because a town may block one. */
		local sx = GSMap.GetMapSizeX(), sy = GSMap.GetMapSizeY();
		for (local y = 3; y < sy - 4; y += 8) for (local x = 3; x < sx - 4; x += 32) GSTile.LevelTiles(T(3, 3), T(min(x + 31, sx - 4), min(y + 7, sy - 4)));
	}
	{
		local mode = GSCompanyMode(this.c);
		switch (s) {
			case 1: this.Bridges(); break;
			case 2: this.Trains(); break;
			case 3: this.RailTypes(); break;
			case 4: this.Airports(); break;
			case 5: this.Ships(); break;
			case 7: this.Roads(); break;
			case 8: this.Objects(); break;
			case 12: this.Doubles(); break;
		}
	}
	if (s == 6) this.Industries(); // these two are the map's own acts, not a company's
	if (s == 9) this.Towns();
	if (s == 10) this.Tour();
	if (s == 11) this.RoadWorks();
	GSLog.Info("DONE");
	local crashed = 0;
	while (true) {
		GSController.Sleep(100);
		while (GSEventController.IsEventWaiting()) {
			local ev = GSEventController.GetNextEvent();
			if (ev.GetEventType() != GSEvent.ET_VEHICLE_CRASHED) continue;
			local c = GSEventVehicleCrashed.Convert(ev); crashed++;
			GSLog.Info("CRASH " + crashed + " reason " + c.GetCrashReason() + " vehicle " + c.GetVehicleID() + " year " + GSDate.GetYear(GSDate.GetCurrentDate()));
		}
	}
}
