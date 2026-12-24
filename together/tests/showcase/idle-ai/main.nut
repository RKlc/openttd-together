class Idle extends AIController { function Start(); }
function Idle::Start() { while (true) this.Sleep(1000); }
