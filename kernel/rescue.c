/*
 * The rescue start as pure rules. See rescue.h and the spec,
 * PIPOS_ABI.md, "Rescue start".
 */
#include <robco/klibc.h>
#include <robco/rimg.h>

#include "bootlines.h"
#include "rescue.h"

void pipos_rescue_hold_start(pipos_rescue_hold_t *h, int down)
{
    h->down_at_start = down != 0;
    h->released = 0;
}

void pipos_rescue_hold_key(pipos_rescue_hold_t *h, int native, int32_t value)
{
    if (native && value == 0) {
        h->released = 1;
    }
}

int pipos_rescue_held(const pipos_rescue_hold_t *h, int gpio_on, int down_now)
{
    return gpio_on && h->down_at_start && !h->released && down_now;
}

unsigned pipos_rescue_why(int held, int xpad_lost, int rom_ok)
{
    (void)xpad_lost; /* the push is a native pin */
    if (!rom_ok) {
        return PIPOS_RESCUE_WHY_ROM;
    }
    return held ? PIPOS_RESCUE_WHY_CONTROL : PIPOS_RESCUE_WHY_NONE;
}

void pipos_rescue_open(pipos_rescue_t *r, unsigned why, int rom_ok, int push_down)
{
    r->why = (uint8_t)why;
    r->sel = 0;
    r->armed = !push_down;
    if (rom_ok) {
        r->count = 3;
        r->rows[0] = PIPOS_RESCUE_ROW_START;
        r->rows[1] = PIPOS_RESCUE_ROW_DEFAULTS;
        r->rows[2] = PIPOS_RESCUE_ROW_RESTART;
    } else {
        r->count = 1;
        r->rows[0] = PIPOS_RESCUE_ROW_RESTART;
        r->rows[1] = PIPOS_RESCUE_ROW_RESTART;
        r->rows[2] = PIPOS_RESCUE_ROW_RESTART;
    }
}

void pipos_rescue_turn(pipos_rescue_t *r, int32_t detents)
{
    int32_t last = (int32_t)r->count - 1;

    if (detents >= last - (int32_t)r->sel) {
        r->sel = (uint8_t)last;
    } else if (detents <= -(int32_t)r->sel) {
        r->sel = 0;
    } else {
        r->sel = (uint8_t)((int32_t)r->sel + detents);
    }
}

unsigned pipos_rescue_push(pipos_rescue_t *r, int native, int32_t value)
{
    if (value == 0) {
        if (native) {
            r->armed = 1;
        }
        return PIPOS_RESCUE_ACT_NONE;
    }
    if (!r->armed) {
        return PIPOS_RESCUE_ACT_NONE;
    }
    return pipos_rescue_action(r->rows[r->sel]);
}

unsigned pipos_rescue_action(unsigned row)
{
    switch (row) {
    case PIPOS_RESCUE_ROW_START:    return PIPOS_RESCUE_ACT_START;
    case PIPOS_RESCUE_ROW_DEFAULTS: return PIPOS_RESCUE_ACT_DEFAULTS;
    case PIPOS_RESCUE_ROW_RESTART:  return PIPOS_RESCUE_ACT_RESTART;
    default:                        return PIPOS_RESCUE_ACT_NONE;
    }
}

const char *pipos_rescue_why_name(unsigned why)
{
    switch (why) {
    case PIPOS_RESCUE_WHY_CONTROL: return "control";
    case PIPOS_RESCUE_WHY_ROM:     return "rom";
    default:                       return "none";
    }
}

const char *pipos_rescue_row_name(unsigned row)
{
    switch (row) {
    case PIPOS_RESCUE_ROW_START:    return "START";
    case PIPOS_RESCUE_ROW_DEFAULTS: return "START WITH DEFAULTS";
    case PIPOS_RESCUE_ROW_RESTART:  return "RESTART";
    default:                        return "-";
    }
}

static const char *cfg_text(const char *rc)
{
    if (rc == NULL) {
        return "UNKNOWN";
    }
    if (k_strcmp(rc, "ok") == 0) {
        return "READ";
    }
    if (k_strcmp(rc, "nocard") == 0) {
        return "NO SD CARD";
    }
    if (k_strcmp(rc, "nofile") == 0) {
        return "NOT FOUND";
    }
    if (k_strcmp(rc, "toobig") == 0) {
        return "TOO BIG";
    }
    if (k_strcmp(rc, "io") == 0) {
        return "READ ERROR";
    }
    if (k_strcmp(rc, "syntax") == 0) {
        return "SYNTAX ERROR";
    }
    return "UNKNOWN";
}

/* Upper case, cut to fit, printable ASCII only. */
static void put_upper(char *out, size_t size, const char *head, const char *word)
{
    size_t n = (size_t)k_snprintf(out, size, "%s", head);

    for (; word != NULL && *word != '\0' && n + 1 < size; word++) {
        char c = *word;

        if (c >= 'a' && c <= 'z') {
            c = (char)(c - 'a' + 'A');
        } else if (c < ' ' || c > '~') {
            c = '_';
        }
        out[n++] = c;
    }
    out[n] = '\0';
}

unsigned pipos_rescue_lines(const pipos_rescue_t *r, const pipos_rescue_info_t *info,
                            char out[][PIPOS_RESCUE_COLS + 1])
{
    const size_t w = PIPOS_RESCUE_COLS + 1;
    char v[24];
    unsigned n = 0;
    unsigned i;

    k_snprintf(out[n++], w, "PIP-OS RESCUE START");
    k_snprintf(out[n++], w, "OPENED BY: %s", r->why == PIPOS_RESCUE_WHY_CONTROL ?
               "PUSH HELD AT POWER-ON" : "ROM NOT USABLE");
    if (!info->card) {
        k_snprintf(out[n++], w, "ROM(1): NO SD CARD");
    } else if (info->rom_rc == RIMG_OK) {
        pipos_fmt_version(info->rom_version, v, sizeof(v));
        /* The status first, on its own line: a long name and version cannot cut it. */
        k_snprintf(out[n++], w, "ROM(1): VALID");
        k_snprintf(out[n++], w, "  %s %s", info->rom_name != NULL ? info->rom_name : "-", v);
    } else if (info->rom_rc == RIMG_E_NOFILE) {
        k_snprintf(out[n++], w, "ROM(1): MISSING");
    } else if (info->rom_rc == RIMG_E_IO) {
        k_snprintf(out[n++], w, "ROM(1): READ ERROR");
    } else {
        k_snprintf(out[n++], w, "ROM(1): PRESENT, NOT VALID");
        k_snprintf(out[n++], w, "  %s", pipos_rom_error_why(1, info->rom_rc));
    }
    k_snprintf(out[n++], w, "PIPOS.CFG: %s", cfg_text(info->cfg));
    if (info->levels == PIPOS_RESCUE_LEVELS_READ) {
        k_snprintf(out[n++], w, "STORED LEVELS: READ");
    } else if (info->levels == PIPOS_RESCUE_LEVELS_BAD) {
        put_upper(out[n++], w, "STORED LEVELS: NOT USED, ", info->levels_why);
    } else {
        k_snprintf(out[n++], w, "STORED LEVELS: NONE");
    }
    k_snprintf(out[n++], w, "%s", "");
    for (i = 0; i < r->count; i++) {
        k_snprintf(out[n++], w, "%s%s", i == r->sel ? "> " : "  ",
                   pipos_rescue_row_name(r->rows[i]));
    }
    k_snprintf(out[n++], w, "%s", "");
    k_snprintf(out[n++], w, "%s", r->armed ? "TURN TO MOVE, PUSH TO CHOOSE" :
               "RELEASE THE PUSH, THEN CHOOSE");
    return n;
}
