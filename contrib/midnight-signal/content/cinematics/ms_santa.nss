// The box, not a player inventory, holds the shared delivery state.
void SantaLine(int line) {
    PrintString("[Midnight Signal] cue=" + IntToString(line));
    BarkString(OBJECT_INVALID, line);
}
void Deliver(object box, int phase, int line) {
    SetLocalNumber(box, 1, phase);
    AddJournalQuestEntry("ms_santa", phase, FALSE);
    if (phase == 4 && !GetLocalBoolean(box, 3)) SetGlobalBoolean("FB_MEDAL_santa", TRUE);
    if (phase > 1)
        AssignCommand(OBJECT_SELF, ActionPlayAnimation(ANIMATION_FIREFORGET_GREETING, 1.0, 1.8));
    SantaLine(line);
}
void main() {
    object box = GetObjectByTag("ms_spares");
    if (!GetIsObjectValid(box)) return;
    int phase = GetLocalNumber(box, 1);
    string tag = GetTag(OBJECT_SELF);
    if (tag == "ms_spares") {
        if (phase == 0) Deliver(box, 1, MS_GN_SNOW);
        else if (phase == 1) SantaLine(MS_GN_SNOW);
        else if (phase == 2) SantaLine(MS_GN_NEEDPILOT);
        else if (phase == 3) SantaLine(MS_GN_NEEDPOST);
        else SantaLine(MS_GN_REST);
        return;
    }
    if ((phase == 1 && tag != "ms_passenger") || (phase == 2 && tag == "ms_passenger2"))
        SetLocalBoolean(box, 3, TRUE);
    if (phase == 1) {
        if (tag == "ms_passenger") Deliver(box, 2, MS_GN_GLOVES);
        else SantaLine(tag == "ms_pilot" ? MS_GN_WRONGPILOT : MS_GN_WRONGPOST);
    } else if (phase == 2) {
        if (tag == "ms_pilot") Deliver(box, 3, MS_GN_COMPASS);
        else SantaLine(tag == "ms_passenger2" ? MS_GN_LOSTPOST : MS_GN_TAKEN);
    } else if (phase == 3) {
        if (tag == "ms_passenger2") Deliver(box, 4, MS_GN_HOLIDAY);
        else SantaLine(MS_GN_TAKEN);
    }
}
