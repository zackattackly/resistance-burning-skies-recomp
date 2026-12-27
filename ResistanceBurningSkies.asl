// Resistance: Burning Skies (PC port): auto splitter and load remover for LiveSplit.
// The game writes what a timer needs at one fixed place, 0x2F0000000 (recomp\rt\timer.c). Needs version 0.2.8 or newer of the port.
// Loading is taken out of Game Time. Chapter movies count, also while the game loads behind them.
state("resistance") {}

startup
{
    settings.Add("newgame", true, "Start with New Game (also New Game+)");
    settings.Add("chosen", false, "Start with any mission chosen from Load Level (runs of one mission)");
    settings.Add("missions", true, "Split when a mission is finished");
    settings.Add("m1", true, "Mission 1, Staten Island", "missions");
    settings.Add("m2", true, "Mission 2, Bayonne", "missions");
    settings.Add("m3", true, "Mission 3, George Washington Bridge", "missions");
    settings.Add("m4", true, "Mission 4, Ellis Island", "missions");
    settings.Add("m5", true, "Mission 5, Protection Camp", "missions");
    settings.Add("m6", true, "Mission 6, Chimeran Base (the end: the last button prompt, the axe in the neck)", "missions");
    settings.Add("checkpoints", false, "Split at every checkpoint");
    settings.Add("resetnew", true, "Reset when a new game begins");

    vars.begun = DateTime.MinValue;
    vars.Read = (Action<System.Collections.Generic.IDictionary<string, object>, Process>)((c, p) =>
    {
        long at = 0x2F0000000L;
        c["loading"]    = p.ReadValue<int>((IntPtr)(at + 0x0C)) != 0;
        c["mission"]    = p.ReadValue<int>((IntPtr)(at + 0x10));
        c["checkpoint"] = p.ReadValue<int>((IntPtr)(at + 0x14));
        c["runs"]       = p.ReadValue<int>((IntPtr)(at + 0x1C));
        c["done"]       = p.ReadValue<int>((IntPtr)(at + 0x20));
        c["chosen"]     = p.ReadValue<int>((IntPtr)(at + 0x34));
        c["finished"]   = p.ReadValue<int>((IntPtr)(at + 0x3C));
    });

    if (timer.CurrentTimingMethod == TimingMethod.RealTime)
    {
        var answer = System.Windows.Forms.MessageBox.Show(
            "Loading is only taken out of LiveSplit's Game Time.\nShow Game Time now?",
            "Resistance: Burning Skies", System.Windows.Forms.MessageBoxButtons.YesNo);
        if (answer == System.Windows.Forms.DialogResult.Yes) timer.CurrentTimingMethod = TimingMethod.GameTime;
    }
}

init
{
    // Not there in the first moment and in versions before 0.2.8: LiveSplit then runs this again.
    if (game.ReadString((IntPtr)0x2F0000000L, 8) != "RBSTIMER") throw new Exception("This game does not report to timers (version 0.2.8 or newer is needed)");
    vars.Read(current, game);
}

update
{
    vars.Read(current, game);
    // kept for a second, so that a reset and the new start work in either order
    if ((settings["newgame"] && current.runs != old.runs) || (settings["chosen"] && current.chosen != old.chosen)) vars.begun = DateTime.Now;
}

start
{
    if ((DateTime.Now - (DateTime)vars.begun).TotalSeconds > 1) return false;
    vars.begun = DateTime.MinValue;
    return true;
}

reset { return settings["resetnew"] && settings["newgame"] && current.runs != old.runs; }

split
{
    if (current.done != old.done) return settings["m" + current.finished];
    return settings["checkpoints"] && current.mission == old.mission && current.checkpoint > old.checkpoint;
}

isLoading { return current.loading; }

exit { timer.IsGameTimePaused = true; }
