void main() {
    object world = GetModule();
    if (GetLocalNumber(world, 0) == 1) SetLocalBoolean(world, 7, FALSE);
}
