void main() {
    object world = GetModule();
    if (GetLocalNumber(world, 0) != 4) return;
    SetLocalNumber(world, 0, 5);
    SetGlobalBoolean("FB_MEDAL_midnight", TRUE);
    SetPlaceableIllumination(GetObjectByTag("ms_final"), TRUE);
    AddJournalQuestEntry("ms_before_midnight", 60, FALSE);
    DelayCommand(0.5, DoSinglePlayerAutoSave());
    PrintString("[Midnight Signal] broadcast complete");
}
