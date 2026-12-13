// Keep PlayPazaak off ordinary interactions: the host checks the entire
// script for commands that open a screen, including unreachable branches.
void main() {
    int phase=GetLocalNumber(GetModule(),0);
    if (phase<2 || phase==4) { BarkString(OBJECT_INVALID,MS_GN_WAIT); return; }
    object pilot=GetObjectByTag("ms_pilot");
    if (GetIsObjectValid(pilot)) PlayPazaak(0,"",0,FALSE,pilot);
}
