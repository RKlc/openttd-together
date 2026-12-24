class StartScreen extends GSInfo {
	function GetAuthor()      { return "OpenTTD Together"; }
	function GetName()        { return "StartScreen"; }
	function GetShortName()   { return "OTSS"; }
	function GetDescription() { return "Builds the world behind the main menu: a city with trams, a railway around it, two airports and a harbour."; }
	function GetVersion()     { return 1; }
	function GetAPIVersion()  { return "15"; }
	function GetDate()        { return "2026-12-24"; }
	function CreateInstance() { return "StartScreen"; }
	function GetSettings()    { }
}
RegisterGS(StartScreen());
