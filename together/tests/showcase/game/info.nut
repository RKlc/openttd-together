class Showcase extends GSInfo {
	function GetAuthor()      { return "OpenTTD Together"; }
	function GetName()        { return "Showcase"; }
	function GetShortName()   { return "SHOW"; }
	function GetDescription() { return "Builds everything a graphics setup draws, side by side, and logs where it stands."; }
	function GetVersion()     { return 1; }
	function GetAPIVersion()  { return "15"; }
	function GetDate()        { return "2026-12-22"; }
	function CreateInstance() { return "Showcase"; }
	function GetSettings()
	{
		AddSetting({name = "section", description = "1 bridges, 2 trains, 3 rail types, 4 airports, 5 ships, 6 industries, 7 road and tram, 8 objects, 9 towns, 10 a tour, 11 road works on tram track, 12 trains through depots back to back", min_value = 1, max_value = 12, easy_value = 1, medium_value = 1, hard_value = 1, custom_value = 1, flags = CONFIG_NONE});
		AddSetting({name = "kind", description = "aircraft: 0 all, 1 planes, 2 helicopters", min_value = 0, max_value = 2, easy_value = 0, medium_value = 0, hard_value = 0, custom_value = 0, flags = CONFIG_NONE});
		AddSetting({name = "limit", description = "at most so many vehicles, 0 for all", min_value = 0, max_value = 5000, easy_value = 0, medium_value = 0, hard_value = 0, custom_value = 0, flags = CONFIG_NONE});
	}
}
RegisterGS(Showcase());
