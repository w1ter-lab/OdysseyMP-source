// Unpack and rebuild: VM reverses XYZ on both member reads and vector argument pop.
void LookAtTarget(object target) {
    if (!GetIsObjectValid(target)) return;
    vector v=GetPosition(target);
    SetFacingPoint(Vector(v.x,v.y,v.z));
}
void WorkAt(object who, string tag, float x, float y, int anim) {
    if (!GetIsObjectValid(who) || GetCurrentAction(who)!=ACTION_QUEUEEMPTY || GetIsInConversation(who)) return;
    object prop=GetObjectByTag(tag);
    if (!GetIsObjectValid(prop)) return;
    location spot=Location(Vector(21.4,y,x),0.0);
    if (GetDistanceBetweenLocations(GetLocation(who),spot)>1.25)
        AssignCommand(who,ActionMoveToLocation(spot,FALSE));
    AssignCommand(who,ActionDoCommand(LookAtTarget(prop)));
    AssignCommand(who,ActionPlayAnimation(anim,1.0,2.7));
}
void main() {
    object world = GetModule();
    if (OBJECT_SELF==world && GetLocalBoolean(world,20) && GetLocalNumber(world,0)<2) {
        object bot=GetObjectByTag("ms_service");
        if (GetIsObjectValid(bot) && GetCurrentAction(bot)==ACTION_QUEUEEMPTY) {
            SetLocalBoolean(bot,1,!GetLocalBoolean(bot,1));
            if(GetLocalBoolean(bot,1)) AssignCommand(bot,ActionMoveToLocation(Location(Vector(21.4,37.5,2.4),0.0),FALSE));
            else AssignCommand(bot,ActionMoveToLocation(Location(Vector(21.4,35.0,-1.0),0.0),FALSE));
        }
    }
    // Never queue behind a scene.
    int stage = GetLocalNumber(world,0);
    if (OBJECT_SELF==world && (stage==2 || stage==3 || stage==5)) {
        object bench=GetObjectByTag("ms_bench_e");
        object tech=GetObjectByTag("ms_passenger");
        object courier=GetObjectByTag("ms_passenger2");
        if (!GetIsObjectValid(bench) || !GetIsObjectValid(tech) || !GetIsObjectValid(courier)) return;
        if (GetLocalBoolean(GetObjectByTag("ms_snap"),1) || GetLocalBoolean(bench,1) || GetIsInConversation(GetObjectByTag("ms_crew"))) return;
        int line=(GetLocalNumber(bench,8)+1)%4;
        SetLocalNumber(bench,8,line);
        object cleaner=GetObjectByTag("ms_clean");
        if (GetIsObjectValid(cleaner) && GetLocalNumber(cleaner,1)==0 && GetCurrentAction(cleaner)==ACTION_QUEUEEMPTY)
            AssignCommand(cleaner,ActionMoveToLocation(Location(Vector(21.4,line<2?73.5:70.25,line<2?-2.8:-3.6),0.0),FALSE));
        if (stage==3 && !GetLocalBoolean(bench,9) && line==2) {
            SetLocalBoolean(bench,9,TRUE);
            BarkString(OBJECT_INVALID,MS_GN_BANTER);
        }
        if (stage==5 && !GetLocalBoolean(bench,10) && line==1) {
            SetLocalBoolean(bench,10,TRUE);
            BarkString(OBJECT_INVALID,MS_GN_BANTER_B);
        }
        WorkAt(GetObjectByTag("ms_pilot"),"ms_greeting",-5.4,70.7,line%2==0 ? ANIMATION_LOOPING_LISTEN : ANIMATION_LOOPING_TALK_NORMAL);
        WorkAt(tech,"ms_dispatch",7.25,67.8,line==2 ? ANIMATION_FIREFORGET_HEAD_TURN_LEFT : ANIMATION_LOOPING_USE_COMPUTER);
        if (line==3 && GetLocalBoolean(world,16))
            WorkAt(courier,"ms_tea_table",2.65,75.2,ANIMATION_FIREFORGET_GREETING);
        else WorkAt(courier,"ms_bags",1.2,76.1,line%2==0 ? ANIMATION_LOOPING_GET_LOW : ANIMATION_FIREFORGET_HEAD_TURN_LEFT);
        return;
    }
    if (GetLocalNumber(world, 0) != 0 || GetLocalBoolean(world, 20)) return;
    // The Co-op script policy exposes guest PCs to placeable interaction scripts.
    // Evaluate the same rule as the intercom rather than the module AI policy.
    if (OBJECT_SELF == world) {
        ExecuteScript("ms_intro_tick", GetObjectByTag("ms_brief"));
        return;
    }
    object host = GetFirstPC();
    object anchor = GetObjectByTag("ms_crew");
    if (!GetIsObjectValid(host) || !GetIsObjectValid(anchor) || GetIsInConversation(anchor)) return;
    object area = GetArea(anchor);
    object member = GetFirstObjectInArea(area, OBJECT_TYPE_CREATURE);
    while (GetIsObjectValid(member)) {
        if (GetObjectType(member) == OBJECT_TYPE_CREATURE &&
            member != host && member != GetPartyMemberByIndex(0) && GetIsPC(member)) {
            AssignCommand(anchor, ActionStartConversation(host, "ms_intro", FALSE, 0, TRUE));
            return;
        }
        member = GetNextObjectInArea(area, OBJECT_TYPE_CREATURE);
    }
}
