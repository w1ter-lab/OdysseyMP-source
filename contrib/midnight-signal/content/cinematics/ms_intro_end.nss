void main() {
    SetLocalBoolean(GetModule(), 20, TRUE);
    SetGlobalBoolean("FB_SHOW_WIND",TRUE);
    object shuttle = GetObjectByTag("ms_shuttle");
    if (GetIsObjectValid(shuttle)) DestroyObject(shuttle);
    AddJournalQuestEntry("ms_before_midnight", 1, FALSE);
    PrintString("[Midnight Signal] introduction complete");
}
