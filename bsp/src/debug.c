/*
 * SysEx debugging over USB MIDI (debug.h).
 *
 * usb.c hands every byte that arrives over USB MIDI to debug_usb_rx() in the
 * USB service interrupt. It holds back the start of each SysEx message until
 * the header shows whose it is: debug commands are answered here and never
 * reach midi_read(); everything else is passed on unchanged. Replies and log
 * lines go out through usb.c's queue as whole messages, so they never split
 * a message the firmware is sending.
 */
#include "debug.h"

#include <stdarg.h>
#include <stdbool.h>
#include <stdio.h>
#include <string.h>

#include "board.h"
#include "midi_ring.h"
#include "system.h"

#define PROTOCOL_VERSION    1

#define CMD_INFO            0x01
#define CMD_READ            0x02
#define CMD_WRITE           0x03
#define CMD_BOOTLOADER      0x04
#define CMD_RESET           0x05
#define CMD_CRASH_CLEAR     0x07
#define CMD_LOG             0x10
#define REPLY               0x40

#define STATUS_OK           0
#define STATUS_FAULT        1   /* nothing answered at that address */
#define STATUS_BAD_ARGS     2

#define READ_MAX            64
#define LOG_SIZE            1024    /* a power of two */
#define LOG_LINE_MAX        96

#define CRASH_MAGIC         0x43524153u /* "CRAS" */
#define CRASH_LIMIT         3           /* crashes in a row before staying in the bootloader */
#define RUN_OK_MS           3000        /* running this long ends a series of crashes */

static const uint8_t header[] = {0xF0, 0x00, 0x21, 0x5B, 0x00, 0x01, 0x7D};
_Static_assert(sizeof(header) == USB_RX_HOLD, "usb.c reserves room for the held-back header");

extern const char *const oxi_one_usb_product;

/* ---- Crash record: in CCM RAM, which survives a reset (linker script) ---- */

typedef struct {
    uint32_t magic;
    uint32_t count;         /* crashes in a row */
    uint32_t r0, r1, r2, r3, r12, lr, pc, xpsr;
    uint32_t sp;            /* where the exception frame was stacked */
    uint32_t exc_return;
    uint32_t cfsr, hfsr, mmfar, bfar;
    uint32_t icsr;          /* the low 9 bits: which exception or interrupt was running */
    uint32_t millis;
    uint32_t stack[32];     /* from sp up: the exception frame, then the caller's stack */
    uint32_t check;
} crash_record_t;

/* At the start of CCM RAM (0x10000000); the tool reads it with the read command. */
static crash_record_t crash __attribute__((section(".crash_record")));
_Static_assert(sizeof(crash_record_t) <= 256, "the linker script reserves 256 bytes");

static uint32_t crash_sum(void)
{
    const uint32_t *w = (const uint32_t *)&crash;
    uint32_t sum = 0x5A5A5A5A;
    for (size_t i = 0; i < offsetof(crash_record_t, check) / 4; i++) {
        sum = (sum << 1 | sum >> 31) + w[i];
    }
    return sum;
}

static bool crash_valid(void)
{
    return crash.magic == CRASH_MAGIC && crash.check == crash_sum();
}

/* ---- Reading memory that may not exist ---- */

/*
 * Leaf functions that do one load. If the load faults, the fault handler
 * sees its PC inside one of them, returns 0 to the caller and sets
 * probe_failed, instead of treating it as a crash.
 */
__attribute__((naked, noinline)) static uint32_t probe_read8(uintptr_t addr)
{
    __asm volatile("ldrb r0, [r0]\n bx lr\n");
}

__attribute__((naked, noinline)) static uint32_t probe_read32(uintptr_t addr)
{
    __asm volatile("ldr r0, [r0]\n bx lr\n");
}

static volatile bool probe_failed;

static bool in_probe(uint32_t pc)
{
    uintptr_t p8 = (uintptr_t)probe_read8 & ~1u;
    uintptr_t p32 = (uintptr_t)probe_read32 & ~1u;
    return (pc >= p8 && pc < p8 + 4) || (pc >= p32 && pc < p32 + 4);
}

/* Word reads when address and length allow, as many hardware registers need them. */
static bool safe_read(uintptr_t addr, uint8_t *out, size_t len)
{
    probe_failed = false;
    if (((addr | len) & 3) == 0) {
        for (size_t i = 0; i < len; i += 4) {
            uint32_t v = probe_read32(addr + i);
            if (probe_failed) {
                return false;
            }
            memcpy(&out[i], &v, 4);
        }
    } else {
        for (size_t i = 0; i < len; i++) {
            uint32_t v = probe_read8(addr + i);
            if (probe_failed) {
                return false;
            }
            out[i] = (uint8_t)v;
        }
    }
    return true;
}

static bool in_ram(uintptr_t addr, size_t len)
{
    return (addr >= 0x20000000u && addr + len <= 0x20020000u && addr + len > addr)
        || (addr >= 0x10000000u && addr + len <= 0x10010000u && addr + len > addr);
}

/* ---- Fault handler ---- */

__attribute__((used)) void debug_fault(uint32_t *frame, uint32_t exc_return)
{
    if (in_probe(frame[6])) {
        probe_failed = true;
        frame[0] = 0;                   /* r0: the probe's return value */
        frame[6] = frame[5] & ~1u;      /* pc = lr: back to the caller */
        SCB->CFSR = SCB->CFSR;          /* write 1 to clear */
        SCB->HFSR = SCB->HFSR;
        return;
    }

    uint32_t count = crash_valid() ? crash.count + 1 : 1;
    memset(&crash, 0, sizeof(crash));
    crash.magic = CRASH_MAGIC;
    crash.count = count;
    crash.sp = (uint32_t)frame;
    crash.exc_return = exc_return;
    crash.cfsr = SCB->CFSR;
    crash.hfsr = SCB->HFSR;
    crash.mmfar = SCB->MMFAR;
    crash.bfar = SCB->BFAR;
    crash.icsr = SCB->ICSR;
    crash.millis = HAL_GetTick();
    if (in_ram((uintptr_t)frame, 32)) {
        crash.r0 = frame[0];
        crash.r1 = frame[1];
        crash.r2 = frame[2];
        crash.r3 = frame[3];
        crash.r12 = frame[4];
        crash.lr = frame[5];
        crash.pc = frame[6];
        crash.xpsr = frame[7];
        for (size_t i = 0; i < 32 && in_ram((uintptr_t)&frame[i], 4); i++) {
            crash.stack[i] = frame[i];
        }
    }
    crash.check = crash_sum();

    if (count >= CRASH_LIMIT) {
        system_enter_bootloader();
    }
    NVIC_SystemReset();
}

__attribute__((naked)) void HardFault_Handler(void)
{
    __asm volatile(
        "tst lr, #4\n"
        "ite eq\n"
        "mrseq r0, msp\n"
        "mrsne r0, psp\n"
        "mov r1, lr\n"
        "b debug_fault\n");
}

/* ---- Outgoing messages ---- */

static uint8_t reply[sizeof(header) + 1 + 2 * (5 + READ_MAX) + 1];
static size_t reply_len;    /* waiting to go out, 0 if none */

static size_t begin(uint8_t *msg, uint8_t cmd)
{
    memcpy(msg, header, sizeof(header));
    msg[sizeof(header)] = cmd;
    return sizeof(header) + 1;
}

static void put_reply(uint8_t cmd, const uint8_t *payload, size_t len)
{
    size_t n = begin(reply, cmd | REPLY);
    for (size_t i = 0; i < len && n + 3 <= sizeof(reply); i++) {
        reply[n++] = payload[i] >> 4;
        reply[n++] = payload[i] & 0x0F;
    }
    reply[n++] = 0xF7;
    reply_len = n;
}

/* Log text, written by the main loop, sent by the USB service interrupt. */
static char log_buf[LOG_SIZE];
static volatile uint32_t log_head, log_tail;

void debug_log(const char *text)
{
    uint32_t head = log_head;
    size_t len = strlen(text);
    if (len + 1 > LOG_SIZE - (head - log_tail)) {
        return;
    }
    for (size_t i = 0; i < len; i++) {
        log_buf[head++ & (LOG_SIZE - 1)] = text[i];
    }
    log_buf[head++ & (LOG_SIZE - 1)] = '\n';
    log_head = head;
}

void debug_printf(const char *format, ...)
{
    char text[128];
    va_list args;
    va_start(args, format);
    vsnprintf(text, sizeof(text), format, args);
    va_end(args);
    debug_log(text);
}

/* One log line as one message, if the log has one. */
static bool take_log_line(void)
{
    uint32_t tail = log_tail;
    if (tail == log_head) {
        return false;
    }
    size_t n = begin(reply, CMD_LOG);
    size_t chars = 0;
    while (tail != log_head) {
        char c = log_buf[tail++ & (LOG_SIZE - 1)];
        if (c == '\n') {
            break;
        }
        reply[n++] = (c >= 0x20 && c < 0x7F) || c == '\t' ? (uint8_t)c : '?';
        if (++chars == LOG_LINE_MAX) {
            break;
        }
    }
    log_tail = tail;
    reply[n++] = 0xF7;
    reply_len = n;
    return true;
}

/* ---- Commands ---- */

static uint32_t reset_cause;    /* RCC_CSR as found at start-up */

static uint32_t le32(const uint8_t *p)
{
    return p[0] | p[1] << 8 | p[2] << 16 | (uint32_t)p[3] << 24;
}

static void put32(uint8_t *p, uint32_t v)
{
    p[0] = (uint8_t)v;
    p[1] = (uint8_t)(v >> 8);
    p[2] = (uint8_t)(v >> 16);
    p[3] = (uint8_t)(v >> 24);
}

static void cmd_info(void)
{
    uint8_t p[64] = {0};
    size_t n = 0;
    p[n++] = PROTOCOL_VERSION;
    put32(&p[n], DBGMCU->IDCODE);
    n += 4;
    uint16_t flash_kb = *(const uint16_t *)FLASHSIZE_BASE;
    p[n++] = (uint8_t)flash_kb;
    p[n++] = (uint8_t)(flash_kb >> 8);
    memcpy(&p[n], (const void *)UID_BASE, 12);
    n += 12;
    put32(&p[n], HAL_GetTick());
    n += 4;
    put32(&p[n], reset_cause);
    n += 4;
    p[n++] = crash_valid();
    p[n++] = crash_valid() ? (uint8_t)crash.count : 0;
    size_t name = strlen(oxi_one_usb_product);
    if (name > sizeof(p) - n) {
        name = sizeof(p) - n;
    }
    memcpy(&p[n], oxi_one_usb_product, name);
    put_reply(CMD_INFO, p, n + name);
}

static void cmd_read(const uint8_t *args, size_t len)
{
    uint8_t p[5 + READ_MAX];
    if (len != 5 || args[4] == 0 || args[4] > READ_MAX) {
        p[0] = STATUS_BAD_ARGS;
        put_reply(CMD_READ, p, 1);
        return;
    }
    uint32_t addr = le32(args);
    size_t count = args[4];
    p[0] = safe_read(addr, &p[5], count) ? STATUS_OK : STATUS_FAULT;
    put32(&p[1], addr);
    put_reply(CMD_READ, p, p[0] == STATUS_OK ? 5 + count : 5);
}

static void cmd_write(const uint8_t *args, size_t len)
{
    uint8_t p[5];
    uint32_t addr = len > 4 ? le32(args) : 0;
    put32(&p[1], addr);
    if (len <= 4 || !in_ram(addr, len - 4)) {
        p[0] = STATUS_BAD_ARGS;
    } else {
        memcpy((void *)addr, &args[4], len - 4);
        p[0] = STATUS_OK;
    }
    put_reply(CMD_WRITE, p, 5);
}

/* A complete command: cmd byte, then the payload as nibbles. */
static void handle(const uint8_t *msg, size_t len)
{
    if (len < 1 || (len - 1) % 2 != 0) {
        return;
    }
    uint8_t args[2 * READ_MAX];
    size_t n = (len - 1) / 2;
    if (n > sizeof(args)) {
        return;
    }
    for (size_t i = 0; i < n; i++) {
        args[i] = (uint8_t)(msg[1 + 2 * i] << 4 | (msg[2 + 2 * i] & 0x0F));
    }

    switch (msg[0]) {
    case CMD_INFO:
        cmd_info();
        break;
    case CMD_READ:
        cmd_read(args, n);
        break;
    case CMD_WRITE:
        cmd_write(args, n);
        break;
    case CMD_BOOTLOADER:
        system_enter_bootloader();
        break;
    case CMD_RESET:
        NVIC_SystemReset();
        break;
    case CMD_CRASH_CLEAR:
        crash.magic = 0;
        put_reply(CMD_CRASH_CLEAR, NULL, 0);
        break;
    default:
        break;
    }
}

/* ---- Hooks called by usb.c in the USB service interrupt ---- */

static enum { PASS, HEADER, MINE } rx_state;
static size_t rx_header_len;
static uint8_t rx_msg[1 + 2 * (4 + READ_MAX) + 2];
static size_t rx_len;
static bool rx_overflow;
static bool enabled;

size_t debug_usb_rx(uint8_t b, uint8_t *out)
{
    if (b >= 0xF8 || !enabled) {
        out[0] = b; /* real-time messages may come anywhere and are never ours */
        return 1;
    }
    switch (rx_state) {
    case PASS:
        break;
    case HEADER:
        if (b == header[rx_header_len]) {
            if (++rx_header_len == sizeof(header)) {
                rx_state = MINE;
                rx_len = 0;
                rx_overflow = false;
            }
            return 0;
        } else {
            /* Not ours: let the held-back bytes through, then this one. */
            size_t n = rx_header_len;
            memcpy(out, header, n);
            rx_state = PASS;
            if (b == 0xF0) {
                rx_state = HEADER;
                rx_header_len = 1;
                return n;
            }
            out[n++] = b;
            return n;
        }
    case MINE:
        if (b < 0x80) {
            if (rx_len < sizeof(rx_msg)) {
                rx_msg[rx_len++] = b;
            } else {
                rx_overflow = true;
            }
            return 0;
        }
        rx_state = PASS;
        if (b == 0xF7) {
            if (!rx_overflow) {
                handle(rx_msg, rx_len);
            }
            return 0;
        }
        break; /* any other status byte ends our message unfinished */
    }

    if (b == 0xF0) {
        rx_state = HEADER;
        rx_header_len = 1;
        return 0;
    }
    out[0] = b;
    return 1;
}

void debug_usb_service(void)
{
    if (!enabled) {
        return;
    }
    if (!usb_midi_connected()) {
        reply_len = 0;
        log_tail = log_head;
        return;
    }
    if (crash_valid() && crash.count != 0 && HAL_GetTick() >= RUN_OK_MS) {
        crash.count = 0;
        crash.check = crash_sum();
    }
    /* A few messages per millisecond at most, so the firmware's own MIDI keeps flowing. */
    for (int i = 0; i < 4; i++) {
        if (reply_len == 0 && !take_log_line()) {
            return;
        }
        if (!usb_midi_send_message(reply, reply_len)) {
            return; /* no room yet: try again next time */
        }
        reply_len = 0;
    }
}

void debug_init(void)
{
    reset_cause = RCC->CSR;
    RCC->CSR |= RCC_CSR_RMVF;
    enabled = true;
}
