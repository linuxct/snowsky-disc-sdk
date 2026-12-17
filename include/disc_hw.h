/* Unofficial SNOWSKY DISC 2.73 ABI, reconstructed from libdisc_hw.so.1.
 * Names are exported; types are inferred for MIPS o32, not vendor declarations.
 * Status is 0 or a negative target errno unless noted. */
#ifndef DISC_HW_H
#define DISC_HW_H

#ifdef __cplusplus
extern "C" {
#endif

typedef struct disc_audio disc_audio;

/* Controls the DACs, not a PCM stream. Open starts UNMUTED at 72/72.
 * Rates in Hz: 44100, 48000, 88200, 96000, 176400, 192000, 352800, 384000.
 * Only one library client at a time; serialize calls to the same handle. */
int disc_hw_audio_open(disc_audio **out, int hz);
void disc_hw_audio_close(disc_audio *h);
int disc_hw_audio_set_attenuation(disc_audio *h, unsigned a, unsigned b); /* 0..255 */
int disc_hw_audio_set_mute(disc_audio *h, int mute); /* 1 = muted */
int disc_hw_audio_set_rate(disc_audio *h, int hz);
int disc_hw_audio_set_filter(disc_audio *h, unsigned index); /* 0..5 */
int disc_hw_audio_set_dre(disc_audio *h, int enable);
int disc_hw_audio_set_power(disc_audio *h, int on); /* re-power leaves DACs muted */

int disc_hw_backlight_get(unsigned *pct);
int disc_hw_backlight_set(unsigned pct); /* 0..100, no panel change */
int disc_hw_screen_set(unsigned pct);    /* 0 = off; 1..100 = on + brightness */
int disc_hw_touch_set_awake(int awake);  /* 0/1; coordinates come from evdev */

int disc_hw_battery_current_raw(int *out);       /* sign/units not calibrated */
int disc_hw_battery_voltage_uv(int *out);        /* microvolts */
int disc_hw_battery_temperature_decic(int *out); /* tenths of a degree C */

/* Caller closes the nonblocking fd. Read returns 1 for an event or negative
 * errno (-EAGAIN when drained); value: 0 release, 1 press, 2 repeat. */
int disc_hw_keys_open(void);
int disc_hw_keys_read(int fd, unsigned *code, int *value);
int disc_hw_key_from_code(unsigned code); /* logical family below, not raw code */

enum disc_key {
    DISC_KEY_UNKNOWN = 0,
    DISC_KEY_POWER = 1,
    DISC_KEY_PLAY = 2,
    DISC_KEY_VOLUME_DOWN = 3,
    DISC_KEY_VOLUME_UP = 4
};

#ifdef __cplusplus
}
#endif
#endif
