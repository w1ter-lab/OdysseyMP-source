void main() {
    object world = GetModule();
    if (GetLocalNumber(world, 0) != 4) return;
    SetLocalNumber(world, 0, 5);
    CreateObject(OBJECT_TYPE_PLACEABLE, "ms_wear", Location(Vector(21.4,75.45,-2.14),0.0));
    SetGlobalBoolean("FB_SHOW_END",TRUE);
    SetGlobalBoolean("FB_MEDAL_midnight", TRUE);
    SetPlaceableIllumination(GetObjectByTag("ms_final"), TRUE);
    AddJournalQuestEntry("ms_before_midnight", 60, FALSE);
    DelayCommand(0.5, DoSinglePlayerAutoSave());
    PrintString("[Midnight Signal] broadcast complete");
}
