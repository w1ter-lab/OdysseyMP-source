void main() {
    object world = GetModule();
    if (GetLocalNumber(world, 0) != 4) return;
    SetLocalNumber(world, 0, 3);
    object lights = GetObjectByTag("ms_final_lamp");
    if (GetIsObjectValid(lights)) DestroyObject(lights);
}
