/*
 * The ROM of the slot tests of tests/test_item_calls.py: a ROM's slot loop
 * that holds item handles, driven by the dial. It logs every PIP_EV_TAPE
 * it gets as ev=tapeev value=<bits> and acts on one dial event by its
 * value:
 *
 *   dial 2   ev=mask bits=<holo_eject_event()>
 *   dial 10  h = holo_open("ITEM.HTP"), then ev=open rc=<h>
 *   dial 11  file_seek(h, 0x140), then ev=seek rc=
 *   dial 12  file_read(h, buf, 8), then ev=read rc= b0=<buf[0], -1 under 1 byte>
 *   dial 13  file_close(h), then ev=close rc=
 *   dial 14  h2 = holo_open("BOOT.HTP"), then ev=open2 rc=<h2>
 *   dial 15  file_read(h2, buf, 8), then ev=read2 rc=
 *   dial 16  file_read(h, big, 8192), then ev=big rc=
 *   dial 17  holo_launch("PROG.HTP", "itemwait"), then ev=launch rc=
 *
 * Any other dial value does nothing. It prints ev=wait before each wait.
 */
#include "rt.h"

static uint8_t buf[8];
static uint8_t big[8192];

static void say(const char *ev, const char *k, int32_t v)
{
    char line[96];

    pip_snprintf(line, sizeof(line), "@RC stage=testrom ev=%s %s=%d\n", ev, k, (int)v);
    pip_log(line);
}

static void read_one(int32_t h)
{
    char line[96];
    int32_t rc = pip_file_read(h, buf, sizeof(buf));

    pip_snprintf(line, sizeof(line), "@RC stage=testrom ev=read rc=%d b0=%d\n", (int)rc,
                 rc >= 1 ? (int)buf[0] : -1);
    pip_log(line);
}

int pip_main(const pipos_startup_t *startup)
{
    int32_t h = -1, h2 = -1;
    pip_event_t ev;

    (void)startup;
    for (;;) {
        pip_log("@RC stage=testrom ev=wait\n");
        if (pip_wait_event(&ev, PIP_WAIT_FOREVER) != 1) {
            continue;
        }
        if (ev.type == PIP_EV_TAPE) {
            say("tapeev", "value", ev.value);
            continue;
        }
        if (ev.type != PIP_EV_DIAL) {
            continue;
        }
        switch (ev.value) {
        case 2:
            say("mask", "bits", pip_holo_eject_event());
            break;
        case 10:
            h = pip_holo_open("ITEM.HTP");
            say("open", "rc", h);
            break;
        case 11:
            say("seek", "rc", pip_file_seek(h, 0x140));
            break;
        case 12:
            read_one(h);
            break;
        case 13:
            say("close", "rc", pip_file_close(h));
            break;
        case 14:
            h2 = pip_holo_open("BOOT.HTP");
            say("open2", "rc", h2);
            break;
        case 15:
            say("read2", "rc", pip_file_read(h2, buf, sizeof(buf)));
            break;
        case 16:
            say("big", "rc", pip_file_read(h, big, sizeof(big)));
            break;
        case 17:
            say("launch", "rc", pip_holo_launch("PROG.HTP", "itemwait"));
            break;
        default:
            break;
        }
    }
}
