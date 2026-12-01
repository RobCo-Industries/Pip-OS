/*
 * holo_open and file_seek from the ROM, on the boot card. test_item_calls.py
 * puts these files in /PIPBOY/HOLO: ITEM.HTP (a data item of kind 2 with a
 * 16384-byte payload whose byte i is i * 7 + 3), AUDIO.HTP (kind 3),
 * KIND9.HTP (kind 9), BADCRC.HTP (a CRC error), TAPE.HTP (a program),
 * ROMFILE.HTP (a ROM1 image), SHORT.HTP (0x100 bytes), TRUNC.HTP (cut
 * short), DIR.HTP (a folder) and "Long item.htp" (alias LONGIT~1.HTP).
 * /CARD.TXT holds "ABCDEFGH".
 *
 * Then the test holotape's mode "items" checks both calls from a program.
 */
#include "rt.h"

#define KERNEL_ADDR     0x00008000u
#define HEAD            0x140u
#define PAYLOAD         16384u
#define ITEM_SIZE       (HEAD + PAYLOAD)

static uint8_t head[HEAD];
static uint8_t buf[16];

static const char *const bad_names[] = {
    "", "/PIPBOY/HOLO/ITEM.HTP", "HOLO/ITEM.HTP", "/ITEM.HTP", "\\ITEM.HTP", "..", ".",
    "../ROM1.ROM", "..\\ITEM.HTP", "ITEM.HT", "ITEM", "ITEM.", ".HTP", "*.HTP", "ITE?.HTP",
    "sd:ITEM.HTP", "C:ITEM.HTP", "ITEM.HTP ", " ITEM.HTP", "ABCDEFGHI.HTP", "ROM1.ROM",
    "ITEM.HTP.HTP", "Long item.htp", "IT EM.HTP",
};

static uint8_t pattern(uint32_t i)
{
    return (uint8_t)(i * 7u + 3u);
}

/* 1 when buf holds n payload bytes from byte `from`. */
static int payload_at(uint32_t from, uint32_t n)
{
    uint32_t i;

    for (i = 0; i < n; i++) {
        if (buf[i] != pattern(from + i)) {
            return 0;
        }
    }
    return 1;
}

static uint32_t word_at(uint32_t off)
{
    uint32_t v;

    memcpy(&v, head + off, 4);
    return v;
}

/* Opens and closes `name`: the result of the open. */
static int32_t open_close(const char *name)
{
    int32_t h = pip_holo_open(name);

    if (h >= 0) {
        pip_file_close(h);
    }
    return h;
}

int pip_main(const pipos_startup_t *startup)
{
    int32_t h[PIP_FILES_MAX];
    uint32_t i;
    int n;

    (void)startup;
    rt_check_eq("open_first", pip_holo_open("ITEM.HTP"), 0);
    rt_check_eq("read_head", pip_file_read(0, head, HEAD), (int32_t)HEAD);
    rt_check("head_magic", memcmp(head + 0x20, "ROBCO78", 8) == 0);
    rt_check_eq("head_data_offset", (int32_t)word_at(0x120), (int32_t)HEAD);
    rt_check_eq("head_data_size", (int32_t)word_at(0x124), (int32_t)PAYLOAD);
    rt_check("read_payload", pip_file_read(0, buf, 16) == 16 && payload_at(0, 16));
    rt_check_eq("seek_forward", pip_file_seek(0, HEAD + 8192u), 0);
    rt_check("read_forward", pip_file_read(0, buf, 16) == 16 && payload_at(8192, 16));
    rt_check_eq("seek_back", pip_file_seek(0, 0), 0);
    rt_check("read_stub", pip_file_read(0, buf, 4) == 4 && buf[0] == 0xFE && buf[1] == 0xFF &&
             buf[2] == 0xFF && buf[3] == 0xEA);
    rt_check_eq("seek_size", pip_file_seek(0, ITEM_SIZE), 0);
    rt_check_eq("read_at_size", pip_file_read(0, buf, 16), 0);
    rt_check_eq("seek_past", pip_file_seek(0, ITEM_SIZE + 1u), -PIP_EINVAL);
    rt_check_eq("seek_huge", pip_file_seek(0, 0xFFFFFFFFu), -PIP_EINVAL);
    pip_file_seek(0, HEAD);
    pip_file_seek(0, ITEM_SIZE + 1u);
    rt_check("seek_keeps", pip_file_read(0, buf, 1) == 1 && buf[0] == 3);
    rt_check_eq("close_first", pip_file_close(0), 0);
    rt_check_eq("seek_closed", pip_file_seek(0, 0), -PIP_EBADF);
    rt_check_eq("seek_h8", pip_file_seek(8, 0), -PIP_EBADF);
    rt_check_eq("seek_hneg", pip_file_seek(-1, 0), -PIP_EBADF);

    rt_check_eq("open_lower", open_close("item.htp"), 0);
    rt_check_eq("open_alias", open_close("LONGIT~1.HTP"), 0);
    rt_check_eq("open_program", open_close("TAPE.HTP"), 0);
    rt_check_eq("open_audio", open_close("AUDIO.HTP"), 0);
    rt_check_eq("open_unknown_kind", open_close("KIND9.HTP"), 0);
    rt_check_eq("open_bad_crc", open_close("BADCRC.HTP"), 0);
    rt_check_eq("open_missing", pip_holo_open("NOPE.HTP"), -PIP_ENOENT);
    rt_check_eq("open_folder", pip_holo_open("DIR.HTP"), -PIP_ENOENT);
    rt_check_eq("open_rom_magic", pip_holo_open("ROMFILE.HTP"), -PIP_ENOEXEC);
    rt_check_eq("open_short", pip_holo_open("SHORT.HTP"), -PIP_ENOEXEC);
    rt_check_eq("open_truncated", pip_holo_open("TRUNC.HTP"), -PIP_ENOEXEC);
    rt_check_eq("open_null", pip_holo_open(NULL), -PIP_EFAULT);
    rt_check_eq("open_kernel", pip_holo_open((const char *)(uintptr_t)KERNEL_ADDR), -PIP_EFAULT);
    n = 0;
    for (i = 0; i < sizeof(bad_names) / sizeof(bad_names[0]); i++) {
        if (pip_holo_open(bad_names[i]) != -PIP_EINVAL) {
            rt_begin("bad_name");
            rt_dec("i", (int32_t)i);
            rt_end();
            n++;
        }
    }
    rt_check_eq("open_bad_names", n, 0);

    n = 0;
    for (i = 0; i < PIP_FILES_MAX; i++) {
        h[i] = pip_holo_open("ITEM.HTP");
        n += h[i] == (int32_t)i;
    }
    rt_check_eq("open_handles", n, PIP_FILES_MAX);
    rt_check_eq("open_ninth", pip_holo_open("ITEM.HTP"), -PIP_ENOMEM);
    rt_check_eq("full_missing", pip_holo_open("NOPE.HTP"), -PIP_ENOENT);
    rt_check_eq("full_bad", pip_holo_open("ROMFILE.HTP"), -PIP_ENOEXEC);
    n = 0;
    for (i = 0; i < PIP_FILES_MAX; i++) {
        n += pip_file_close((int32_t)i) == 0;
    }
    rt_check_eq("close_all", n, PIP_FILES_MAX);

    /* One table for both calls. */
    rt_check("mixed_table", pip_file_open("/CARD.TXT") == 0 && pip_holo_open("ITEM.HTP") == 1);
    rt_check("seek_plain_file", pip_file_seek(0, 4) == 0 && pip_file_read(0, buf, 4) == 4 &&
             memcmp(buf, "EFGH", 4) == 0);
    rt_check("seek_plain_end", pip_file_seek(0, 8) == 0 && pip_file_read(0, buf, 4) == 0);
    rt_check_eq("seek_plain_past", pip_file_seek(0, 9), -PIP_EINVAL);

    /* The program has its own handles. The ROM's live through it. */
    rt_check_eq("launch_tape", pip_holo_launch("TAPE.HTP", "items"), 0);
    rt_check("after_tape", pip_file_seek(1, HEAD) == 0 && pip_file_read(1, buf, 1) == 1 &&
             buf[0] == 3);
    rt_checks_done();
    return 0;
}
