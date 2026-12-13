// Optional, host-run. Local state belongs to this mission's quartermaster.
// 0 unseen, 1 tracing, 2 receipt, 3 duet, 4 hiring, 5 guard, 6 chef.
void Say(int line) {
    PrintString("[Midnight Signal] cue=" + IntToString(line));
    BarkString(OBJECT_INVALID, line);
}
location Spot(float x, float y) {
    return Location(Vector(21.4, y, x), 180.0);
}
void Advance(object nut, int phase) {
    SetLocalNumber(nut, 1, phase);
    AddJournalQuestEntry("ms_gnomes", phase, FALSE);
}
void main() {
    object nut = GetObjectByTag("ms_nut");
    if (!GetIsObjectValid(nut)) return;
    string tag = GetTag(OBJECT_SELF);
    int phase = GetLocalNumber(nut, 1);
    int stage = GetLocalNumber(GetModule(), 0);
    int low = tag == "ms_cup_a";
    int cup = low || tag == "ms_cup_b";
    if (tag == "ms_bonus") {
        Say(GetLocalBoolean(nut, 2) ? MS_GN_AGAIN : MS_GN_THANKS);
        SetLocalBoolean(nut, 2, TRUE);
        return;
    }
    if (phase >= 5) {
        if (tag == "ms_cookie") Say(MS_GN_BOSS);
        else Say(phase == 5 ? MS_GN_GUARD : MS_GN_CHEF);
        return;
    }
    if (stage == 0) { Say(MS_GN_COLD); return; }
    if (phase < 2) {
        if (tag == "ms_squeak") {
            Advance(nut, 2);
            AssignCommand(OBJECT_SELF, ActionMoveToLocation(Spot(-0.3, 74.2), TRUE));
            Say(MS_GN_MOUSE);
        } else {
            if (phase == 0) Advance(nut, 1);
            if (tag == "ms_pack") Say(MS_GN_LOCKED);
            else if (tag == "ms_pip") Say(MS_GN_BEGIN);
            else Say(MS_GN_NUT);
        }
        return;
    }
    object pet = GetObjectByTag("ms_cookie");
    if (phase == 2) {
        if (tag != "ms_pack") { Say(MS_GN_REPEAT); return; }
        if (!GetIsObjectValid(pet))
            pet = CreateObject(OBJECT_TYPE_CREATURE, "ms_cookie", Spot(1.55, 75.85));
        if (!GetIsObjectValid(pet)) { Say(MS_GN_REPEAT); return; }
        Advance(nut, 3);
        AssignCommand(pet, ActionMoveToLocation(Spot(2.1, 74.75), TRUE));
        AssignCommand(nut, ActionPlayAnimation(ANIMATION_FIREFORGET_GREETING, 1.0, 1.5));
        Say(MS_GN_FREE);
        return;
    }
    if (phase == 3) {
        if (!cup) {
            if (tag == "ms_cookie") Say(MS_GN_PET);
            else Say(tag == "ms_pip" ? MS_GN_HINT_PIP : MS_GN_HINT);
            return;
        }
        int beat = GetLocalNumber(nut, 2);
        PlaySound(low ? "ms_bass" : "ms_chime");
        if (low != (beat == 0 || beat == 3)) {
            SetLocalNumber(nut, 2, 0);
            Say(MS_GN_WRONG);
            return;
        }
        SetLocalNumber(nut, 2, beat + 1);
        if (beat == 0) Say(MS_GN_LOW);
        if (beat == 1) Say(MS_GN_HIGH);
        if (beat == 2) Say(MS_GN_THREE);
        if (beat == 3) {
            Advance(nut, 4);
            SetGlobalBoolean("FB_MEDAL_duet", TRUE);
            AssignCommand(pet, ActionMoveToLocation(Spot(3.75, 74.15), TRUE));
            Say(MS_GN_SONG);
        }
        return;
    }
    if (!cup) { Say(MS_GN_SONG); return; }
    object parcel = GetObjectByTag("ms_bonus");
    if (!GetIsObjectValid(parcel))
        parcel = CreateObject(OBJECT_TYPE_PLACEABLE, "ms_bonus", Spot(-0.85, 75.1));
    if (!GetIsObjectValid(parcel)) { Say(MS_GN_SONG); return; }
    Advance(nut, low ? 5 : 6);
    SetGlobalBoolean(low ? "FB_MEDAL_guard" : "FB_MEDAL_chef", TRUE);
    AssignCommand(nut, ActionPlayAnimation(ANIMATION_FIREFORGET_GREETING, 1.0, 2.0));
    if (low) AssignCommand(pet, ActionMoveToLocation(Spot(0.95, 75.45), TRUE));
    else AssignCommand(pet, ActionMoveToLocation(Spot(4.65, 74.5), TRUE));
    Say(low ? MS_GN_GUARD : MS_GN_CHEF);
}
