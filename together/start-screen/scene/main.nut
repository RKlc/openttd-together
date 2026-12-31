/* The world behind the main menu. The tile (64, 64) is the middle of the picture; x grows to the lower left, y to the lower right, and a screen of 1920 x 1080 shows
 * about 30 tiles to each side. The menu hides the middle, so everything that moves passes to the left and to the right of it. */
class StartScreen extends GSController {
	c = null;       // the company that builds
	town = null;    // the city
	views = [[64, 64], [79, 60], [71, 78], [52, 57]];
	function Start();
}

C <- 64;            // the middle of the city
R <- 19;            // the outer railway ring runs this far from it, the inner one a tile nearer
A <- 12;            // the trams go this far along the avenues
B <- 4;             // and come back so many tiles beside them, round a row of blocks

function T(x, y) { return GSMap.GetTileIndex(x, y); }
function Say(s) { GSLog.Info(s); }
function Try(ok, what) { if (!ok) GSLog.Info("FAIL " + what + ": " + GSError.GetLastErrorString()); return ok; }

/* The engine whose name holds the text. */
function Engine(type, text)
{
	foreach (e, _ in GSEngineList(type)) if (GSEngine.IsBuildable(e) && GSEngine.GetName(e).find(text) != null) return e;
	Say("FAIL no engine " + text); return null;
}

/* ---- the ground: as high as the middle of the city. Whatever does not become so is told, for no train is to go up and down. */
function Level(x0, y0, x1, y1)
{
	local want = GSTile.GetCornerHeight(T(C, C), GSTile.CORNER_N), left = [];
	for (local x = x0; x <= x1; x++) for (local y = y0; y <= y1; y++) {
		local t = T(x, y), tree = GSTile.HasTreeOnTile(t);
		for (local k = 0; k < 4 && GSTile.GetCornerHeight(t, GSTile.CORNER_N) < want; k++) if (!GSTile.RaiseTile(t, GSTile.SLOPE_N)) break;
		for (local k = 0; k < 4 && GSTile.GetCornerHeight(t, GSTile.CORNER_N) > want; k++) if (!GSTile.LowerTile(t, GSTile.SLOPE_N)) break;
		if (GSTile.GetCornerHeight(t, GSTile.CORNER_N) != want) left.push(x + "," + y + " (" + GSError.GetLastErrorString() + ")");
		if (tree && !GSTile.HasTreeOnTile(t) && GSTile.IsBuildable(t)) GSTile.PlantTree(t);
	}
	if (left.len() > 0) { local l = ""; foreach (k, q in left) if (k < 6) l += " " + q; Say("FAIL " + left.len() + " corners are not level:" + l); }
	return left.len() == 0;
}

/* ---- the city and its streets: a street every fourth tile, two avenues for the trams, and bridges over the railway to the road outside */
function Road(name)
{
	foreach (rt, _ in GSRoadTypeList(GSRoad.ROADTRAMTYPES_ROAD)) if (GSRoad.GetName(rt).find(name) != null) { GSRoad.SetCurrentRoadType(rt); return; }
	Say("FAIL no road " + name);
}
function StartScreen::City()
{
	for (local x = C - 17; x <= C + 17; x++) for (local y = C - 17; y <= C + 17; y++) if (GSTile.HasTreeOnTile(T(x, y))) GSTile.DemolishTile(T(x, y));
	Try(GSTown.FoundTown(T(C, C), GSTown.TOWN_SIZE_LARGE, true, GSTown.ROAD_LAYOUT_3x3, null), "city"); GSController.Sleep(5);
	foreach (t, _ in GSTownList()) if (GSMap.DistanceMax(GSTown.GetLocation(t), T(C, C)) < 5) this.town = t;
	/* It was founded large and has laid its own streets. The two avenues go all the way through, and the others are closed where they have gaps. */
	for (local k = -16; k <= 16; k += 4) {
		local far = k == 0 ? 16 : 16 - abs(k) / 4 * 2; Road(k == 0 ? "[EL] 1. class road - city" : "2. class road - city");
		GSRoad.BuildRoad(T(C - far, C + k), T(C + far, C + k)); GSRoad.BuildRoad(T(C + k, C - far), T(C + k, C + far));
	}
	Road("2. class road - city"); GSRoad.BuildRoad(T(C + 12, C), T(C + 12, C + 16)); GSRoad.BuildRoad(T(C, C - 8), T(C + 16, C - 8));      // to the bridges
	/* the way out, over the railway */
	Road("1. class road - countryside"); local bridge = null, far = C + R + 4;
	foreach (b, _ in GSBridgeList_Length(4)) bridge = b;
	GSRoad.BuildRoad(T(C + 12, C + 16), T(C + 12, C + 17)); GSRoad.BuildRoad(T(C + 16, C - 8), T(C + 17, C - 8));
	Try(GSBridge.BuildBridge(GSVehicle.VT_ROAD, bridge, T(C + 12, C + R - 2), T(C + 12, C + R + 1)), "bridge right"); Try(GSBridge.BuildBridge(GSVehicle.VT_ROAD, bridge, T(C + R - 2, C - 8), T(C + R + 1, C - 8)), "bridge left");
	GSRoad.BuildRoad(T(C + 12, C + 16), T(C + 12, C + 17)); GSRoad.BuildRoad(T(C + 16, C - 8), T(C + 17, C - 8)); GSRoad.BuildRoad(T(C + 12, C + R + 1), T(C + 12, far)); GSRoad.BuildRoad(T(C + R + 1, C - 8), T(far, C - 8));
	Try(GSRoad.BuildRoad(T(C - 34, far), T(far, far)), "road right"); Try(GSRoad.BuildRoad(T(far, C - 34), T(far, far)), "road left");
}

function StartScreen::Grow(times) { for (local k = 0; k < times; k++) { GSTown.ExpandTown(this.town, 40); GSController.Sleep(1); } Say("the city has " + GSTown.GetPopulation(this.town) + " people in " + GSTown.GetHouseCount(this.town) + " houses"); }

/* Trucks on the road outside. */
function StartScreen::Trucks()
{
	Road("1. class road - countryside"); local far = C + R + 4, ends = [T(C - 30, far), T(far, C - 30)], depot = T(C - 32, far + 1), n = 0;
	foreach (i, e in ends) Try(GSRoad.BuildDriveThroughRoadStation(e, i == 0 ? T(C - 29, far) : T(far, C - 29), GSRoad.ROADVEHTYPE_TRUCK, GSStation.STATION_NEW), "truck stop");
	if (GSTile.HasTreeOnTile(depot)) GSTile.DemolishTile(depot); if (!Try(GSRoad.BuildRoadDepot(depot, T(C - 32, far)), "truck depot")) return; GSRoad.BuildRoad(depot, T(C - 32, far));
	foreach (name in ["Semi Truck (DHL)", "Semi Truck (Ikea)", "(Maersk Container)", "(Shell Fuel", "(Hapag-Lloyd", "Semi Truck (FedEx)", "(Coal Dumper)", "(Evergreen", "(Mc Donalds)", "Semi Truck (Ferrari)"]) {
		local e = Engine(GSVehicle.VT_ROAD, name); if (e == null) continue; local v = GSVehicle.BuildVehicle(depot, e); if (!Try(GSVehicle.IsValidVehicle(v), "truck " + name)) continue;
		GSOrder.AppendOrder(v, ends[1], GSOrder.OF_NONE); GSOrder.AppendOrder(v, ends[0], GSOrder.OF_NONE); GSVehicle.StartStopVehicle(v); GSController.Sleep(70);
	}
}

function StartScreen::Trams()
{
	local cars = []; foreach (n in ["koda 13T/14T", "VarioLF - Double", "Tatra KT8D5", "Tatra T3 - Double", "koda 03T"]) { local e = Engine(GSVehicle.VT_ROAD, n); if (e != null) cars.push(e); }
	local tram = null, most = 0;             // the kind of track on which most of them run
	foreach (rt, _ in GSRoadTypeList(GSRoad.ROADTRAMTYPES_TRAM)) { local k = 0; foreach (e in cars) if (GSEngine.HasPowerOnRoad(e, rt)) k++; if (k > most) { tram = rt; most = k; } }
	local run = []; foreach (e in cars) if (GSEngine.HasPowerOnRoad(e, tram)) run.push(e); cars = run; Say(cars.len() + " kinds of trams on " + GSRoad.GetName(tram));
	GSRoad.SetCurrentRoadType(tram);
	/* Each line goes out along an avenue and comes back one row of blocks nearer to the viewer, always the same way round, so that no tram ever turns in a street. */
	foreach (q in [[-A, 0, A, 0], [-A, B, A, B], [-A, 0, -A, B], [A, 0, A, B]]) {
		if (!GSRoad.BuildRoad(T(C + q[0], C + q[1]), T(C + q[2], C + q[3])) && GSError.GetLastError() != GSError.ERR_ALREADY_BUILT) Say("FAIL tram x " + q[1] + ": " + GSError.GetLastErrorString());
		if (!GSRoad.BuildRoad(T(C + q[1], C + q[0]), T(C + q[3], C + q[2])) && GSError.GetLastError() != GSError.ERR_ALREADY_BUILT) Say("FAIL tram y " + q[1] + ": " + GSError.GetLastErrorString());
	}
	local lines = [[], []];
	foreach (s in [[-6, 0], [6, 0], [6, B], [-6, B]]) {
		if (GSRoad.IsDriveThroughRoadStationTile(T(C + s[0], C + s[1])) || Try(GSRoad.BuildDriveThroughRoadStation(T(C + s[0], C + s[1]), T(C + s[0] + 1, C + s[1]), GSRoad.ROADVEHTYPE_BUS, GSStation.STATION_NEW), "tram stop x " + s[0] + "," + s[1])) lines[0].push(T(C + s[0], C + s[1]));
		if (GSRoad.IsDriveThroughRoadStationTile(T(C + s[1], C + s[0])) || Try(GSRoad.BuildDriveThroughRoadStation(T(C + s[1], C + s[0]), T(C + s[1], C + s[0] + 1), GSRoad.ROADVEHTYPE_BUS, GSStation.STATION_NEW), "tram stop y " + s[0] + "," + s[1])) lines[1].push(T(C + s[1], C + s[0]));
	}
	/* The depots stand at the ends of the avenues. They and the track to them go when the last tram is out: no tram is to end up there. */
	local depots = [[T(C + 16, C + 1), T(C + 16, C), T(C + A, C), 2], [T(C + 1, C - 16), T(C, C - 16), T(C, C - A), 0]], last = [null, null];
	foreach (i, d in depots) {
		GSTile.DemolishTile(d[0]); GSRoad.BuildRoad(d[1], d[2]); if (!Try(GSRoad.BuildRoadDepot(d[0], d[1]), "tram depot")) continue;
		GSRoad.BuildRoad(d[0], d[1]);
	}
	for (local n = 0; n < 9; n++) foreach (i, d in depots) {
		local v = GSVehicle.BuildVehicle(d[0], cars[(n + i) % cars.len()]); if (!Try(GSVehicle.IsValidVehicle(v), "tram")) continue;
		foreach (s in lines[i]) GSOrder.AppendOrder(v, s, GSOrder.OF_NONE);
		GSOrder.SkipToOrder(v, d[3]); GSVehicle.StartStopVehicle(v); last[i] = v; GSController.Sleep(62);       // the first stop is the one ahead, so all go the same way round
	}
	foreach (i, d in depots) {
		if (last[i] == null) continue;
		local out = false; for (local k = 0; k < 400 && !out; k++) { GSController.Sleep(5); local t = GSVehicle.GetLocation(last[i]); out = GSMap.DistanceManhattan(t, d[2]) > 3 && GSMap.DistanceManhattan(t, d[1]) > 6; }
		RemoveTramEnd(d[0], d[1], d[2]);
	}
}

/* The track between a loop and a depot at the end of an avenue, and the depot. The street stays. */
function RemoveTramEnd(depot, end, loop)
{
	if (GSRoad.IsRoadDepotTile(depot)) for (local k = 0; k < 50 && !GSRoad.RemoveRoadDepot(depot); k++) GSController.Sleep(10);
	if (GSRoad.IsRoadDepotTile(depot)) Say("FAIL the tram depot stays: " + GSError.GetLastErrorString());
	Try(GSRoad.RemoveRoad(end, loop), "track to the tram depot");
}

/* ---- the railway: two rings, one inside the other, each with its own direction */
function Ring(r)
{
	local a = C - r, b = C + r;
	foreach (q in [[a, a, GSRail.RAILTRACK_SW_SE], [b, a, GSRail.RAILTRACK_NE_SE], [a, b, GSRail.RAILTRACK_NW_SW], [b, b, GSRail.RAILTRACK_NW_NE]]) Track(q[0], q[1], q[2]);
	for (local k = a + 1; k < b; k++) foreach (q in [a, b]) { Track(k, q, GSRail.RAILTRACK_NE_SW); Track(q, k, GSRail.RAILTRACK_NW_SE); }
}
/* A piece of track, unless there is one already. */
function Track(x, y, piece) { local t = T(x, y); if (!GSRail.IsRailTile(t) && !GSRail.IsRailStationTile(t)) Try(GSRail.BuildRailTrack(t, piece), "track " + x + "," + y); }
/* Signals for one direction, every four tiles, but none beside a station or a depot. */
function Signals(r, clockwise, free)
{
	local a = C - r, b = C + r;
	for (local k = a + 3; k < b - 1; k += 4) foreach (s in [[k, a, 1, 0], [b, k, 0, 1], [k, b, -1, 0], [a, k, 0, -1]]) {     // along the ring: x up, y up, x down, y down
		local x = s[0], y = s[1], dx = clockwise ? s[2] : -s[2], dy = clockwise ? s[3] : -s[3]; if (free(x, y) || GSRail.GetSignalType(T(x, y), T(x + dx, y + dy)) != GSRail.SIGNALTYPE_NONE) continue;
		Try(GSRail.BuildSignal(T(x, y), T(x + dx, y + dy), GSRail.SIGNALTYPE_PBS_ONEWAY), "signal " + x + "," + y);
	}
}
function StartScreen::Railway()
{
	local best = null, n = -1;
	foreach (rt, _ in GSRailTypeList()) { local k = 0; foreach (e, _ in GSEngineList(GSVehicle.VT_RAIL)) if (!GSEngine.IsWagon(e) && GSEngine.HasPowerOnRail(e, rt)) k++; if (k > n) { n = k; best = rt; } }
	GSRail.SetCurrentRailType(best); Say("rails " + GSRail.GetName(best));
	Ring(R); Ring(R - 1);
	/* a depot for each ring, outside the outer one and inside the inner one */
	local dx = C + 6, out = T(dx, C + R + 1), inn = T(dx, C + R - 2);
	Try(GSRail.BuildRailDepot(out, T(dx, C + R)), "depot"); GSRail.BuildRailTrack(T(dx, C + R), GSRail.RAILTRACK_NE_SE); GSRail.BuildRailTrack(T(dx, C + R), GSRail.RAILTRACK_SW_SE);
	Try(GSRail.BuildRailDepot(inn, T(dx, C + R - 1)), "depot"); GSRail.BuildRailTrack(T(dx, C + R - 1), GSRail.RAILTRACK_NW_NE); GSRail.BuildRailTrack(T(dx, C + R - 1), GSRail.RAILTRACK_NW_SW);
	this.Stations(); AllSignals(); this.Trains();
}
/* ---- one station on the lower right side, one on the lower left, each with four tracks: the inner ring has one of them, the outer ring the other three. What they are made of
 * says pieces.scr: no script can name the pieces of a graphics set, so the program's test command lays them. This makes room, waits for them, and joins the tracks. */
SX <- 48;           // the first tile of the station on the lower right side, along x
SY <- 64;           // and of the one on the lower left side, along y
SL <- 12;           // both are so long
function StartScreen::Stations()
{
	local b = C + R;
	foreach (z in [[SX - 2, b - 1, SX + SL + 1, b + 3], [SX + 1, b - 4, SX + 7, b - 2], [b - 1, SY - 2, b + 3, SY + SL + 1], [b - 2, SY, b - 2, SY + SL - 1]]) for (local x = z[0]; x <= z[2]; x++) for (local y = z[1]; y <= z[3]; y++) {
		local t = T(x, y); if (x == C - R + 1 && y == b - 1) continue;      // the corner of the inner ring stays
		if (!GSTile.IsBuildable(t) || GSTile.HasTreeOnTile(t)) Try(GSTile.DemolishTile(t), "making room at " + x + "," + y);
	}
	Say("PIECES"); local ends = [T(SX + SL - 1, b + 2), T(b + 2, SY + SL - 1)];
	for (local k = 0; k < 200000 && !(GSRail.IsRailStationTile(ends[0]) && GSRail.IsRailStationTile(ends[1])); k++) GSController.Sleep(1);
	foreach (e in ends) if (!GSRail.IsRailStationTile(e)) { Say("FAIL no pieces of a station came"); return; }
	GSController.Sleep(30);
	/* the rings up to the platforms, and the two outer tracks joined to the outer ring at both ends */
	foreach (k in [SX - 2, SX - 1, SX + SL, SX + SL + 1]) foreach (y in [b - 1, b]) Track(k, y, GSRail.RAILTRACK_NE_SW);
	foreach (k in [SY - 2, SY - 1, SY + SL, SY + SL + 1]) foreach (x in [b - 1, b]) Track(x, k, GSRail.RAILTRACK_NW_SE);
	local e = SX + SL, s = SY + SL;
	foreach (q in [[e, b + 1, GSRail.RAILTRACK_NW_NE], [e, b, GSRail.RAILTRACK_SW_SE], [e, b + 2, GSRail.RAILTRACK_NW_NE], [e, b + 1, GSRail.RAILTRACK_SW_SE], [e + 1, b + 1, GSRail.RAILTRACK_NW_NE], [e + 1, b, GSRail.RAILTRACK_SW_SE],
	               [SX - 1, b + 1, GSRail.RAILTRACK_NW_SW], [SX - 1, b, GSRail.RAILTRACK_NE_SE], [SX - 1, b + 2, GSRail.RAILTRACK_NW_SW], [SX - 1, b + 1, GSRail.RAILTRACK_NE_SE], [SX - 2, b + 1, GSRail.RAILTRACK_NW_SW], [SX - 2, b, GSRail.RAILTRACK_NE_SE],
	               [b + 1, SY - 1, GSRail.RAILTRACK_NE_SE], [b, SY - 1, GSRail.RAILTRACK_NW_SW], [b + 2, SY - 1, GSRail.RAILTRACK_NE_SE], [b + 1, SY - 1, GSRail.RAILTRACK_NW_SW], [b + 1, SY - 2, GSRail.RAILTRACK_NE_SE], [b, SY - 2, GSRail.RAILTRACK_NW_SW],
	               [b + 1, s, GSRail.RAILTRACK_NW_NE], [b, s, GSRail.RAILTRACK_SW_SE], [b + 2, s, GSRail.RAILTRACK_NW_NE], [b + 1, s, GSRail.RAILTRACK_SW_SE], [b + 1, s + 1, GSRail.RAILTRACK_NW_NE], [b, s + 1, GSRail.RAILTRACK_SW_SE]])
		Try(GSRail.BuildRailTrack(T(q[0], q[1]), q[2]), "switch " + q[0] + "," + q[1]);
	/* the street of the city goes on to the entrance of the station on the right */
	Road("2. class road - city"); Try(GSRoad.BuildRoad(T(SX + 7, C + 16), T(SX + 9, C + 16)), "street to the station");
}
/* None beside a station or a depot. */
function AllSignals()
{
	local dx = C + 6;
	local busy = function(x, y) : (dx) { return (y >= C + R - 1 && x >= SX - 2 && x <= SX + SL + 1) || (x >= C + R - 1 && y >= SY - 2 && y <= SY + SL + 1) || (y >= C + R - 1 && x >= dx - 1 && x <= dx + 1); };
	Signals(R, true, busy); Signals(R - 1, false, busy);
}
function StartScreen::Trains()
{
	local st = [T(SX + 4, C + R - 1), T(C + R - 1, SY + 4)], out = T(C + 6, C + R + 1), inn = T(C + 6, C + R - 2);
	local trains = [[["1216", ["Bmz", "Bmz", "WRmz", "Bmz", "Bmz", "Bmz"]], ["363 ", ["Falls (", "Falls (", "Falls (", "Falls (", "Falls (", "Falls (", "Falls ("]], ["471 ", ["071 ", "971 "]], ["475.1", ["Bam", "Bam", "Bam", "Bam"]], ["498.1", ["Bam", "Bam", "Bam", "Bam", "Bam"]], ["556.0", ["Eas", "Eas", "Eas", "Eas", "Eas", "Eas"]]],
	                [["362 ", ["Aee145", "Bee273", "Bee273", "Bee238", "Bee238"]], ["1216", ["Sgnss", "Sgnss", "Sgnss", "Sgnss", "Sgnss"]], ["754 ", ["Bdmtee", "Bdmtee", "Bdmtee", "BDs"]], ["163 ", ["Eas", "Eas", "Eas", "Eas", "Eas", "Eas", "Eas", "Eas"]]]];
	foreach (i, set in trains) foreach (t in set) {
		local d = i == 0 ? out : inn, e = Engine(GSVehicle.VT_RAIL, t[0]); if (e == null) continue;
		local v = GSVehicle.BuildVehicle(d, e); if (!Try(GSVehicle.IsValidVehicle(v), "engine " + t[0])) continue;
		foreach (w in t[1]) { local g = Engine(GSVehicle.VT_RAIL, w); if (g == null) continue; g = GSVehicle.BuildVehicle(d, g); if (!Try(GSVehicle.IsValidVehicle(g), "wagon " + w)) continue; if (!Try(GSVehicle.MoveWagonChain(g, 0, v, GSVehicle.GetNumWagons(v) - 1), "coupling " + w)) GSVehicle.SellVehicle(g); }
		foreach (s in st) GSOrder.AppendOrder(v, s, GSOrder.OF_NONE);
		Say("train " + GSEngine.GetName(e) + ", length " + GSVehicle.GetLength(v)); GSVehicle.StartStopVehicle(v); GSController.Sleep(260);
	}
}

/* ---- two airports, and planes that cross the city between them */
function StartScreen::Air()
{
	local a = T(C + R + 5, C - 12), b = T(C - R - 13, C - 2), ports = [];
	foreach (p in [[a, 7], [b, 4]]) { for (local k = 0; k < 12; k++) for (local l = 0; l < 12; l++) if (GSTile.HasTreeOnTile(p[0] + T(k, l))) GSTile.DemolishTile(p[0] + T(k, l)); if (Try(GSAirport.BuildAirport(p[0], p[1], GSStation.STATION_NEW), "airport " + p[1])) ports.push(p[0]); }
	if (ports.len() < 2) return;
	foreach (n, name in ["747-400 - British", "737-800 - Ryanair", "777-300", "747-400 - Air France", "737-700 - KLM", "Embraer 170 - Air", "737-800 - Turquish", "757-200", "747-200 - Lufthansa", "MD-82 - American"]) {
		local e = Engine(GSVehicle.VT_AIR, name); if (e == null) continue; local from = ports[n % 2], to = ports[(n + 1) % 2];
		local v = GSVehicle.BuildVehicle(GSAirport.GetHangarOfAirport(from), e); if (!Try(GSVehicle.IsValidVehicle(v), "plane " + name)) continue;
		GSOrder.AppendOrder(v, to, GSOrder.OF_NONE); GSOrder.AppendOrder(v, from, GSOrder.OF_NONE); GSVehicle.StartStopVehicle(v); GSController.Sleep(120);
	}
}

/* ---- a harbour basin outside the ring, with ships that go up and down */
function StartScreen::Harbour()
{
	local x0 = C - 12, x1 = C + 14, y0 = C + R + 6, y1 = y0 + 6;
	for (local x = x0; x <= x1; x++) for (local y = y0; y <= y1; y++) { if (GSTile.HasTreeOnTile(T(x, y))) GSTile.DemolishTile(T(x, y)); GSMarine.BuildCanal(T(x, y)); }
	foreach (q in [y0 + 2, y0 + 5]) foreach (x in [x0 + 2, x1 - 2]) Try(GSMarine.BuildBuoy(T(x, q)), "buoy");
	if (!Try(GSMarine.BuildWaterDepot(T(x1 - 1, y0), T(x1, y0)), "ship depot")) return;
	foreach (n, name in ["Marvila", "Small Container", "PaddleWheeler", "Zeester", "Medium Tanker", "Moscavide"]) {
		local e = Engine(GSVehicle.VT_WATER, name); if (e == null) continue; local v = GSVehicle.BuildVehicle(T(x1 - 1, y0), e); if (!Try(GSVehicle.IsValidVehicle(v), "ship " + name)) continue;
		local q = n % 2 ? y0 + 2 : y0 + 5; GSOrder.AppendOrder(v, T(x0 + 2, q), GSOrder.OF_NONE); GSOrder.AppendOrder(v, T(x1 - 2, q), GSOrder.OF_NONE); GSVehicle.StartStopVehicle(v); GSController.Sleep(200);
	}
}

/* ---- the finished world is changed: the city stays as it is, house by house, and only the stations and the trains are done anew */
/* Sells the vehicles of a list in their depots, and gives back those that did not get there in time. */
function SellAll(list, ticks)
{
	for (local k = 0; k < ticks / 5 && list.Count() > 0; k++) {
		local gone = [];
		foreach (v, _ in list) {
			if (GSVehicle.IsStoppedInDepot(v)) { if (GSVehicle.SellVehicle(v)) gone.push(v); }
			else if (GSVehicle.IsInDepot(v)) GSVehicle.StartStopVehicle(v);
			else if (k % 60 == 0 && !GSOrder.IsGotoDepotOrder(v, GSOrder.ORDER_CURRENT)) GSVehicle.SendVehicleToDepot(v);
		}
		foreach (v in gone) list.RemoveItem(v);
		GSController.Sleep(5);
	}
	return list;
}
/* Whether one of these vehicles has its front there. */
function AnyIn(type, x0, y0, x1, y1)
{
	local list = GSVehicleList(); list.Valuate(GSVehicle.GetVehicleType); list.KeepValue(type);
	foreach (v, _ in list) { local t = GSVehicle.GetLocation(v), x = GSMap.GetTileX(t), y = GSMap.GetTileY(t); if (x >= x0 && x <= x1 && y >= y0 && y <= y1) return true; }
	return false;
}
function StartScreen::Mend()
{
	local trains = GSVehicleList(); trains.Valuate(GSVehicle.GetVehicleType); trains.KeepValue(GSVehicle.VT_RAIL); GSRail.SetCurrentRailType(GSRail.GetRailType(T(C, C - R)));
	SellAll(trains, 9000); if (trains.Count() > 0) Say("FAIL " + trains.Count() + " trains did not get to a depot");
	this.Stations(); AllSignals(); this.Trains();
}

/* Outside the city: whatever of these the set of industries has, each near its place. These are the map's own acts, not a company's. */
function StartScreen::Country()
{
	local places = [["Harvest Field", 103, 70], ["Car Factory", 94, 78], ["Harvest Field", 92, 98], ["Sawmill", 30, 44], ["Forest", 34, 36], ["Factory", 36, 82], ["Harvest Field", 52, 34], ["Vehicle Factory", 38, 100], ["Power Plant", 100, 40]];
	foreach (p in places) {
		local done = false;
		foreach (i, _ in GSIndustryTypeList()) {
			if (done || GSIndustryType.GetName(i).find(p[0]) == null) continue;
			for (local r = 0; r < 14 && !done; r++) for (local k = -r; k <= r && !done; k++) foreach (d in [[k, -r], [k, r], [-r, k], [r, k]]) { if (GSIndustryType.BuildIndustry(i, T(p[1] + d[0], p[2] + d[1]))) { done = true; Say(GSIndustryType.GetName(i) + " at " + (p[1] + d[0]) + "," + (p[2] + d[1])); break; } }
		}
		if (!done) Say("no place for " + p[0]);
	}
}

/* Where the view goes: signs that the program reads, "T <order> <flags> <seconds>". P glides to the next one. */
function StartScreen::Views()
{
	local n = 1; foreach (v in this.views) { GSSign.BuildSign(T(v[0], v[1]), "T " + n + " CM 14"); n++; GSSign.BuildSign(T(v[0], v[1]), "T " + n + " CMP 26"); n++; }
}

function StartScreen::Start()
{
	GSController.SetCommandDelay(1); GSController.Sleep(80); this.c = GSCompany.ResolveCompanyID(GSCompany.COMPANY_FIRST); Say("company " + this.c);
	GSCompany.ChangeBankBalance(this.c, 2000000000, GSCompany.EXPENSES_OTHER, GSMap.TILE_INVALID);
	foreach (t, _ in GSTownList()) Say("a village at " + GSMap.GetTileX(GSTown.GetLocation(t)) + "," + GSMap.GetTileY(GSTown.GetLocation(t)));
	foreach (t, _ in GSTownList()) if (GSMap.DistanceMax(GSTown.GetLocation(t), T(C, C)) < 5 && GSTown.GetHouseCount(t) > 100) this.town = t;
	if (this.town != null) { Say("the city stands already"); { local m = GSCompanyMode(this.c); this.Mend(); } Say("DONE"); while (true) GSController.Sleep(1000); }
	local wet = 0; for (local y = 24; y < 106; y++) for (local x = 24; x < 106; x++) if (GSTile.IsWaterTile(T(x, y))) wet++; Say(wet + " tiles of water, the middle lies " + GSTile.GetMaxHeight(T(C, C)) + " high");
	for (local y = 26; y < 104; y += 8) for (local x = 20; x < 108; x += 16) GSTile.LevelTiles(T(C, C), T(min(x + 15, 107), min(y + 7, 103)));
	Level(C - R - 5, C - R - 5, C + R + 6, C + R + 13);
	{ local m = GSCompanyMode(this.c); this.Railway(); }
	this.City();
	{ local m = GSCompanyMode(this.c); this.Trams(); this.Air(); this.Harbour(); this.Trucks(); }
	this.Country();
	/* The high houses come only where many people live already. So the city grows first; then its middle is built anew, a quarter of the blocks at a time, while the others stay. */
	this.Grow(40); GSController.Sleep(7000);
	for (local r = 0; r < 8; r++) {
		for (local x = C - 11; x <= C + 11; x++) for (local y = C - 11; y <= C + 11; y++) {
			local bx = (x - C + 16) / 4, by = (y - C + 16) / 4; if ((bx + 2 * by) % 4 != r % 4 || (x - C) * (x - C) + (y - C) * (y - C) > (r < 4 ? 121 : 50)) continue;
			if (GSTile.GetTownAuthority(T(x, y)) == this.town && !GSRoad.IsRoadTile(T(x, y)) && !GSRoad.IsRoadDepotTile(T(x, y)) && !GSRoad.IsRoadStationTile(T(x, y))) GSTile.DemolishTile(T(x, y));
		}
		this.Grow(12); GSController.Sleep(5000);
	}
	this.Grow(20); GSController.Sleep(7000);
	Say("city of " + GSTown.GetPopulation(this.town)); this.Views(); Say("DONE"); while (true) GSController.Sleep(1000);
}
