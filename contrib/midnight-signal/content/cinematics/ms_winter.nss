// Unpack and rebuild: VM reverses XYZ on both member reads and vector argument pop.
void LookAtTarget(object target) {
    if (!GetIsObjectValid(target)) return;
    vector v=GetPosition(target);
    SetFacingPoint(Vector(v.x,v.y,v.z));
}
void Say(int line) {
    PrintString("[Midnight Signal] cue=" + IntToString(line));
    BarkString(OBJECT_INVALID, line);
}
location At(float x, float y, float z) { return Location(Vector(z,y,x),180.0); }
void Pulse(object box, int round, int ticks) {
    if (GetLocalNumber(box,3)!=round || !GetLocalNumber(box,1)) return;
    if (ticks<=0) { SetLocalNumber(box,1,0); Say(MS_GN_LOSE); return; }
    int open = !GetLocalBoolean(box,4);
    SetLocalBoolean(box,4,open);
    SetLocalBoolean(box,9,FALSE);
    PlaySound(open ? "ms_bass" : "ms_chime");
    Say(open ? MS_GN_LOWBEEP : MS_GN_HIGHBEEP);
    DelayCommand(3.0,Pulse(box,round,ticks-1));
}
void Race(object start, object a, object b, int ticks) {
    float da=GetDistanceBetweenLocations(GetLocation(a),At(-3.4,65.1,21.4));
    float db=GetDistanceBetweenLocations(GetLocation(b),At(-3.4,66.1,21.4));
    if (da<1.1 || db<1.1 || ticks<=0) {
        if (da<1.1 || db<1.1) Say(da<db ? MS_GN_FINISH : MS_GN_FINISHB);
        DestroyObject(a); DestroyObject(b);

        return;
    }
    DelayCommand(0.25,Race(start,a,b,ticks-1));
}
void Pose(object who,float x,float y) {
    if (!GetIsObjectValid(who)) return;
    if (GetDistanceBetweenLocations(GetLocation(who),At(0.0,72.0,21.4))>11.0) return;
    AssignCommand(who,ActionMoveToLocation(At(x,y,21.4),TRUE));
    AssignCommand(who,ActionDoCommand(SetFacing(180.0)));
}
void Snapshot(object snap) {
    SetLocalBoolean(snap,1,FALSE);
    object anchor=GetObjectByTag("ms_crew");
    if (!GetIsInConversation(anchor) && GetLocalNumber(GetModule(),0)!=4)
        AssignCommand(anchor,ActionStartConversation(GetFirstPC(),"ms_photo",FALSE,0,TRUE));
}
void Curtain(object bench, int serial) {
    if (GetLocalNumber(bench,4)!=serial || GetLocalBoolean(bench,1)) return;
    if (GetLocalNumber(GetModule(),0)==4) return;
    object dancer=GetObjectByTag("ms_pilot");
    AssignCommand(dancer,ActionMoveToLocation(At(-5.4,70.7,21.4),FALSE));
    AssignCommand(GetObjectByTag("ms_passenger"),ActionMoveToLocation(At(7.25,67.8,21.4),FALSE));
    AssignCommand(GetObjectByTag("ms_passenger2"),ActionMoveToLocation(At(1.2,76.1,21.4),FALSE));
}
// The stock dance rocks side to side. Add a visible cue that matches the prompt.
void TurnStep(object bench, object dancer, int serial, float start, int step, location floorSpot) {
    if (!GetIsObjectValid(dancer) || GetLocalNumber(bench,4)!=serial ||
        GetLocalNumber(GetModule(),0)==4 || GetDistanceBetweenLocations(GetLocation(dancer),floorSpot)>0.3) return;
    float t=IntToFloat(step)/30.0;
    float heading=start + 360.0*t*t*(3.0-2.0*t);
    if (step==30) heading=start;
    AssignCommand(dancer,SetFacing(heading));
    if (step<30) DelayCommand(0.05,TurnStep(bench,dancer,serial,start,step+1,floorSpot));
}
void Beat(object bench, int step, int serial) {
    if (GetLocalNumber(bench,4)!=serial) return;
    if (!GetLocalBoolean(bench,1)) return;
    if (GetLocalNumber(GetModule(),0)==4) {
        SetLocalBoolean(bench,1,FALSE);
        return;
    }
    if (step>=15) {
        SetLocalBoolean(bench,1,FALSE);
        if (GetLocalNumber(bench,3)>=6) {
            Say(MS_GN_MOVED);
            PlaySound("ms_chime");
            AssignCommand(GetObjectByTag("ms_passenger"),ActionPlayAnimation(ANIMATION_FIREFORGET_GREETING,1.0,1.5));
            AssignCommand(GetObjectByTag("ms_pilot"),ActionPlayAnimation(ANIMATION_FIREFORGET_BOW,1.0,1.5));
        } else Say(MS_GN_RETRY);
        DelayCommand(2.0,Curtain(bench,serial));
        return;
    }
    int wave=1+step/5;
    int beatIndex=step%5;
    int spin=beatIndex==4 || (wave==1 && (beatIndex==0 || beatIndex==2)) ||
             (wave==2 && (beatIndex==0 || beatIndex==1)) ||
             (wave==3 && (beatIndex==1 || beatIndex==3));
    SetLocalNumber(bench,6,wave);
    SetLocalNumber(bench,7,spin ? 1 : 2);
    if (beatIndex==0) AssignCommand(GetObjectByTag("ms_passenger2"),ActionPlayAnimation(ANIMATION_FIREFORGET_GREETING,1.0,1.5));
    object dancer=GetObjectByTag("ms_pilot");
    SetLocalBoolean(bench,5,FALSE);
    SetLocalBoolean(bench,2,spin);
    PlaySound(spin ? "ms_chime" : "ms_bass");
    if (spin) {
        AssignCommand(dancer,ActionPlayAnimation(ANIMATION_LOOPING_DANCE,1.0,2.4));
        TurnStep(bench,dancer,serial,GetFacing(dancer),0,GetLocation(dancer));
    }
    else AssignCommand(dancer,ActionPlayAnimation(ANIMATION_FIREFORGET_BOW,1.0,1.5));
    Say(spin ? MS_GN_MOVEA : MS_GN_MOVEB);
    DelayCommand(4.0-0.35*IntToFloat(wave),Beat(bench,step+1,serial));
}
void main() {
    string tag=GetTag(OBJECT_SELF);
    object user=GetLastUsedBy();
    object pilot=GetObjectByTag("ms_pilot");
    object world=GetModule();
    object box=GetObjectByTag("ms_drift");
    object mop=GetObjectByTag("ms_clean");
    int phase=GetLocalNumber(world,0);
    if (tag=="ms_back") {
        AssignCommand(user,JumpToLocation(At(6.7,71.9,21.4)));
        Say(MS_GN_IN);
        return;
    }
    if (phase<2 || phase==4) { Say(MS_GN_WAIT); return; }
    if (tag=="ms_flight_case") {
        if (!GetLocalBoolean(box,5)) {
            CreateObject(OBJECT_TYPE_PLACEABLE,"ms_route_light",At(369.0,25.0,18.3));
            CreateObject(OBJECT_TYPE_PLACEABLE,"ms_pad_snow",At(364.0,30.0,24.0));
            CreateObject(OBJECT_TYPE_PLACEABLE,"ms_pad_snow",At(359.0,26.0,24.0));
            SetLocalBoolean(box,5,TRUE);
        }
        AssignCommand(user,JumpToLocation(At(367.0,25.0,18.11)));
        Say(MS_GN_OUT);
    } else if (tag=="ms_watch") {
        if (!GetLocalBoolean(box,6)) {
            SetLocalBoolean(box,6,TRUE);
            AddJournalQuestEntry("ms_whiteout",2,FALSE);
            CreateObject(OBJECT_TYPE_PLACEABLE,"ms_route_light",GetLocation(OBJECT_SELF));
        }
        Say(GetLocalBoolean(world,10) && GetLocalBoolean(box,7) ? MS_GN_ECHOICE : MS_GN_WEST);
    } else if (tag=="ms_ice") {
        if (!GetLocalBoolean(box,6)) { Say(MS_GN_SEARCH); return; }
        if (!GetIsObjectValid(GetObjectByTag("ms_frost"))) {
            CreateObject(OBJECT_TYPE_CREATURE,"ms_frost",At(364.0,35.0,18.11));
            SetLocalBoolean(box,7,TRUE);
            AddJournalQuestEntry("ms_whiteout",3,FALSE);
            PlaySound("ms_chime");
        }
        Say(MS_GN_THAW);
    } else if (tag=="ms_drift") {
        if (!GetLocalBoolean(box,8)) { Say(MS_GN_LOCKED); return; }
        if (GetLocalNumber(box,1)) return;
        int round=GetLocalNumber(box,3)+1;
        SetLocalNumber(box,3,round);
        SetLocalNumber(box,1,3);
        SetLocalNumber(box,2,0);
        SetLocalBoolean(box,4,FALSE);
        SetLocalBoolean(box,9,FALSE);
        Say(MS_GN_READY);
        DelayCommand(3.0,Pulse(box,round,8));
    } else if (tag=="ms_frost") {
        if (!GetLocalBoolean(box,8)) AddJournalQuestEntry("ms_whiteout",4,FALSE);
        SetLocalBoolean(box,8,TRUE);
        int left=GetLocalNumber(box,1);
        if (!left) { Say(MS_GN_FOUND); return; }
        if (GetLocalBoolean(box,9)) return;
        int hit=GetLocalBoolean(box,4);
        int points=GetLocalNumber(box,2)+hit;
        SetLocalNumber(box,2,points);
        SetLocalNumber(box,1,left-1);
        if (hit) SetLocalBoolean(box,9,TRUE);
        if (!GetIsObjectValid(user)) user=GetPCSpeaker();
        AssignCommand(user,PlayAnimation(hit ? ANIMATION_FIREFORGET_THROW_HIGH : ANIMATION_FIREFORGET_THROW_LOW,1.0,1.0));
        if (points>=2) {
            SetLocalNumber(box,1,0);
            SetGlobalBoolean("FB_MEDAL_snow",TRUE);
            Say(MS_GN_WIN);
        } else if (left==1) Say(MS_GN_LOSE);
        else Say(hit ? MS_GN_HIT : MS_GN_MISS);
    } else if (tag=="ms_clean" || tag=="ms_bags") {
        int state=GetLocalNumber(mop,1);
        if (state>=3) { Say(MS_GN_SWEEP); return; }
        if (tag=="ms_bags" && state>=1) { SetLocalNumber(mop,1,2); AddJournalQuestEntry("ms_clutter",2,FALSE); Say(MS_GN_PAPER); }
        else if (state<2) { SetLocalNumber(mop,1,1); AddJournalQuestEntry("ms_clutter",1,FALSE); Say(MS_GN_THEFT); }
        else {
            SetLocalNumber(mop,1,3);
            AddJournalQuestEntry("ms_clutter",3,FALSE);
            CreateObject(OBJECT_TYPE_PLACEABLE,"ms_giftbox",At(-1.9,75.5,21.4));
            AssignCommand(mop,ActionMoveToLocation(At(-3.1,76.4,21.4),TRUE));
            SetGlobalBoolean("FB_MEDAL_droid",TRUE);
            Say(MS_GN_RETURN);
        }
    } else if (tag=="ms_tea_table") {
        SetLocalBoolean(OBJECT_SELF,1,!GetLocalBoolean(OBJECT_SELF,1));
        Say(GetLocalBoolean(OBJECT_SELF,1) ? MS_GN_DRINK : MS_GN_DRINKTWO);
        AssignCommand(pilot,ActionPlayAnimation(ANIMATION_FIREFORGET_GREETING,1.0,1.8));
    } else if (tag=="ms_bench_e") {
        if (!GetLocalBoolean(OBJECT_SELF,1)) {
            SetLocalBoolean(OBJECT_SELF,1,TRUE);
            SetLocalBoolean(OBJECT_SELF,2,FALSE);
            SetLocalNumber(OBJECT_SELF,3,0);
            SetLocalBoolean(OBJECT_SELF,5,FALSE);
            SetLocalNumber(OBJECT_SELF,6,1);
            SetLocalNumber(OBJECT_SELF,7,4);
            Say(MS_GN_DANCE);
            int serial=GetLocalNumber(OBJECT_SELF,4)+1;
            SetLocalNumber(OBJECT_SELF,4,serial);
            AssignCommand(pilot,ClearAllActions());
            AssignCommand(pilot,ActionMoveToLocation(At(3.95,72.05,21.4),FALSE));
            AssignCommand(pilot,ActionDoCommand(LookAtTarget(user)));
            AssignCommand(user,LookAtTarget(pilot));
            object onlooker=GetObjectByTag("ms_passenger");
            object courier=GetObjectByTag("ms_passenger2");
            AssignCommand(onlooker,ActionMoveToLocation(At(0.65,74.8,21.4),FALSE));
            AssignCommand(courier,ActionMoveToLocation(At(-0.75,73.9,21.4),FALSE));
            AssignCommand(onlooker,ActionDoCommand(LookAtTarget(user)));
            AssignCommand(courier,ActionDoCommand(LookAtTarget(user)));
            DelayCommand(5.5,Beat(OBJECT_SELF,0,serial));
        } else if (GetLocalBoolean(OBJECT_SELF,2)) {
            SetLocalBoolean(OBJECT_SELF,2,FALSE);
            SetLocalBoolean(OBJECT_SELF,5,TRUE);
            AssignCommand(user,LookAtTarget(pilot));
            AssignCommand(user,ActionPlayAnimation(ANIMATION_LOOPING_DANCE1,1.0,2.2));
            TurnStep(OBJECT_SELF,user,GetLocalNumber(OBJECT_SELF,4),GetFacing(user),0,GetLocation(user));
            SetLocalNumber(OBJECT_SELF,7,3);
            int points=GetLocalNumber(OBJECT_SELF,3);
            if (points<9) SetLocalNumber(OBJECT_SELF,3,points+1);
            PlaySound("ms_chime");
        } else if (GetLocalNumber(OBJECT_SELF,7)==2 && !GetLocalBoolean(OBJECT_SELF,5)) {
            SetLocalBoolean(OBJECT_SELF,5,TRUE);
            SetLocalNumber(OBJECT_SELF,7,5);
            int earned=GetLocalNumber(OBJECT_SELF,3);
            if (earned>0) SetLocalNumber(OBJECT_SELF,3,earned-1);
            Say(MS_GN_OFFBEAT);
        }
    } else if (tag=="ms_trim") {
        if (!GetLocalBoolean(OBJECT_SELF,1)) {
            CreateObject(OBJECT_TYPE_PLACEABLE,"ms_tree_stars",At(-0.75,76.0,21.4));
            SetLocalBoolean(OBJECT_SELF,1,TRUE);
        }
        Say(MS_GN_DECOR);
    } else if (tag=="ms_snap") {
        if (GetLocalBoolean(OBJECT_SELF,1)) return;
        SetLocalBoolean(OBJECT_SELF,1,TRUE);
        Pose(pilot,-2.0,74.4);
        Pose(GetObjectByTag("ms_passenger"),1.7,74.4);
        Pose(GetObjectByTag("ms_passenger2"),0.4,74.4);
        object area=GetArea(OBJECT_SELF);
        object pc=GetFirstObjectInArea(area,OBJECT_TYPE_CREATURE);
        int n=0;
        while (GetIsObjectValid(pc)) {
            if (GetIsPC(pc)) {
                Pose(pc,-0.65+IntToFloat(n%2)*1.3+IntToFloat(n/2)*1.0,72.5-IntToFloat(n/2)*0.85);
                n++;
            }
            pc=GetNextObjectInArea(area,OBJECT_TYPE_CREATURE);
        }
        DelayCommand(4.0,Snapshot(OBJECT_SELF));
    } else if (tag=="ms_race") {
        if (GetIsObjectValid(GetObjectByTag("ms_fast"))) return;
        object a=CreateObject(OBJECT_TYPE_CREATURE,"ms_fast",At(3.5,65.1,21.4));
        object b=CreateObject(OBJECT_TYPE_CREATURE,"ms_slow",At(3.5,66.1,21.4));
        int sprint=Random(2);
        AssignCommand(a,ActionMoveToLocation(At(-3.4,65.1,21.4),sprint));
        AssignCommand(b,ActionMoveToLocation(At(-3.4,66.1,21.4),!sprint));
        Say(MS_GN_START);
        DelayCommand(0.25,Race(OBJECT_SELF,a,b,40));
    }
}
