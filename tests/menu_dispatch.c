/* Container-only integration driver. Use the actual fork/setsid/exec/trace path
 * in an isolated temporary installation. The only omitted UI call is elm_exit. */
#define main menu_main
#define elm_exit no_display_exit
#include "../src/dyn/7h-menu.c"
#undef main
void no_display_exit(void) {}
int main(int argc, char **argv)
{
    const char *d = getenv("SEVENH_D");
    if (argc != 7 || !d || strncmp(d, "/tmp/", 5) || strcmp(argv[1], "--test-tap")) return 2;
    int rc = menu_main(argc, argv);
    if (rc || !UI.exited || UI.touch_dragged) return 3;
    snprintf(UI.scripts_dir, sizeof UI.scripts_dir, "%s/scripts", d);
    activate_current_item();
    return 0;
}
