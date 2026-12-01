/*
 * kernel/slot_rules.c: the holotape slot state machine, one test per row
 * of the diagram in PIPOS_ABI.md "Slot changes", and the listing rule.
 */
#include <stdint.h>

#include <pipos/abi.h>

#include "rc_test.h"
#include "slot.h"

#define INS PIP_HOLO_EV_INSERTED
#define REM PIP_HOLO_EV_REMOVED
#define BAD PIP_HOLO_EV_BAD
#define BOOT PIP_HOLO_EV_AT_BOOT

static pipos_slot_t fresh(void)
{
    pipos_slot_t s;

    pipos_slot_reset(&s);
    return s;
}

/* EMPTY, card in, debounce over, the attach started and runs: one step per pass. */
static pipos_slot_t attaching(void)
{
    pipos_slot_t s = fresh();
    pipos_slot_out_t o;

    o = pipos_slot_tick(&s, 1, 0);
    CHECK_EQ(o.action, PIPOS_SLOT_DO_NOTHING);
    o = pipos_slot_tick(&s, 1, 1);
    CHECK_EQ(o.action, PIPOS_SLOT_DO_START);
    o = pipos_slot_attached(&s, PIPOS_ATTACH_PENDING);
    CHECK_EQ(o.action, PIPOS_SLOT_DO_NOTHING);
    CHECK_EQ(o.bits, 0);
    CHECK_EQ(s.state, PIPOS_SLOT_SETTLING);
    CHECK_EQ(s.attaching, 1);
    return s;
}

/* The attach's last step returned 0: the slot asks for the mount. */
static pipos_slot_t settled(void)
{
    pipos_slot_t s = attaching();
    pipos_slot_out_t o;

    o = pipos_slot_tick(&s, 1, 1);
    CHECK_EQ(o.action, PIPOS_SLOT_DO_STEP);
    o = pipos_slot_attached(&s, PIPOS_ATTACH_OK);
    CHECK_EQ(o.action, PIPOS_SLOT_DO_MOUNT);
    CHECK_EQ(o.bits, 0);
    CHECK_EQ(s.state, PIPOS_SLOT_SETTLING);
    CHECK_EQ(s.attaching, 0);
    return s;
}

static pipos_slot_t mounted(void)
{
    pipos_slot_t s = settled();
    pipos_slot_out_t o = pipos_slot_mounted(&s, 1, 1);

    CHECK_EQ(o.bits, INS);
    CHECK_EQ(s.state, PIPOS_SLOT_MOUNTED);
    CHECK_EQ(pipos_slot_take(&s, 1), INS);
    return s;
}

TEST(empty_stays_empty)
{
    pipos_slot_t s = fresh();
    pipos_slot_out_t o = pipos_slot_tick(&s, 0, 0);

    CHECK_EQ(o.action, PIPOS_SLOT_DO_NOTHING);
    CHECK_EQ(s.state, PIPOS_SLOT_EMPTY);
    CHECK_EQ(pipos_slot_take(&s, 1), 0);
}

/* Empty --> Settling: card detect low. */
TEST(empty_to_settling)
{
    pipos_slot_t s = fresh();
    pipos_slot_out_t o = pipos_slot_tick(&s, 1, 0);

    CHECK_EQ(s.state, PIPOS_SLOT_SETTLING);
    CHECK_EQ(o.bits, 0);
    CHECK_EQ(s.pending, 0);
}

/* Settling --> Empty: the card left in the debounce, no bit. */
TEST(left_in_debounce)
{
    pipos_slot_t s = fresh();
    pipos_slot_out_t o;

    pipos_slot_tick(&s, 1, 0);
    o = pipos_slot_tick(&s, 0, 0);
    CHECK_EQ(s.state, PIPOS_SLOT_EMPTY);
    CHECK_EQ(o.bits, 0);
    CHECK_EQ(pipos_slot_take(&s, 1), 0);
}

/* Settling --> Empty: the attach returned BLK_ERR_NOMEDIA, no bit. */
TEST(left_in_attach)
{
    pipos_slot_t s = fresh();
    pipos_slot_out_t o;

    pipos_slot_tick(&s, 1, 1);
    o = pipos_slot_attached(&s, PIPOS_ATTACH_NOMEDIA);
    CHECK_EQ(o.action, PIPOS_SLOT_DO_DETACH);
    CHECK_EQ(s.state, PIPOS_SLOT_EMPTY);
    CHECK_EQ(pipos_slot_take(&s, 1), 0);
}

/* Settling --> Empty: the card left during the mount, no bit. */
TEST(left_in_mount)
{
    pipos_slot_t s = settled();
    pipos_slot_out_t o = pipos_slot_mounted(&s, 0, 0);

    CHECK_EQ(o.action, PIPOS_SLOT_DO_DETACH);
    CHECK_EQ(s.state, PIPOS_SLOT_EMPTY);
    CHECK_EQ(pipos_slot_take(&s, 1), 0);
}

/* SD_ERR_AGAIN: still settling, try again on the next pass, no bit. */
TEST(attach_again)
{
    pipos_slot_t s = fresh();
    pipos_slot_out_t o;

    pipos_slot_tick(&s, 1, 1);
    o = pipos_slot_attached(&s, PIPOS_ATTACH_AGAIN);
    CHECK_EQ(o.action, PIPOS_SLOT_DO_NOTHING);
    CHECK_EQ(s.state, PIPOS_SLOT_SETTLING);
    CHECK_EQ(pipos_slot_tick(&s, 1, 1).action, PIPOS_SLOT_DO_START);
    CHECK_EQ(s.pending, 0);
}

/*
 * A pending attach: each pass takes one step, with no bit, whatever the
 * debounce reads, and never starts a second attach.
 */
TEST(pending_steps_each_pass)
{
    pipos_slot_t s = attaching();
    pipos_slot_out_t o;
    int i;

    for (i = 0; i < 100; i++) {
        o = pipos_slot_tick(&s, 1, i & 1);
        CHECK_EQ(o.action, PIPOS_SLOT_DO_STEP);
        CHECK_EQ(o.bits, 0);
        o = pipos_slot_attached(&s, PIPOS_ATTACH_PENDING);
        CHECK_EQ(o.action, PIPOS_SLOT_DO_NOTHING);
        CHECK_EQ(o.bits, 0);
        CHECK_EQ(s.state, PIPOS_SLOT_SETTLING);
    }
    CHECK_EQ(pipos_slot_take(&s, 1), 0);
}

/* Settling --> Empty: pulled while the attach is pending. Detach, no bit, no step. */
TEST(pending_pulled)
{
    pipos_slot_t s = attaching();
    pipos_slot_out_t o = pipos_slot_tick(&s, 0, 0);

    CHECK_EQ(o.action, PIPOS_SLOT_DO_DETACH);
    CHECK_EQ(o.bits, 0);
    CHECK_EQ(s.state, PIPOS_SLOT_EMPTY);
    CHECK_EQ(s.attaching, 0);
    CHECK_EQ(pipos_slot_take(&s, 1), 0);
    /* A second card right after starts a fresh attach, after its debounce. */
    CHECK_EQ(pipos_slot_tick(&s, 1, 0).action, PIPOS_SLOT_DO_NOTHING);
    CHECK_EQ(pipos_slot_tick(&s, 1, 0).action, PIPOS_SLOT_DO_NOTHING);
    CHECK_EQ(pipos_slot_tick(&s, 1, 1).action, PIPOS_SLOT_DO_START);
}

/* Settling --> Empty: a step saw the card gone, BLK_ERR_NOMEDIA. No bit. */
TEST(pending_step_nomedia)
{
    pipos_slot_t s = attaching();
    pipos_slot_out_t o;

    pipos_slot_tick(&s, 1, 1);
    o = pipos_slot_attached(&s, PIPOS_ATTACH_NOMEDIA);
    CHECK_EQ(o.action, PIPOS_SLOT_DO_DETACH);
    CHECK_EQ(s.state, PIPOS_SLOT_EMPTY);
    CHECK_EQ(s.attaching, 0);
    CHECK_EQ(pipos_slot_take(&s, 1), 0);
}

/* Settling --> Bad: a step failed, SD_ERR_SLOW or another. BAD, then a later card works. */
TEST(pending_step_refused)
{
    pipos_slot_t s = attaching();
    pipos_slot_out_t o;

    pipos_slot_tick(&s, 1, 1);
    o = pipos_slot_attached(&s, PIPOS_ATTACH_REFUSED);
    CHECK_EQ(o.action, PIPOS_SLOT_DO_DETACH);
    CHECK_EQ(o.bits, BAD);
    CHECK_EQ(s.state, PIPOS_SLOT_BAD);
    CHECK_EQ(s.attaching, 0);
    CHECK_EQ(pipos_slot_tick(&s, 1, 1).action, PIPOS_SLOT_DO_NOTHING);
    CHECK_EQ(pipos_slot_tick(&s, 0, 0).bits, REM);
    CHECK_EQ(pipos_slot_tick(&s, 1, 1).action, PIPOS_SLOT_DO_NOTHING);
    CHECK_EQ(pipos_slot_tick(&s, 1, 1).action, PIPOS_SLOT_DO_START);
    pipos_slot_attached(&s, PIPOS_ATTACH_PENDING);
    CHECK_EQ(pipos_slot_tick(&s, 1, 1).action, PIPOS_SLOT_DO_STEP);
    CHECK_EQ(pipos_slot_attached(&s, PIPOS_ATTACH_OK).action, PIPOS_SLOT_DO_MOUNT);
    CHECK_EQ(pipos_slot_mounted(&s, 1, 1).bits, INS);
    CHECK_EQ(pipos_slot_take(&s, 1), BAD | REM | INS);
}

/* A step that gives SD_ERR_AGAIN ends the attach: the next pass starts again. */
TEST(pending_step_again)
{
    pipos_slot_t s = attaching();

    pipos_slot_tick(&s, 1, 1);
    CHECK_EQ(pipos_slot_attached(&s, PIPOS_ATTACH_AGAIN).action, PIPOS_SLOT_DO_NOTHING);
    CHECK_EQ(s.attaching, 0);
    CHECK_EQ(s.state, PIPOS_SLOT_SETTLING);
    CHECK_EQ(pipos_slot_tick(&s, 1, 1).action, PIPOS_SLOT_DO_START);
}

/* A result outside SETTLING changes nothing: a late step after a pull. */
TEST(pending_result_after_leave)
{
    pipos_slot_t s = attaching();

    pipos_slot_tick(&s, 0, 0);
    CHECK_EQ(pipos_slot_attached(&s, PIPOS_ATTACH_OK).action, PIPOS_SLOT_DO_NOTHING);
    CHECK_EQ(pipos_slot_attached(&s, PIPOS_ATTACH_PENDING).action, PIPOS_SLOT_DO_NOTHING);
    CHECK_EQ(s.attaching, 0);
    CHECK_EQ(s.state, PIPOS_SLOT_EMPTY);
    CHECK_EQ(pipos_slot_take(&s, 1), 0);
}

/* Settling --> Mounted: debounce over, mount ok / INSERTED. */
TEST(settling_to_mounted)
{
    pipos_slot_t s = mounted();

    CHECK_EQ(pipos_slot_tick(&s, 1, 1).action, PIPOS_SLOT_DO_NOTHING);
    CHECK_EQ(pipos_slot_take(&s, 1), 0);
}

/* Settling --> Bad: the card refused / BAD. */
TEST(attach_refused)
{
    pipos_slot_t s = fresh();
    pipos_slot_out_t o;

    pipos_slot_tick(&s, 1, 1);
    o = pipos_slot_attached(&s, PIPOS_ATTACH_REFUSED);
    CHECK_EQ(o.bits, BAD);
    CHECK_EQ(s.state, PIPOS_SLOT_BAD);
    /* Not tried again until it leaves. */
    CHECK_EQ(pipos_slot_tick(&s, 1, 1).action, PIPOS_SLOT_DO_NOTHING);
    CHECK_EQ(pipos_slot_take(&s, 1), BAD);
}

/* Settling --> Bad: the mount refused, the card still in / BAD. */
TEST(mount_refused)
{
    pipos_slot_t s = settled();
    pipos_slot_out_t o = pipos_slot_mounted(&s, 0, 1);

    CHECK_EQ(o.action, PIPOS_SLOT_DO_DETACH);
    CHECK_EQ(o.bits, BAD);
    CHECK_EQ(s.state, PIPOS_SLOT_BAD);
}

/* Mounted --> Empty: card pulled / REMOVED, the volume is ejected. */
TEST(mounted_pulled)
{
    pipos_slot_t s = mounted();
    pipos_slot_out_t o = pipos_slot_tick(&s, 0, 0);

    CHECK_EQ(o.action, PIPOS_SLOT_DO_EJECT);
    CHECK_EQ(o.bits, REM);
    CHECK_EQ(s.state, PIPOS_SLOT_EMPTY);
    CHECK_EQ(pipos_slot_take(&s, 1), REM);
}

/* Mounted --> Bad: read error, card still in / BAD. */
TEST(read_error_card_in)
{
    pipos_slot_t s = mounted();
    pipos_slot_out_t o = pipos_slot_read_failed(&s, 1);

    CHECK_EQ(o.action, PIPOS_SLOT_DO_EJECT);
    CHECK_EQ(o.bits, BAD);
    CHECK_EQ(s.state, PIPOS_SLOT_BAD);
}

/* A pull during a call: the read fails, card detect is high: REMOVED only. */
TEST(read_error_card_pulled)
{
    pipos_slot_t s = mounted();
    pipos_slot_out_t o = pipos_slot_read_failed(&s, 0);

    CHECK_EQ(o.action, PIPOS_SLOT_DO_EJECT);
    CHECK_EQ(o.bits, REM);
    CHECK_EQ(s.state, PIPOS_SLOT_EMPTY);
    CHECK_EQ(pipos_slot_take(&s, 1), REM);
}

/* Bad --> Empty: card pulled / REMOVED. */
TEST(bad_pulled)
{
    pipos_slot_t s = mounted();
    pipos_slot_out_t o;

    pipos_slot_read_failed(&s, 1);
    o = pipos_slot_tick(&s, 0, 0);
    CHECK_EQ(o.bits, REM);
    CHECK_EQ(s.state, PIPOS_SLOT_EMPTY);
    /* Several changes between two calls: several bits. */
    CHECK_EQ(pipos_slot_take(&s, 1), BAD | REM);
}

/* A read failure outside MOUNTED changes nothing. */
TEST(read_error_elsewhere)
{
    pipos_slot_t s = fresh();

    CHECK_EQ(pipos_slot_read_failed(&s, 1).action, PIPOS_SLOT_DO_NOTHING);
    CHECK_EQ(s.state, PIPOS_SLOT_EMPTY);
    s = mounted();
    pipos_slot_read_failed(&s, 1);
    CHECK_EQ(pipos_slot_read_failed(&s, 1).bits, 0);
}

/* A second card after the first. */
TEST(second_card)
{
    pipos_slot_t s = mounted();

    pipos_slot_tick(&s, 0, 0);
    CHECK_EQ(pipos_slot_tick(&s, 1, 1).action, PIPOS_SLOT_DO_NOTHING);
    CHECK_EQ(pipos_slot_tick(&s, 1, 1).action, PIPOS_SLOT_DO_START);
    pipos_slot_attached(&s, PIPOS_ATTACH_PENDING);
    CHECK_EQ(pipos_slot_tick(&s, 1, 1).action, PIPOS_SLOT_DO_STEP);
    CHECK_EQ(pipos_slot_attached(&s, PIPOS_ATTACH_OK).action, PIPOS_SLOT_DO_MOUNT);
    pipos_slot_mounted(&s, 1, 1);
    CHECK_EQ(pipos_slot_take(&s, 1), REM | INS);
}

/* A holotape gets 0 and the bits wait for the ROM. */
TEST(holotape_take)
{
    pipos_slot_t s = mounted();

    pipos_slot_tick(&s, 0, 0);
    CHECK_EQ(pipos_slot_take(&s, 0), 0);
    CHECK_EQ(pipos_slot_take(&s, 1), REM);
    CHECK_EQ(pipos_slot_take(&s, 1), 0);
}

/* Steps a machine up to the mount: card in, debounce over, the attach runs and ends. */
static void to_mount(pipos_slot_t *s)
{
    CHECK_EQ(pipos_slot_tick(s, 1, 0).bits, 0);
    CHECK_EQ(pipos_slot_tick(s, 1, 1).action, PIPOS_SLOT_DO_START);
    CHECK_EQ(pipos_slot_attached(s, PIPOS_ATTACH_PENDING).bits, 0);
    CHECK_EQ(pipos_slot_tick(s, 1, 1).action, PIPOS_SLOT_DO_STEP);
    CHECK_EQ(pipos_slot_attached(s, PIPOS_ATTACH_OK).action, PIPOS_SLOT_DO_MOUNT);
}

/* A card through every step, from EMPTY: the bits of its mount. */
static uint32_t new_card(pipos_slot_t *s)
{
    to_mount(s);
    return pipos_slot_mounted(s, 1, 1).bits;
}

/* The card of the boot reports INSERTED once with the boot bit, later cards never. */
TEST(boot_card_inserted)
{
    pipos_slot_t s = fresh();

    pipos_slot_boot(&s, 1);
    to_mount(&s);
    CHECK_EQ(pipos_slot_mounted(&s, 1, 1).bits, INS | BOOT);
    CHECK_EQ(pipos_slot_take(&s, 1), INS | BOOT);
    CHECK_EQ(pipos_slot_tick(&s, 0, 0).bits, REM);
    CHECK_EQ(pipos_slot_take(&s, 1), REM);
    CHECK_EQ(new_card(&s), INS);
    CHECK_EQ(pipos_slot_take(&s, 1), INS);
}

TEST(boot_card_refused)
{
    pipos_slot_t s = fresh();

    pipos_slot_boot(&s, 1);
    pipos_slot_tick(&s, 1, 1);
    CHECK_EQ(pipos_slot_attached(&s, PIPOS_ATTACH_REFUSED).bits, BAD | BOOT);
    CHECK_EQ(pipos_slot_take(&s, 1), BAD | BOOT);
}

TEST(boot_card_mount_refused)
{
    pipos_slot_t s = fresh();

    pipos_slot_boot(&s, 1);
    to_mount(&s);
    CHECK_EQ(pipos_slot_mounted(&s, 0, 1).bits, BAD | BOOT);
    CHECK_EQ(pipos_slot_take(&s, 1), BAD | BOOT);
}

/* A card of the boot that leaves before its report: no bit, and the next card has none. */
TEST(boot_card_left_first)
{
    pipos_slot_t s = fresh();

    pipos_slot_boot(&s, 1);
    CHECK_EQ(pipos_slot_tick(&s, 0, 0).bits, 0);
    CHECK_EQ(pipos_slot_take(&s, 1), 0);
    CHECK_EQ(new_card(&s), INS);

    s = fresh();
    pipos_slot_boot(&s, 1);
    CHECK_EQ(pipos_slot_tick(&s, 1, 0).bits, 0);
    CHECK_EQ(pipos_slot_tick(&s, 0, 0).bits, 0);
    CHECK_EQ(pipos_slot_take(&s, 1), 0);
    CHECK_EQ(new_card(&s), INS);

    s = fresh();
    pipos_slot_boot(&s, 1);
    pipos_slot_tick(&s, 1, 1);
    CHECK_EQ(pipos_slot_attached(&s, PIPOS_ATTACH_NOMEDIA).bits, 0);
    CHECK_EQ(pipos_slot_take(&s, 1), 0);
    CHECK_EQ(new_card(&s), INS);
}

TEST(boot_with_no_card)
{
    pipos_slot_t s = fresh();

    pipos_slot_boot(&s, 0);
    CHECK_EQ(new_card(&s), INS);
}

/* The bit comes once: a later BAD of the same card has none. */
TEST(boot_bit_once)
{
    pipos_slot_t s = fresh();

    pipos_slot_boot(&s, 1);
    CHECK_EQ(new_card(&s), INS | BOOT);
    CHECK_EQ(pipos_slot_read_failed(&s, 1).bits, BAD);
}

TEST(reset_drops_the_boot_card)
{
    pipos_slot_t s = fresh();

    pipos_slot_boot(&s, 1);
    pipos_slot_reset(&s);
    CHECK_EQ(new_card(&s), INS);
}

TEST(list_rule)
{
    CHECK_EQ(pipos_holo_list_rule(1, 1, 0), PIPOS_LIST_ADD);
    /* Shadowed by a slot file with the same name, even a damaged one. */
    CHECK_EQ(pipos_holo_list_rule(1, 1, 1), PIPOS_LIST_SKIP);
    /* A failed header or a name outside the rule is skipped. */
    CHECK_EQ(pipos_holo_list_rule(1, 0, 0), PIPOS_LIST_SKIP);
    CHECK_EQ(pipos_holo_list_rule(0, 1, 0), PIPOS_LIST_SKIP);
    /* A full listing makes no more file system call. */
    CHECK_EQ(pipos_holo_list_full(0, 1), 0);
    CHECK_EQ(pipos_holo_list_full(31, 32), 0);
    CHECK_EQ(pipos_holo_list_full(32, 32), 1);
    CHECK_EQ(pipos_holo_list_full(1, 1), 1);
    CHECK_EQ(pipos_holo_list_full(33, 32), 1);
    CHECK_EQ(pipos_holo_flags(1), PIP_HOLO_SLOT);
    CHECK_EQ(pipos_holo_flags(0), 0);
}
