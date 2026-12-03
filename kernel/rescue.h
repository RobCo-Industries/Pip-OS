/*
 * The rules of the rescue start as pure functions: whether the rescue
 * screen opens and why, which rows it shows, what the list knob does to
 * the selection and what a chosen row asks the kernel to do. Also the
 * text of the screen. State lives in structs the caller owns. The host
 * tests drive these rules directly. See the spec, PIPOS_ABI.md,
 * "Rescue start".
 */
#ifndef PIPOS_RESCUE_H
#define PIPOS_RESCUE_H

#include <stddef.h>
#include <stdint.h>

/* Why the screen opens. */
#define PIPOS_RESCUE_WHY_NONE       0u      /* it does not open */
#define PIPOS_RESCUE_WHY_CONTROL    1u      /* the push of the list knob was held at power-on */
#define PIPOS_RESCUE_WHY_ROM        2u      /* the ROM is missing or damaged */

/* The rows. */
#define PIPOS_RESCUE_ROW_START      0u
#define PIPOS_RESCUE_ROW_DEFAULTS   1u
#define PIPOS_RESCUE_ROW_RESTART    2u
#define PIPOS_RESCUE_ROWS_MAX       3u

/* What a chosen row asks the kernel to do. */
#define PIPOS_RESCUE_ACT_NONE       0u
#define PIPOS_RESCUE_ACT_START      1u      /* load the ROM and go on as a normal boot */
#define PIPOS_RESCUE_ACT_DEFAULTS   2u      /* the same, without the stored levels, PIP_START_DEFAULTS set */
#define PIPOS_RESCUE_ACT_RESTART    3u      /* ev=reboot source=rescue, then the restart of power op 0 */

/*
 * The push of the list knob from power-on to the check. The push counts
 * as held only when it read down at power-on, the GPIO guard ended with
 * the backend on, no release came since, and it reads down at the check.
 */
typedef struct pipos_rescue_hold {
    uint8_t down_at_start;  /* the pin read down when the kernel started the input */
    uint8_t released;       /* a release of the push came since */
} pipos_rescue_hold_t;

void pipos_rescue_hold_start(pipos_rescue_hold_t *h, int down);
/*
 * One key value of the push: 0 is a release, anything else a press.
 * native: the event came from the pin. Only the pin decides, so a key of
 * another source, the script channel for one, changes nothing.
 */
void pipos_rescue_hold_key(pipos_rescue_hold_t *h, int native, int32_t value);
/* 1 when the push was held from power-on until now. gpio_on: the guard ended with the backend on. */
int pipos_rescue_held(const pipos_rescue_hold_t *h, int gpio_on, int down_now);

/*
 * Why the screen opens: a PIPOS_RESCUE_WHY_*. held is the answer of
 * pipos_rescue_held(). A lost expander has no say: the push is a native
 * pin. rom_ok is 1 when the ROM file passed validation; a ROM that did
 * not opens the screen with WHY_ROM, held or not.
 */
unsigned pipos_rescue_why(int held, int xpad_lost, int rom_ok);

/* The screen: its rows, the selection, and whether a push may choose. */
typedef struct pipos_rescue {
    uint8_t why;            /* a PIPOS_RESCUE_WHY_* */
    uint8_t count;          /* rows shown */
    uint8_t sel;            /* index of the selected row */
    uint8_t armed;          /* 1 once the push was up: a press then chooses */
    uint8_t rows[PIPOS_RESCUE_ROWS_MAX];
} pipos_rescue_t;

/*
 * Opens the screen. rom_ok 0 shows the Restart row only. push_down: the
 * push reads down now, so it chooses nothing until it was released once.
 * The selection starts on the first row.
 */
void pipos_rescue_open(pipos_rescue_t *r, unsigned why, int rom_ok, int push_down);

/* A turn of the list knob by detents. The selection stops at both ends. */
void pipos_rescue_turn(pipos_rescue_t *r, int32_t detents);

/*
 * One key value of the push: 0 a release, else a press. Returns the
 * PIPOS_RESCUE_ACT_* of the selected row for a press once the push was
 * released since the screen opened, else PIPOS_RESCUE_ACT_NONE.
 * native: the event came from the pin. Only a release on the pin arms
 * the rows; once armed, a press of any source chooses.
 */
unsigned pipos_rescue_push(pipos_rescue_t *r, int native, int32_t value);

/* The action of a row. */
unsigned pipos_rescue_action(unsigned row);

/* "control", "rom" or "none": the why= word of the marker. */
const char *pipos_rescue_why_name(unsigned why);

/* The label of a row: "START", "START WITH DEFAULTS" or "RESTART". */
const char *pipos_rescue_row_name(unsigned row);

/* What the screen reports, as the kernel found it. */
typedef struct pipos_rescue_info {
    int card;               /* the card mounted */
    int rom_rc;             /* the RIMG_* result of the ROM check */
    const char *rom_name;   /* formatted name, when rom_rc is RIMG_OK */
    uint32_t rom_version;   /* when rom_rc is RIMG_OK */
    const char *cfg;        /* the rc= word of the config summary: ok, nofile, ... */
    int levels;             /* PIPOS_RESCUE_LEVELS_* */
    const char *levels_why; /* the reason= word when levels is BAD */
} pipos_rescue_info_t;

#define PIPOS_RESCUE_LEVELS_NONE    0   /* no stored levels file */
#define PIPOS_RESCUE_LEVELS_READ    1   /* read and applied */
#define PIPOS_RESCUE_LEVELS_BAD     2   /* not applied, see levels_why */

/* Fits the SPI panel, 40 columns; HDMI has 80. */
#define PIPOS_RESCUE_COLS           40u
#define PIPOS_RESCUE_LINES          13u

/*
 * Writes the screen text, one line per row of out, at most
 * PIPOS_RESCUE_COLS characters each. The selected row starts with "> ",
 * the others with two spaces. Returns the line count, PIPOS_RESCUE_LINES
 * at most.
 */
unsigned pipos_rescue_lines(const pipos_rescue_t *r, const pipos_rescue_info_t *info,
                            char out[][PIPOS_RESCUE_COLS + 1]);

#endif
