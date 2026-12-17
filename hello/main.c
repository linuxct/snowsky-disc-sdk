#include "../include/display.h"

int main(int argc, char **argv) {
    screen_clear();
    screen_text(180, 118, 7, 0x6eebbd, "Hello,");
    screen_text(180, 190, 7, 0xf3f7fa, "World!");

    if (argc == 2 && !strcmp(argv[1], "--preview")) return screen_preview();
    if (screen_show(1) != 0) return 1;
    sleep(5);
    return 0; /* The DISC restarts its stock UI when we exit. */
}
