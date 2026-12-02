#ifndef ROBCO_CONFIG_H
#define ROBCO_CONFIG_H

/* Preprocessor macros only: this file is also forced into asm and the linker script. */

#define ROBCO_STAGE_NAME        "pipos"
#define ROBCO_FIRST_STAGE       1

#define ROBCO_IMG_MAGIC         RIMG_MAGIC_BOOT
#define ROBCO_IMG_SUBTYPE       RIMG_BOOT_PIPOS
#define ROBCO_IMG_ABI_VERSION   (1 << 16)
/* Pip-OS version. Header image version: (major << 16) | (minor << 8) | patch. */
#define PIPOS_VERSION_MAJOR     8
#define PIPOS_VERSION_MINOR     0
#define PIPOS_VERSION_PATCH     0
#define ROBCO_IMG_VERSION       ((PIPOS_VERSION_MAJOR << 16) | (PIPOS_VERSION_MINOR << 8) | \
                                 PIPOS_VERSION_PATCH)
#define ROBCO_IMG_NAME          "PIPOS"

/* The Pip-OS slot, 0x00008000 to 0x003FFFFF. The link fails if the image does not fit. */
#ifndef ROBCO_SLOT_END
#define ROBCO_SLOT_END          0x00400000
#endif

/* Periodic tick rate. The GPIO input backend samples at this rate. */
#define PIPOS_TICK_HZ           100
#define PIPOS_DEBOUNCE_MS       20

/*
 * The control expander, a PCA9554 on I2C bus 1: the mode selector on
 * expander bits 0 to 4, the flashlight on bit 5 and the power button on
 * bit 6. The library reads it from the main loop every PIPOS_XPAD_PERIOD_MS.
 */
#define PIPOS_XPAD_CHIP         0
#define PIPOS_XPAD_ADDR         0x20
#define PIPOS_XPIN_MODE         0
#define PIPOS_XPIN_LIGHT        5
#define PIPOS_XPIN_POWER        6
#define PIPOS_XPAD_PERIOD_MS    20
#define PIPOS_XPAD_DEBOUNCE_MS  40

/*
 * Encoder pins (BCM numbers). They follow the table "Pip-Boy controls" of
 * RobCo-Core's docs/spec/BOARD_SUPPORT.md. Each line ties its pin to ground
 * through the part's contact and uses the internal pull-up. Swapping A and
 * B turns a knob the other way. Override any of them with -D or here.
 */
#ifndef PIPOS_PIN_LIST_A
#define PIPOS_PIN_LIST_A        23
#endif
#ifndef PIPOS_PIN_LIST_B
#define PIPOS_PIN_LIST_B        24
#endif
#ifndef PIPOS_PIN_LIST_PUSH
#define PIPOS_PIN_LIST_PUSH     16
#endif
#ifndef PIPOS_PIN_SUB_A
#define PIPOS_PIN_SUB_A         17
#endif
#ifndef PIPOS_PIN_SUB_B
#define PIPOS_PIN_SUB_B         27
#endif
#ifndef PIPOS_PIN_TUNE_A
#define PIPOS_PIN_TUNE_A        5
#endif
#ifndef PIPOS_PIN_TUNE_B
#define PIPOS_PIN_TUNE_B        6
#endif
#ifndef PIPOS_PIN_VOL_A
#define PIPOS_PIN_VOL_A         22
#endif
#ifndef PIPOS_PIN_VOL_B
#define PIPOS_PIN_VOL_B         26
#endif
/* A/B transitions per dial detent: 1, 2 or 4. */
#ifndef PIPOS_DIAL_PER_DETENT
#define PIPOS_DIAL_PER_DETENT   4
#endif
/* The parts are not chosen: a wheel may count 2 transitions per detent. */
#ifndef PIPOS_LIST_PER_DETENT
#define PIPOS_LIST_PER_DETENT   PIPOS_DIAL_PER_DETENT
#endif
#ifndef PIPOS_SUB_PER_DETENT
#define PIPOS_SUB_PER_DETENT    PIPOS_DIAL_PER_DETENT
#endif
#ifndef PIPOS_TUNE_PER_DETENT
#define PIPOS_TUNE_PER_DETENT   PIPOS_DIAL_PER_DETENT
#endif
#ifndef PIPOS_VOL_PER_DETENT
#define PIPOS_VOL_PER_DETENT    PIPOS_DIAL_PER_DETENT
#endif

/*
 * Tone height for the library's audio driver. Once the pin rests at the
 * midpoint, a tone at volume 100 swings this many steps each side of it,
 * from 0 to 127. 127 is the library's default. A lower value makes every
 * ROM tone softer against the system sounds. RobCo-Core's
 * tools/audio_preview.py assumes 127.
 */
#ifndef ROBCO_AUDIO_TONE_PEAK
#define ROBCO_AUDIO_TONE_PEAK   127
#endif

#endif
