"""The icons of the second round: which drawing each one is made of, and what it stands for.

A name alone is the drawing of that name; (drawing, mark) is a drawing with a small mark at the lower right. first is the folder with the
drawings of the ribbon (objects.py, compose.py), everything else comes from menu_objects.py. WIDE icons are twice as wide as high.
"""
MAIN = [("newgame", ("first:landscape", "b-plus"), "New Game"), ("heightmap", "heightmap", "Play Heightmap"), ("scenario", ("first:map", "b-play"), "Play Scenario"), ("load", "load", "Load Game"), ("league", "first:league", "Highscore Table"),
        ("multiplayer", "multiplayer", "Multiplayer"), ("options", "first:options", "Game Options"), ("online", "online", "Online Content"), ("editor", ("first:map", "b-pencil"), "Scenario Editor"), ("help", "first:help", "Help & Manuals"), ("exit", "exit", "Exit")]
MENUS = {
    "options": [("options", "first:options", "Game options"), ("ai", "ai", "AI settings"), ("script", "script", "Game script settings"), ("newgrf", "newgrf", "NewGRF settings"), ("sandbox", "sandbox", "Sandbox options"), ("zoning", "zoning", "Zoning"), ("transparency", "transparency", "Transparency options")],
    "save": [("save", "first:save", "Save game"), ("load", "load", "Load game"), ("abandon", "abandon", "Abandon game"), ("exit", "exit", "Exit")],
    "map": [("map", "first:map", "Map of world"), ("viewport", "viewport", "Extra viewport"), ("cargoflow", "cargoflow", "Cargo flow legend"), ("signlist", ("first:sign", "b-list"), "Sign list"), ("plans", "plans", "Plan list"), ("orders", "orders", "Order list manager"), ("cities", "cities", "External cities and boundaries")],
    "towns": [("towns", "first:towns", "Town directory"), ("foundtown", ("first:towns", "b-plus"), "Found town"), ("house", "house", "Place houses")],
    "subsidies": [("subsidies", "first:subsidies", "Subsidies")],
    "graphs": [("g-profit", "g-profit", "Operating profit graph"), ("g-income", "g-income", "Income graph"), ("g-cargo", "g-cargo", "Delivered cargo graph"), ("g-performance", ("gauge", "b-clock"), "Performance history graph"), ("g-value", ("first:company", "b-up"), "Company value graph"), ("g-payment", ("g-coin", "b-clock"), "Cargo payment rates")],
    "league": [("podium", "podium", "Company league table"), ("gauge", "gauge", "Detailed performance rating"), ("league", "first:league", "Highscore table")],
    "industries": [("industries", "first:industries", "Industry directory"), ("chains", ("first:industries", "b-next"), "Industry chains"), ("fundindustry", ("first:industries", "b-plus"), "Fund new industry")],
    "sound": [("sound", "first:sound", "Sound/music")],
    "news": [("news", "first:news", "Last message/news report"), ("history", ("first:news", "b-clock"), "Message history"), ("trash", "trash", "Delete all messages")],
    "help": [("landinfo", ("landinfo", "b-info"), "Land area information"), ("picker", "picker", "Picker tool"), ("help", "first:help", "Help & manuals"), ("screensaver", "screensaver", "Toggle screensaver mode"), ("console", "console", "Toggle console"), ("debug", "debug", "AI/Game script debug"), ("screenshot", "screenshot", "Screenshot"), ("framerate", "framerate", "Show frame rate"), ("keys", "keys", "Modifier key window"), ("about", "about", "About 'OpenTTD'")]}
TOOLS = {
    "rail": [("rail-ns", "rail-ns", "Track, north to south"), ("rail-x", "rail-x", "Track, north-east"), ("rail-ew", "rail-ew", "Track, east to west"), ("rail-y", "rail-y", "Track, north-west"), ("auto-rail", ("auto-rail", "b-star"), "Track in any direction"), ("poly-rail", "poly-rail", "Track along points"), ("demolish", "demolish", "Demolish"), ("depot-rail", "depot-rail", "Depot"), ("waypoint", "waypoint", "Waypoint"), ("rail-station", "rail-station", "Station"), ("signals", "signals", "Signals"), ("bridge", "bridge", "Bridge"), ("underground", "first:underground", "Tunnel"), ("remove", "remove", "Remove"), ("convert-rail", ("rail-x", "b-swap"), "Convert the track")],
    "road": [("road-x", "road-x", "Road, north-east"), ("road-y", "road-y", "Road, north-west"), ("auto-road", ("auto-road", "b-star"), "Road in any direction"), ("depot-road", "depot-road", "Depot"), ("bus-stop", "bus-stop", "Bus station"), ("truck-stop", "truck-stop", "Lorry station"), ("one-way", "one-way", "One-way road"), ("tunnel-road", "tunnel-road", "Road tunnel"), ("convert-road", ("road-x", "b-swap"), "Convert the road")],
    "tram": [("tram-x", "tram-x", "Tramway, north-east"), ("tram-y", "tram-y", "Tramway, north-west"), ("auto-tram", ("auto-tram", "b-star"), "Tramway in any direction")],
    "waterways": [("canal", "canal", "Canal"), ("lock", "lock", "Lock"), ("depot-ship", "depot-ship", "Ship depot"), ("dock", "dock", "Dock"), ("buoy", "buoy", "Buoy"), ("river", "river", "River"), ("aqueduct", "aqueduct", "Aqueduct")],
    "landscape": [("lower", ("lower", "b-down"), "Lower the land"), ("raise", ("raise", "b-up"), "Raise the land"), ("level", ("flat", "b-level"), "Level the land"), ("buy-land", ("flat", "b-coin"), "Buy land"), ("ruler", "ruler", "Measure")],
    "airport": [("air-tile", ("air-tile", "b-plus"), "Add tiles"), ("air-tracks", "air-tracks", "Taxiways"), ("air-infra", "air-infra", "Buildings that serve the town"), ("air-infra-no", "air-infra-no", "Buildings that do not"), ("runway-landing", ("runway", "b-ok"), "Runway with landings"), ("runway-no", ("runway", "b-no"), "Runway without landings"), ("apron", "apron", "Stand"), ("helipad", "helipad", "Helipad"), ("heliport", "heliport", "Heliport"), ("hangar", "hangar", "Hangar"), ("air-convert", ("air-tile", "b-swap"), "Convert the surface")],
    "blueprint": [("frame", "frame", "Copy an area"), ("bp-paste", "bp-paste", "Paste"), ("rotate-ccw", "rotate-ccw", "Turn left"), ("rotate-cw", "rotate-cw", "Turn right"), ("reflect-nwse", "reflect-nwse", "Mirror"), ("reflect-nesw", "reflect-nesw", "Mirror the other way"), ("transfer", "transfer", "Export and import"), ("sliders", "sliders", "Options"), ("undolist", ("first:undo", "b-list"), "List of steps")]}
OTHER = {                                            # three windows that open from the menus: the map, the transparency options, the music
    "map window": [("routes", "routes", "Show the routes")], "transparency window": [("catenary", "catenary", "Overhead lines")],
    "music": [("m-prev", "m-prev", "Previous title"), ("m-next", "m-next", "Next title"), ("m-stop", "m-stop", "Stop"), ("m-play", "m-play", "Play")]}
FLIPS = ["bp-f%d" % i for i in range(8)]             # the letter F in the eight positions of a plan: turned left by 0 to 3 quarters, then the same mirrored
WIDE = {"rail-station", "bridge"}
def everything():
    seen = {}
    for g in (MAIN, *MENUS.values(), *TOOLS.values(), *OTHER.values()):
        for n, how, what in g: assert seen.setdefault(n, how) == how, n
    return seen
