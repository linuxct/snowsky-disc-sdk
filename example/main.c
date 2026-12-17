/* One snapshot, no DAC, backlight or power changes. */
#include "../include/disc_hw.h"
#include "../include/display.h"
#include <stddef.h>

extern int snprintf(char *, size_t, const char *, ...), usleep(unsigned), close(int);

enum { INK = 0xf3f7fa, MUTED = 0x98b2ca, GREEN = 0x6eebbd, AMBER = 0xffc674 };

int main(int argc, char **argv) {
    int preview = argc == 2 && !strcmp(argv[1], "--preview");
    int uv, temp;
    unsigned brightness;
    if (preview) {
        uv = 3920000;
        temp = 246;
        brightness = 65;
    } else {
        if (disc_hw_battery_voltage_uv(&uv)) uv = 0;
        if (disc_hw_battery_temperature_decic(&temp)) temp = -1000;
        if (disc_hw_backlight_get(&brightness)) brightness = 101;
    }

    char volts[10] = "-- V", degrees[10] = "-- C", light[8] = "--%";
    if (uv > 0 && uv < 9995000) {
        int cv = (uv + 5000) / 10000;
        snprintf(volts, sizeof volts, "%d.%02d V", cv/100, cv%100);
    }
    if (temp >= -999 && temp <= 999) {
        int t = temp < 0 ? -temp : temp;
        snprintf(degrees, sizeof degrees, "%s%d.%dC", temp < 0 ? "-" : "", t/10, t%10);
    }
    if (brightness <= 100) snprintf(light, sizeof light, "%u%%", brightness);
    screen_clear();
    screen_text(180, 43, 3, GREEN, "Disc Info");
    screen_text(180, 87, 2, MUTED, "Battery");
    screen_text(180, 115, 7, INK, volts);
    screen_text(109, 202, 2, MUTED, "Temp");
    screen_text(251, 202, 2, MUTED, "Light");
    screen_text(109, 230, 3, INK, degrees);
    screen_text(251, 230, 3, INK, light);
    screen_text(180, 282, 2, GREEN, "Play to exit");
    if (preview) {
        screen_text(180, 309, 2, AMBER, "Sample");
        return screen_preview();
    }

    int rotated = 1;
    if (screen_show(rotated)) return 1;
    int keys = disc_hw_keys_open();
    if (keys < 0) {
        sleep(5);
        return 0;
    }
    int status = 0;
    /* Time out even if no button is pressed. Power-hold belongs to the host. */
    for (int i = 0; i < 200; ++i) {
        usleep(100000);
        unsigned code;
        int value;
        if (disc_hw_keys_read(keys, &code, &value) != 1 || value != 1) continue;
        int key = disc_hw_key_from_code(code);
        if (key == DISC_KEY_PLAY) break;
        if (key == DISC_KEY_VOLUME_UP || key == DISC_KEY_VOLUME_DOWN) {
            rotated = !rotated;
            status = screen_show(rotated);
            if (status) break;
        }
    }
    close(keys);
    return status;
}
