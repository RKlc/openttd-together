class Idle extends AIInfo {
	function GetAuthor()      { return "OpenTTD Together"; }
	function GetName()        { return "Idle"; }
	function GetShortName()   { return "IDLE"; }
	function GetDescription() { return "Does nothing: its company is lent to the showcase."; }
	function GetVersion()     { return 1; }
	function GetAPIVersion()  { return "15"; }
	function GetDate()        { return "2026-12-22"; }
	function CreateInstance() { return "Idle"; }
	function UseAsRandomAI()  { return false; }
}
RegisterAI(Idle());
