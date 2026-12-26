int Stage(object world) {
    return GetLocalNumber(world, 0);
}

void Cue(int line) {
    PrintString("[Midnight Signal] cue=" + IntToString(line));
    BarkString(OBJECT_INVALID, line);
}

void StartScene(string dialogue) {
    object anchor = GetObjectByTag("ms_crew");
    if (!GetIsObjectValid(anchor) || GetIsInConversation(anchor)) return;
    AssignCommand(anchor, ActionStartConversation(GetFirstPC(), dialogue, FALSE, 0, TRUE));
}

int CrewPresent() {
    object host = GetFirstPC();
    object leader = GetPartyMemberByIndex(0);
    object area = GetArea(OBJECT_SELF);
    object actor = GetFirstObjectInArea(area, OBJECT_TYPE_CREATURE);
    while (GetIsObjectValid(actor)) {
        if (GetObjectType(actor) == OBJECT_TYPE_CREATURE &&
            actor != host && actor != leader && GetIsPC(actor)) return TRUE;
        actor = GetNextObjectInArea(area, OBJECT_TYPE_CREATURE);
    }
    return FALSE;
}

void ClearSnow() {
    object storm = GetObjectByTag("ms_snow");
    if (GetIsObjectValid(storm)) DestroyObject(storm);
}

location StagePosition(float x, float y, float z, float facing) {
    // The VM pops VECTOR components in reverse order when constructing a location.
    return Location(Vector(z, y, x), facing);
}

void RepairAt(location point) {
    object mechanic = GetLastUsedBy();
    if (GetIsObjectValid(mechanic)) {
        AssignCommand(mechanic,SetFacingPoint(GetPosition(OBJECT_SELF)));
        AssignCommand(mechanic,ActionPlayAnimation(ANIMATION_LOOPING_USE_COMPUTER,1.0,0.92));
    }
    object sparks = CreateObject(OBJECT_TYPE_PLACEABLE, "ms_repair", point);
    DelayCommand(0.73, DestroyObject(sparks));
    ApplyEffectAtLocation(DURATION_TYPE_INSTANT, EffectVisualEffect(MS_RATCHET), point);
}

void MoveShuttle(object shuttle, float y, float z) {
    if (GetIsObjectValid(shuttle)) AssignCommand(shuttle, JumpToLocation(StagePosition(0.2, y, z, 0.0)));
}

void FinishLanding(object world) {
    if (Stage(world) != 1 || !GetLocalBoolean(world, 7)) return;
    SetLocalNumber(world, 0, 2);
    CreateObject(OBJECT_TYPE_CREATURE, "ms_pilot", StagePosition(0.0, 74.4, 21.4, 270.0));
    CreateObject(OBJECT_TYPE_CREATURE, "ms_passenger", StagePosition(2.4, 74.8, 21.4, 250.0));
    SetPlaceableIllumination(GetObjectByTag("ms_dispatch"), TRUE);
    PrintString("[Midnight Signal] shuttle landed");
    Cue(MS_SHUTTLE);
}

void StagePassenger(string template, float x, float y) {
    if (GetIsObjectValid(GetObjectByTag(template))) return;
    CreateObject(OBJECT_TYPE_CREATURE, template, StagePosition(x, y, 21.4, 135.0));
}

void WalkFromAirlock(string template, float x, float y, float endX, float endY, float facing, int reaction) {
    if (!MS_CINEMATIC) StagePassenger(template, x, y);
    object arrived = GetObjectByTag(template);
    if (!GetIsObjectValid(arrived)) return;
    AssignCommand(arrived, ActionMoveToLocation(StagePosition(endX, endY, 21.4, facing), FALSE));
    AssignCommand(arrived, ActionDoCommand(SetFacing(facing)));
    AssignCommand(arrived, ActionPlayAnimation(reaction, 1.0, 4.0));
}

void FinishRescue(object world) {
    if (Stage(world) != 1 || !GetLocalBoolean(world, 7)) return;
    SetLocalNumber(world, 0, 2);
    if (MS_CINEMATIC) SetGlobalBoolean("FB_MEDAL_rescue", TRUE);
    if (MS_CINEMATIC) AddJournalQuestEntry("ms_whiteout", 1, FALSE);
    if (MS_CINEMATIC) CreateObject(OBJECT_TYPE_CREATURE, "ms_clean", StagePosition(-2.8, 73.6, 21.4, 180.0));
    object approach = GetObjectByTag("ms_approach");
    if (GetIsObjectValid(approach)) DestroyObject(approach);
    CreateObject(OBJECT_TYPE_PLACEABLE, "ms_hall", StagePosition(0.0, 72.0, 21.4, 0.0));
    if (!MS_CINEMATIC) SetPlaceableIllumination(GetObjectByTag("ms_lights"), TRUE);
    SetPlaceableIllumination(GetObjectByTag("ms_dispatch"), TRUE);
    if (MS_CINEMATIC) {
        CreateObject(OBJECT_TYPE_PLACEABLE, "ms_giftbox", StagePosition(-1.45, 75.9, 21.4, 20.0));
        CreateObject(OBJECT_TYPE_PLACEABLE, "ms_giftbox", StagePosition(0.05, 76.45, 21.4, 65.0));
    }
    if (MS_BEFORE_MIDNIGHT) {
        AddJournalQuestEntry("ms_before_midnight", 10, FALSE);
        CreateObject(OBJECT_TYPE_PLACEABLE, "ms_route_light", StagePosition(16.3, 54.2, 21.4, 0.0));
    }
    if (MS_CINEMATIC) {
        AssignCommand(GetObjectByTag("ms_pilot"),ActionMoveToLocation(StagePosition(-5.4,70.7,21.4,0.0),FALSE));
        AssignCommand(GetObjectByTag("ms_passenger"),ActionMoveToLocation(StagePosition(7.25,67.8,21.4,0.0),FALSE));
        AssignCommand(GetObjectByTag("ms_passenger2"),ActionMoveToLocation(StagePosition(1.2,76.1,21.4,0.0),FALSE));
    }
    PrintString("[Midnight Signal] rescue party reached the hall");
    Cue(MS_SHUTTLE);
}

void OpenRescueAirlock(object world) {
    object airlock = GetObjectByTag("ms_airlock");
    if (!GetIsObjectValid(airlock)) return;
    SetLocked(airlock, FALSE);
    AssignCommand(airlock, ActionOpenDoor(airlock));
    DelayCommand(0.8, WalkFromAirlock("ms_pilot", 8.5, 62.3, 3.0, 69.5, 180.0, ANIMATION_FIREFORGET_GREETING));
    DelayCommand(2.1, WalkFromAirlock("ms_passenger", 8.6, 62.0, 3.3, 73.1, 200.0, ANIMATION_LOOPING_TALK_INJURED));
    DelayCommand(3.35, WalkFromAirlock("ms_passenger2", 8.6, 62.0, 1.7, 73.9, 20.0, ANIMATION_FIREFORGET_GREETING));
    if (!MS_CINEMATIC) DelayCommand(12.0, FinishRescue(world));
}

void ShowRescueRoute() {
    CreateObject(OBJECT_TYPE_PLACEABLE, "ms_route_light", StagePosition(-1.0, 34.0, 21.4, 0.0));
    CreateObject(OBJECT_TYPE_PLACEABLE, "ms_route_light", StagePosition(-11.6, 37.6, 21.4, 0.0));
    CreateObject(OBJECT_TYPE_PLACEABLE, "ms_route_light", StagePosition(-18.2, 46.7, 21.4, 0.0));
    CreateObject(OBJECT_TYPE_PLACEABLE, "ms_route_light", StagePosition(-11.6, 56.3, 21.4, 0.0));
    CreateObject(OBJECT_TYPE_PLACEABLE, "ms_route_light", StagePosition(-6.5, 33.0, 21.7, 0.0));
    CreateObject(OBJECT_TYPE_PLACEABLE, "ms_route_light", StagePosition(-15.6, 42.0, 21.4, 0.0));
    CreateObject(OBJECT_TYPE_PLACEABLE, "ms_route_light", StagePosition(-16.1, 53.0, 21.4, 0.0));
    CreateObject(OBJECT_TYPE_PLACEABLE, "ms_route_light", StagePosition(-6.5, 61.2, 21.4, 0.0));
}

void StartLanding(object world) {
    if (GetLocalBoolean(world, 7)) return;
    if (MS_CINEMATIC) {
        Cue(MS_INBOUND);
        StartScene("ms_landing");
        return;
    }
    if (MS_RESCUE_LAYOUT) {
        SetLocalBoolean(world, 7, TRUE);
        CreateObject(OBJECT_TYPE_PLACEABLE, "ms_approach", StagePosition(7.5, 63.6, 21.4, 0.0));
        Cue(MS_INBOUND);
        if (MS_RESCUE_RADIO) {
            ApplyEffectAtLocation(DURATION_TYPE_INSTANT, EffectVisualEffect(MS_RESCUE_RADIO),
                                  StagePosition(2.0, 69.0, 22.5, 0.0));
            DelayCommand(0.65, ApplyEffectAtLocation(DURATION_TYPE_INSTANT, EffectVisualEffect(MS_RESCUE_SOUND),
                                                    StagePosition(8.7, 62.0, 22.1, 0.0)));
        } else {
            ApplyEffectAtLocation(DURATION_TYPE_INSTANT, EffectVisualEffect(MS_RESCUE_SOUND),
                                  StagePosition(8.7, 62.0, 22.1, 0.0));
        }
        DelayCommand(3.0, OpenRescueAirlock(world));
        return;
    }
    object shuttle = CreateObject(OBJECT_TYPE_PLACEABLE, "ms_shuttle", StagePosition(0.2, 67.0, 23.8, 0.0));
    if (!GetIsObjectValid(shuttle)) return;
    SetLocalBoolean(world, 7, TRUE);
    Cue(MS_INBOUND);
    int step = 1;
    while (step <= 30) {
        float progress = IntToFloat(step) / 30.0;
        float ease = progress * progress * (3.0 - 2.0 * progress);
        DelayCommand(0.10 * IntToFloat(step), MoveShuttle(shuttle, 67.0 + 4.0 * ease, 23.8 - 2.4 * ease));
        step += 1;
    }
    DelayCommand(3.2, FinishLanding(world));
}

void RemoveFireworks(object burst) {
    if (GetIsObjectValid(burst)) DestroyObject(burst);
}

void FireworksAt(float x, float y, float z) {
    object burst = CreateObject(OBJECT_TYPE_PLACEABLE, "ms_fireworks", StagePosition(x, y, z, 0.0));
    if (!GetIsObjectValid(burst)) return;
    PrintString("[Midnight Signal] fireworks burst");
    DelayCommand(1.05, RemoveFireworks(burst));
}

// Delayed actions can arrive out of sequence if two timers expire on
// the same simulation tick. Never rewind the ship, even after touchdown.
void ApplyFlightSample(object shuttle, int sample, float x, float y, float z, float heading) {
    if (!GetIsObjectValid(shuttle) || sample <= GetLocalNumber(shuttle, 0)) return;
    SetLocalNumber(shuttle, 0, sample);
    AssignCommand(shuttle, ActionJumpToLocation(StagePosition(x, y, z, heading)));
}

// One continuous pass across both radio lines. Schedule at the midpoint
// of the fixed 30 Hz tick to avoid rounding timers onto adjacent ticks.
void FlyPad(object shuttle, int landing) {
    SetLocalNumber(shuttle, 0, 0);
    int step = 1;
    while (step <= 285) {
        float t = IntToFloat(step) / 285.0;
        float u = 1.0 - t;
        float arc = 4.0 * t * u;
        float x = 389.0 - 4.0 * t;
        float y = 48.0 - 19.0 * t;
        float z = 31.5 - 1.5 * t;
        float heading = 170.0;
        if (landing) {
            // Cubic approach with zero horizontal and vertical speed at rest.
            x = 387.0 + 2.2 * arc * u;
            y = 23.0 + 21.0 * u * u * (1.0 + 0.7 * t);
            z = 18.2 + 8.0 * u * u * (1.0 + 0.6 * t);
            heading = 180.0 - 9.0 * u * u + 3.0 * arc;
        }
        DelayCommand((IntToFloat(step) - 0.5) / 30.0,
            ApplyFlightSample(shuttle, step, x, y, z, heading));
        step += 1;
    }
}

void AddPadSnow() {
    if (GetIsObjectValid(GetObjectByTag("ms_pad_snow"))) return;
    // Crosswind through both sightlines, staggered in depth and height.
    // Keep the near field clear of the lens and the runway lamps.
    CreateObject(OBJECT_TYPE_PLACEABLE, "ms_pad_snow", StagePosition(372.0, 15.0, 27.0, 0.0));
    CreateObject(OBJECT_TYPE_PLACEABLE, "ms_pad_snow", StagePosition(378.0, 19.0, 26.0, 0.0));
    CreateObject(OBJECT_TYPE_PLACEABLE, "ms_pad_snow", StagePosition(371.0, 22.0, 26.0, 0.0));
    CreateObject(OBJECT_TYPE_PLACEABLE, "ms_pad_snow", StagePosition(378.0, 14.0, 26.0, 0.0));
    CreateObject(OBJECT_TYPE_PLACEABLE, "ms_pad_snow", StagePosition(390.0, 37.0, 28.0, 0.0));
    CreateObject(OBJECT_TYPE_PLACEABLE, "ms_pad_snow", StagePosition(386.0, 38.0, 32.0, 0.0));
    CreateObject(OBJECT_TYPE_PLACEABLE, "ms_pad_snow", StagePosition(382.0, 30.0, 32.0, 0.0));
    CreateObject(OBJECT_TYPE_PLACEABLE, "ms_pad_snow", StagePosition(378.0, 23.0, 31.0, 0.0));
    CreateObject(OBJECT_TYPE_PLACEABLE, "ms_pad_snow", StagePosition(376.0, 19.0, 30.0, 0.0));
    CreateObject(OBJECT_TYPE_PLACEABLE, "ms_pad_snow", StagePosition(381.0, 22.0, 22.0, 0.0));
    CreateObject(OBJECT_TYPE_PLACEABLE, "ms_pad_snow", StagePosition(374.0, 26.0, 24.0, 0.0));
    CreateObject(OBJECT_TYPE_PLACEABLE, "ms_pad_snow", StagePosition(369.0, 15.0, 25.0, 0.0));
}

void RunwayLight(float x, float y) {
    location position = StagePosition(x, y, 18.2, 0.0);
    object marker = CreateObject(OBJECT_TYPE_PLACEABLE, "ms_runway_light", position);
    SetPlaceableIllumination(marker, TRUE);
    CreateObject(OBJECT_TYPE_PLACEABLE, "ms_pad_lamp", position);
}

void PositionCelebrants() {
    object pilot = GetObjectByTag("ms_pilot");
    object technician = GetObjectByTag("ms_passenger");
    object courier = GetObjectByTag("ms_passenger2");
    AssignCommand(pilot,ClearAllActions());
    AssignCommand(technician,ClearAllActions());
    AssignCommand(courier,ClearAllActions());
    AssignCommand(pilot, ActionMoveToLocation(StagePosition(-0.2, 72.8, 21.4, 0.0), FALSE));
    AssignCommand(technician, ActionMoveToLocation(StagePosition(1.0, 73.8, 21.4, 0.0), FALSE));
    AssignCommand(courier, ActionMoveToLocation(StagePosition(-0.1, 74.9, 21.4, 0.0), FALSE));
    AssignCommand(pilot, ActionDoCommand(SetFacing(155.0)));
    AssignCommand(technician, ActionDoCommand(SetFacing(125.0)));
    AssignCommand(courier, ActionDoCommand(SetFacing(205.0)));
}

void StageScene(object world, int cue) {
    PrintString("[Midnight Signal] scene action=" + IntToString(cue));
    object shuttle = GetObjectByTag("ms_shuttle");
    if (cue == 1) {
        AddPadSnow();
        if (GetIsObjectValid(shuttle)) DestroyObject(shuttle);
        shuttle = CreateObject(OBJECT_TYPE_PLACEABLE, "ms_shuttle", StagePosition(389.0, 48.0, 31.5, 170.0));
        FlyPad(shuttle, FALSE);
    } else if (cue == 2) {
        DelayCommand(2.6, ApplyEffectAtLocation(DURATION_TYPE_INSTANT, EffectVisualEffect(MS_RADIO_STATIC),
                                                StagePosition(377.0, 14.0, 23.0, 0.0)));
    } else if (cue == 3) {
        if (GetIsObjectValid(shuttle)) DestroyObject(shuttle);
    } else if (cue == 4) {
        SetLocalBoolean(world, 7, TRUE);
        AddPadSnow();
        if (!GetIsObjectValid(shuttle))
            shuttle = CreateObject(OBJECT_TYPE_PLACEABLE, "ms_shuttle", StagePosition(387.0, 44.0, 26.2, 171.0));
        FlyPad(shuttle, TRUE);
    } else if (cue == 5) {
        // Stage everyone on the far side of the door while the camera
        // is still outside. Only start their walk once the door opens.
        StagePassenger("ms_pilot", 8.5, 62.3);
        StagePassenger("ms_passenger", 9.8, 61.65);
        StagePassenger("ms_passenger2", 9.1, 60.15);
        ClearSnow();
    } else if (cue == 6) {
        OpenRescueAirlock(world);
    } else if (cue == 7) {
        FinishRescue(world);
    } else if (cue == 8) {
        SetLocalNumber(world, 0, 4);
        PositionCelebrants();
    } else if (cue == 9) {
        ApplyEffectAtLocation(DURATION_TYPE_INSTANT, EffectVisualEffect(MS_RESCUE_RADIO),
                              StagePosition(-1.3, 73.0, 22.8, 0.0));
    } else if (cue == 10) {
        CreateObject(OBJECT_TYPE_PLACEABLE, "ms_final_lamp", StagePosition(-1.0, 72.8, 21.4, 0.0));
        FireworksAt(384.0, 24.0, 28.2);
        DelayCommand(0.55, FireworksAt(389.1, 28.0, 29.1));
        DelayCommand(1.3, FireworksAt(379.5, 22.0, 29.7));
        DelayCommand(2.4, FireworksAt(387.3, 22.4, 31.5));
        DelayCommand(3.2, FireworksAt(382.7, 29.2, 30.4));
        DelayCommand(4.0, FireworksAt(390.4, 26.8, 31.0));
    } else if (cue == 11) {
        AssignCommand(GetObjectByTag("ms_pilot"), ActionPlayAnimation(ANIMATION_FIREFORGET_GREETING, 1.0, 2.0));
        AssignCommand(GetObjectByTag("ms_passenger"), ActionPlayAnimation(ANIMATION_FIREFORGET_GREETING, 1.0, 2.0));
    } else if (cue == 12) {
        CreateObject(OBJECT_TYPE_PLACEABLE, "ms_starweird", StagePosition(10.7, 60.55, 22.13, 0.0));
        CreateObject(OBJECT_TYPE_PLACEABLE, "ms_arg_rim", StagePosition(8.9, 62.95, 23.46, 0.0));
    } else if (cue == 13) {
        ExecuteScript("ms_arg_clear", OBJECT_SELF);
    } else if (cue == 14) {
        SetLocalBoolean(world, 13, TRUE);
        if (MS_CINEMATIC) SetGlobalBoolean("FB_MEDAL_echo", TRUE);
        DelayCommand(6.0, DoSinglePlayerAutoSave());
    }
}

void FinishBroadcast(object world) {
    if (Stage(world) != 4) return;
    SetLocalNumber(world, 0, 5);
    SetPlaceableIllumination(GetObjectByTag("ms_final"), TRUE);
    FireworksAt(-3.2, 73.8, 23.4);
    DelayCommand(0.38, FireworksAt(3.1, 73.0, 23.2));
    DelayCommand(0.78, FireworksAt(0.4, 75.4, 23.7));
    Cue(MS_CELEBRATE);
}

int MessagesRecorded(object world) {
    return GetLocalBoolean(world, 14) && GetLocalBoolean(world, 15) && GetLocalBoolean(world, 16);
}

void UpdateBroadcastJournal(object world) {
    int messages = MessagesRecorded(world);
    int power = GetLocalBoolean(world, 18);
    AddJournalQuestEntry("ms_before_midnight", messages ? (power ? 40 : 20) : (power ? 30 : 10), FALSE);
}

void RecordMessage(object world, string tag) {
    int note = (tag == "ms_pilot") ? 14 : ((tag == "ms_passenger") ? 15 : 16);
    if (Stage(world) < 2) { if (MS_NONBLOCKING) Cue(MS_CHAPTER_WAITING); return; }
    // Give the main recording priority. Only repeat visits can hand over gifts.
    if (MS_CINEMATIC && GetLocalBoolean(world, note) && Stage(world) != 4) {
        object sack = GetObjectByTag("ms_spares");
        if (GetIsObjectValid(sack)) {
            int delivery = GetLocalNumber(sack, 1);
            if (delivery > 0 && delivery < 4) {
                ExecuteScript("ms_santa", OBJECT_SELF);
                return;
            }
        }
    }
    if (Stage(world) > 2 || GetLocalBoolean(world, note)) {
        if (MS_NONBLOCKING) Cue(MS_CHAPTER_RECORDED);
        return;
    }
    SetLocalBoolean(world, note, TRUE);
    SetLocalBoolean(OBJECT_SELF, 0, TRUE);
    PrintString("[Midnight Signal] recorded message: " + tag);
    UpdateBroadcastJournal(world);
    if (MS_NONBLOCKING) {
        int line = (note == 14) ? MS_PILOT_MESSAGE : ((note == 15) ? MS_TECH_MESSAGE : MS_COURIER_MESSAGE);
        BarkString(OBJECT_SELF, line);
    }
}

void PrepareBroadcast(object world, string tag) {
    int stage = Stage(world);
    if (stage < 2) { Cue(MS_PENDING); return; }
    if (tag == "ms_greeting") {
        if (stage >= 3) {
            Cue(MS_CHAPTER_PREVIEW);
            if (MS_CINEMATIC && stage != 4) { SetGlobalBoolean("FB_SHOW_OFF",TRUE); StartScene("ms_preview"); }
            return;
        }
        if (!MessagesRecorded(world)) {
            Cue(GetLocalBoolean(world, 18) ? MS_CHAPTER_NEED_MESSAGES : MS_CHAPTER_TASKS);
        } else if (!GetLocalBoolean(world, 18)) {
            Cue(MS_CHAPTER_NEED_POWER);
        } else {
            SetLocalNumber(world, 0, 3);
            AddJournalQuestEntry("ms_before_midnight", 50, FALSE);
            SetPlaceableIllumination(OBJECT_SELF, TRUE);
            PrintString("[Midnight Signal] broadcast recording prepared");
            if (MS_CINEMATIC) SetGlobalBoolean("FB_MEDAL_studio", TRUE);
            Cue(MS_CHAPTER_PREVIEW);
            if (MS_CINEMATIC) { SetGlobalBoolean("FB_SHOW_OFF",TRUE); StartScene("ms_preview"); }
        }
        return;
    }
    if (GetLocalBoolean(world, 18)) { Cue(MS_CHAPTER_POWER); return; }
    if (tag == "ms_coupling") {
        if (GetLocalBoolean(world, 17)) { Cue(MS_CHAPTER_COUPLING); return; }
        SetLocalBoolean(world, 17, TRUE);
        PrintString("[Midnight Signal] antenna coupling taken");
        DestroyObject(OBJECT_SELF);
        Cue(MS_CHAPTER_COUPLING);
        return;
    }
    if (!GetLocalBoolean(world, 17)) { Cue(MS_CHAPTER_NEED_COUPLING); return; }
    location cradle = StagePosition(22.4, 54.7, 21.4, 270.0);
    object installed = CreateObject(OBJECT_TYPE_PLACEABLE, "ms_installed", cradle);
    if (!GetIsObjectValid(installed)) return;
    if (MS_CINEMATIC) RepairAt(StagePosition(22.4,54.7,22.28,0.0));
    SetLocalBoolean(world, 18, TRUE);
    if(MS_CINEMATIC) CreateObject(OBJECT_TYPE_PLACEABLE,"ms_heat_lamp",StagePosition(-5.95,70.7,21.45,0.0));
    SetPlaceableIllumination(OBJECT_SELF, TRUE);
    CreateObject(OBJECT_TYPE_PLACEABLE, "ms_beacon_glow", StagePosition(23.1, 54.6, 21.4, 0.0));
    PrintString("[Midnight Signal] antenna coupling installed");
    UpdateBroadcastJournal(world);
    Cue(MS_CHAPTER_POWER);
}

void main() {
    object world = GetModule();
    int stage = Stage(world);
    string tag = GetTag(OBJECT_SELF);
    if (MS_CINEMATIC && GetScriptParameter(1) > 0) {
        StageScene(world, GetScriptParameter(1));
        return;
    }
    if (tag == "ms_log" || tag == "ms_map" || tag == "ms_cargo") {
        if (MS_CINEMATIC && tag == "ms_cargo" && stage < 2) { Cue(MS_PENDING); return; }
        if (tag == "ms_log") { SetLocalBoolean(world, 10, TRUE); Cue(MS_JOURNAL); }
        if (tag == "ms_map") { SetLocalBoolean(world, 11, TRUE); Cue(MS_DIAGRAM); }
        if (tag == "ms_cargo") {
            if (!GetLocalBoolean(world,12) && GetLocalBoolean(world,10) && GetLocalBoolean(world,11)) {
                object shadow=CreateObject(OBJECT_TYPE_PLACEABLE,"ms_glimpse",StagePosition(8.7,62.2,22.17,0.0));
                DelayCommand(2.4,DestroyObject(shadow));
                ApplyEffectAtLocation(DURATION_TYPE_INSTANT,EffectVisualEffect(MS_RADIO_STATIC),GetLocation(OBJECT_SELF));
            }
            SetLocalBoolean(world,12,TRUE);
            Cue(MS_CARGO);
        }
        return;
    }
    if (tag == "ms_archive") {
        if(stage==3 && GetLocalBoolean(world,10) && GetLocalBoolean(world,11) && GetLocalBoolean(world,12)){
            SetGlobalBoolean("FB_SHOW_ECHO",TRUE);
            Cue(MS_GN_FAINT);
            return;
        }
        if (stage != 5 || !GetLocalBoolean(world, 10) || !GetLocalBoolean(world, 11) || !GetLocalBoolean(world, 12)) {
            Cue(MS_SILENT);
        } else if (!GetLocalBoolean(world, 13)) {
            if (MS_CINEMATIC) StartScene("ms_epilogue");
            else {
                SetLocalBoolean(world, 13, TRUE);
                Cue(MS_ARCHIVE);
            }
        } else {
            Cue(MS_RECORDED);
        }
        return;
    }
    if (tag == "ms_brief") {
        if (MS_CINEMATIC && stage == 0 && !GetLocalBoolean(world, 20) && CrewPresent()) {
            StartScene("ms_intro");
            return;
        }
        if (stage == 0) Cue(MS_BRIEF);
        if (stage == 1) Cue(MS_FIRST);
        if (stage == 2) Cue(MS_SHUTTLE);
        if (stage == 3) Cue(MS_BEFORE_MIDNIGHT ? MS_CHAPTER_SCHEDULE : MS_READY);
        if (stage == 5) Cue(MS_COMPLETE);
        return;
    }
    if (MS_BEFORE_MIDNIGHT) {
        if (tag == "ms_pilot" || tag == "ms_passenger" || tag == "ms_passenger2") {
            RecordMessage(world, tag);
            return;
        }
        if (tag == "ms_greeting" || tag == "ms_coupling" || tag == "ms_socket") {
            PrepareBroadcast(world, tag);
            return;
        }
        if (tag == "ms_lights" && stage >= 2) {
            Cue(stage >= 3 ? MS_CHAPTER_SCHEDULE : MS_CHAPTER_TASKS);
            return;
        }
    }
    if (!CrewPresent()) { Cue(MS_CREW); return; }
    if (tag == "ms_relay" || tag == "ms_heat") {
        if (stage > 0) { Cue(MS_FIRST); return; }
        int relay = tag == "ms_relay";
        if (MS_CINEMATIC && !GetLocalBoolean(world, 20)) { StartScene("ms_intro"); return; }
        if (MS_CINEMATIC && !GetLocalBoolean(world, relay ? 1 : 2)) {
            object tuning=GetObjectByTag("ms_tune");
            if (relay && GetIsObjectValid(tuning) && GetLocalNumber(tuning,1)!=2) { Cue(MS_GN_TUNE); return; }
            object fuse=GetObjectByTag("ms_fuse");
            if (!relay && GetIsObjectValid(fuse) && !GetLocalBoolean(fuse,1)) { Cue(MS_GN_BURN); return; }
            if (relay) {
                RepairAt(StagePosition(2.8,30.46,22.8,0.0));
                CreateObject(OBJECT_TYPE_PLACEABLE, "ms_power_lamp", StagePosition(2.8, 30.35, 21.4, 0.0));
                ApplyEffectAtLocation(DURATION_TYPE_INSTANT, EffectVisualEffect(MS_RESCUE_RADIO),
                                      StagePosition(2.8, 30.35, 22.2, 0.0));
            } else {
                RepairAt(StagePosition(5.52,37.5,22.2,0.0));
                CreateObject(OBJECT_TYPE_PLACEABLE, "ms_heat_lamp", GetLocation(GetObjectByTag("ms_heat")));
                ApplyEffectAtLocation(DURATION_TYPE_INSTANT, EffectVisualEffect(MS_HEATER_SOUND),
                                      StagePosition(5.7, 37.5, 22.0, 0.0));
                object steam=CreateObject(OBJECT_TYPE_PLACEABLE,"ms_steam",StagePosition(4.43,37.5,21.5,0.0));
                DelayCommand(4.0,DestroyObject(steam));
                ClearSnow();
            }
        }
        SetLocalBoolean(world, relay ? 1 : 2, TRUE);
        SetPlaceableIllumination(OBJECT_SELF, TRUE);
        if (GetLocalBoolean(world, 1) && GetLocalBoolean(world, 2)) {
            SetLocalNumber(world, 0, 1);
            if (MS_CINEMATIC) SetGlobalBoolean("FB_MEDAL_lights", TRUE);
            ClearSnow();
            if (MS_RESCUE_LAYOUT) ShowRescueRoute();
            if (MS_CINEMATIC) AddJournalQuestEntry("ms_before_midnight", 4, FALSE);
            Cue(MS_FIRST);
        } else {
            if (MS_CINEMATIC) AddJournalQuestEntry("ms_before_midnight", relay ? 2 : 3, FALSE);
            Cue(relay ? MS_RELAY : MS_HEAT);
        }
        return;
    }
    if (tag == "ms_beacon_a" || tag == "ms_beacon_b") {
        if (stage < 1) { Cue(MS_PENDING); return; }
        if (stage > 1) { Cue(MS_SHUTTLE); return; }
        int first = tag == "ms_beacon_a";
        if (MS_RESCUE_LAYOUT && !GetLocalBoolean(world, first ? 3 : 4)) {
            CreateObject(OBJECT_TYPE_PLACEABLE, "ms_beacon_glow", GetLocation(GetObjectByTag(tag)));
            if (!MS_CINEMATIC)
                SetPlaceableIllumination(GetObjectByTag(first ? "ms_lane_w" : "ms_lane_e"), TRUE);
            if (MS_CINEMATIC) {
                float x = first ? 380.0 : 394.0;
                RunwayLight(x, 19.2);
                DelayCommand(0.33,RunwayLight(x, 25.0));
                DelayCommand(0.66,RunwayLight(x, 31.0));
            }
        }
        SetLocalBoolean(world, first ? 3 : 4, TRUE);
        SetPlaceableIllumination(OBJECT_SELF, TRUE);
        if (MS_CINEMATIC && GetLocalBoolean(world, 3) && GetLocalBoolean(world, 4))
            AddJournalQuestEntry("ms_before_midnight", 5, FALSE);
        Cue(first ? MS_BEACON_A : MS_BEACON_B);
        return;
    }
    if (tag == "ms_dispatch") {
        if (stage < 1) { Cue(MS_PENDING); return; }
        if (stage > 1) { Cue(MS_SHUTTLE); return; }
        if (!GetLocalBoolean(world, 3) || !GetLocalBoolean(world, 4)) { Cue(MS_BEACONS); return; }
        StartLanding(world);
        return;
    }
    if (tag == "ms_lights" || tag == "ms_greeting") {
        if (stage < 2) { Cue(MS_PENDING); return; }
        if (stage > 2) { Cue(MS_READY); return; }
        int lights = tag == "ms_lights";
        if (lights && !GetLocalBoolean(world, 5) && !MS_RESCUE_LAYOUT) {
            object display = CreateObject(OBJECT_TYPE_PLACEABLE, "ms_hall", StagePosition(0.0, 71.8, 21.4, 0.0));
            if (!GetIsObjectValid(display)) return;
        }
        SetLocalBoolean(world, lights ? 5 : 6, TRUE);
        SetPlaceableIllumination(OBJECT_SELF, TRUE);
        if (GetLocalBoolean(world, 5) && GetLocalBoolean(world, 6)) {
            SetLocalNumber(world, 0, 3);
            Cue(MS_READY);
        } else {
            Cue(lights ? MS_LIGHTS : MS_MESSAGE);
        }
        return;
    }
    if (tag == "ms_final") {
        if (stage < 3) { Cue(MS_PENDING); return; }
        if (stage == 5) { Cue(MS_COMPLETE); return; }
        if (stage == 4) { return; }
        if (!MS_FINALE_OPEN) { Cue(MS_CLOSED); return; }
        if (MS_CINEMATIC) { SetGlobalBoolean("FB_SHOW_OFF",TRUE); StartScene("ms_finale"); return; }
        SetLocalNumber(world, 0, 4);
        Cue(MS_THREE);
        DelayCommand(1.0, Cue(MS_TWO));
        DelayCommand(2.0, Cue(MS_ONE));
        DelayCommand(3.0, FinishBroadcast(world));
    }
}
