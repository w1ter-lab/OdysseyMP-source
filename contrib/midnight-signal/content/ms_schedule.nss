void main() {
    object world = GetModule();
    int stage = GetLocalNumber(world, 0);
    int line = MS_PENDING;
    if (stage >= 3) {
        line = stage >= 5 ? MS_COMPLETE : MS_CHAPTER_SCHEDULE;
    } else if (stage == 2) {
        int messages = GetLocalBoolean(world, 14) && GetLocalBoolean(world, 15) && GetLocalBoolean(world, 16);
        int power = GetLocalBoolean(world, 18);
        if (messages) line = power ? MS_CHAPTER_MIX : MS_CHAPTER_NEED_POWER;
        else line = power ? MS_CHAPTER_NEED_MESSAGES : MS_CHAPTER_TASKS;
    }
    PrintString("[Midnight Signal] cue=" + IntToString(line));
    BarkString(OBJECT_INVALID, line);
}
