void main() {
    object figure = GetObjectByTag("ms_starweird");
    object shade = GetObjectByTag("ms_arg_rim");
    if (GetIsObjectValid(figure)) DestroyObject(figure);
    if (GetIsObjectValid(shade)) DestroyObject(shade);
}
