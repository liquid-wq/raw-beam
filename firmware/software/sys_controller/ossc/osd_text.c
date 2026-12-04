//
// Copyright (C) 2026  Liqui (github.com/liquid-wq)
//
// This file is part of Open Source Scan Converter project.
//
// This program is free software: you can redistribute it and/or modify
// it under the terms of the GNU General Public License as published by
// the Free Software Foundation, either version 3 of the License, or
// (at your option) any later version.
//
// This program is distributed in the hope that it will be useful,
// but WITHOUT ANY WARRANTY; without even the implied warranty of
// MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
// GNU General Public License for more details.
//
// You should have received a copy of the GNU General Public License
// along with this program.  If not, see <http://www.gnu.org/licenses/>.
//

// Popup messages on the OSD, received as lines over the JTAG UART or the
// virtual JTAG mailbox (rtl/osd_text_jtag.v).
//
//   M<t><row>|<row>|...\n   show a popup
//                           <t>   '0' = 2 s, '1' = 5 s, '2' = 10 s,
//                                 '3' = until replaced or removed
//                           a popup already shown with the same number of
//                           rows is updated in place
//                           <row> up to 32 characters: 1-16 go to the left
//                                 section, 17-32 to the right section
//                           up to OSDTXT_MAX_ROWS rows, first row highlighted
//   S<t><row>|<row>|...\n   status window: same rows and place, blue palette,
//                           no pulsing first row
//   L<t><row>|<row>|...\n   list window: up to OSDTXT_MAX_ROWS rows, status
//                           palette, first row highlighted without pulsing,
//                           closed with BACK on the remote control
//   R<r><text>\n            replace row r ('A' = 0) of a shown list in place;
//                           the text may end in a scrolling area (see below),
//                           which then scrolls over and over
//   H<r>\n                  highlight row r ('A' = 0) of a shown list in
//                           addition to the first row; '@' = first row only
//   C\n                     remove the popup
//
// Remote control keys outside the menu are reported to the host in
// misc_config[14:13] (read over the JTAG STATUS register, rtl/osd_text_jtag.v)
// for KEY_HOLD_MS: 1 = OK, 2 = UP, 3 = DOWN (UP and DOWN only while a list is
// shown; LEFT out of and RIGHT into the details of an entry also send OK).
// BACK while a list is shown closes it here. Whether a popup is on
// screen can be read in the same register (popup mode).
//
// A row may end in a scrolling area: byte 0x1e, '@'+column, '@'+width, then
// the text. It is shown from its start, scrolls after a pause until its end
// is visible, and the popup stays until then.
//
// The popup slides in from the bottom, centered, in the gold palette
// (rtl/ossc.v), with a pulsing first row. Character 0x01 is a trophy,
// character 0x02 an animated sparkle, character 0x07 the top left corner of a
// large animated sparkle covering 2x2 characters. Character columns 0-1 and
// 30-31 lie outside the box and show only the symbol pixels.
//
// Every line is answered with "OK\n" or "ERR\n" on the JTAG UART. Popups are
// not shown while the menu is open.

#include <string.h>
#include "system.h"
#include "alt_types.h"
#include "altera_avalon_jtag_uart_regs.h"
#include "altera_avalon_pio_regs.h"
#include "io.h"
#include "sys/alt_timestamp.h"
#include "altera_avalon_timer_regs.h"
#include "osd_generator_regs.h"
#include "av_controller.h"
#include "osd_text.h"

#define OSDTXT_LINE_MAX     220
#define OSDTXT_MAX_ROWS     16      // rtl/ossc.v: rows-1 in 4 bits
#define OSDTXT_WAIT_LOOPS   50000   // roughly 20-40 ms of polling between words
#define OSDTXT_NEXT_LOOPS   5000    // roughly 2-4 ms for a next line
#define OSDTXT_MAX_SPARKLES 8

#define SLIDE_IN_MS         400
#define SLIDE_OUT_MS        300
#define PULSE_MS            300
#define SPARKLE_MS          100

#define CHR_SPARKLE         0x02
#define CHR_SPARKLE_F0      0x03    // frames 0x03-0x06 in the character ROM
#define CHR_BIG_SPARKLE     0x07    // top left corner of a 2x2 character sparkle
#define CHR_BIG_F0          0x08    // 4 frames x 4 tiles (TL, TR, BL, BR) from 0x08
#define OSDTXT_MAX_BIG      4
#define CHR_SCROLL          0x1e    // start of a scrolling area, see show()
#define OSDTXT_SCROLL_MAX   160
#define SCROLL_MS           125     // per character
#define SCROLL_PAUSE_MS     1000    // before scrolling starts
#define SCROLL_END_MS       1500    // after the end is reached

// misc_config bits read by rtl/ossc.v
#define POPUP_MODE          (1UL<<31)
#define POPUP_XS_OFFS       29
#define POPUP_YS_OFFS       27
#define POPUP_ROWS_OFFS     23      // 4 bits
#define POPUP_SLIDE_OFFS    16      // 7 bits, units of 2 OSD pixels
#define POPUP_STATUS        (1UL<<15)    // status palette (blue) instead of gold
#define POPUP_MASK          0xffff8000UL
#define KEY_OFFS            13
#define KEY_MASK            (3UL<<KEY_OFFS)
#define KEY_HOLD_MS         100     // a key is reported this long,
#define KEY_GAP_MS          30      // then nothing this long, so that the host
                                    // also sees the same key twice in a row
#define KEY_QUEUE           4       // keys pressed meanwhile wait here

// popup kinds (pop.status)
#define KIND_POPUP          0
#define KIND_STATUS         1
#define KIND_LIST           2

// osd_config bit read by the OSD generator: separator in background color, thin frame
#define OSD_POPUP_STYLE     (1UL<<17)

#define SC_STATUS2_OFFS     4
#define SC_MISC_CONFIG_OFFS 24

extern volatile osd_regs *osd;
extern alt_u8 menu_active;
extern alt_u16 sys_ctrl;
extern avmode_t cm;
extern mode_data_t video_modes[];

// The OSD is drawn in source lines and source pixels. Sources with more than
// this many active lines (e.g. 480p) get the popup at double size, so that it
// covers the same share of the picture as with 240p sources.
#define POPUP_BIG_LINES     300

// popup bits, kept by update_sc_config()
alt_u32 osd_popup_misc;

static char line[OSDTXT_LINE_MAX];
static alt_u8 line_len;

typedef enum { POP_IDLE, POP_IN, POP_HOLD, POP_OUT } popup_state;

static struct {
    popup_state state;
    alt_u8 status;                      // status window: blue palette, no symbols animation
    alt_u32 elapsed_ms, hold_ms;
    alt_u16 dist;                       // start distance in units of 2 OSD pixels
    alt_u8 rows;
    alt_u8 xs, ys;                      // OSD size while the popup is shown
    osd_config_reg saved_cfg;
    alt_u32 saved_color;
    alt_u8 n_sparkles;
    alt_u8 sparkle_row[OSDTXT_MAX_SPARKLES], sparkle_col[OSDTXT_MAX_SPARKLES];
    alt_u8 n_big;
    alt_u8 big_row[OSDTXT_MAX_BIG], big_col[OSDTXT_MAX_BIG];
    alt_u8 scroll_row, scroll_col, scroll_w, scroll_len, scroll_pos;
    char scroll_txt[OSDTXT_SCROLL_MAX];
} pop;

static const char sparkle_seq[] = {0, 1, 2, 1, 0, 3};

static void put_char(alt_u8 row, alt_u8 col, char c)
{
    if ((row < OSDTXT_MAX_ROWS) && (col < 2*OSD_CHAR_COLS))
        osd->osd_array.data[row][col/OSD_CHAR_COLS][col%OSD_CHAR_COLS] = c;
}

static void put_big(alt_u8 i, alt_u8 frame)
{
    char b = CHR_BIG_F0 + 4*frame;

    put_char(pop.big_row[i],   pop.big_col[i],   b);
    put_char(pop.big_row[i],   pop.big_col[i]+1, b+1);
    put_char(pop.big_row[i]+1, pop.big_col[i],   b+2);
    put_char(pop.big_row[i]+1, pop.big_col[i]+1, b+3);
}

static void scroll_draw(alt_u8 pos)
{
    alt_u8 i;

    pop.scroll_pos = pos;
    for (i = 0; i < pop.scroll_w; i++)
        put_char(pop.scroll_row, pop.scroll_col+i, (pos+i < pop.scroll_len) ? pop.scroll_txt[pos+i] : ' ');
}

static void reply(const char *s)
{
    while (*s) {
        if (IORD_ALTERA_AVALON_JTAG_UART_CONTROL(JTAG_UART_0_BASE) & ALTERA_AVALON_JTAG_UART_CONTROL_WSPACE_MSK)
            IOWR_ALTERA_AVALON_JTAG_UART_DATA(JTAG_UART_0_BASE, *s++);
        else
            return; // no host attached: drop the reply instead of blocking
    }
}

static alt_u32 popup_bits, key_bits, key_t0;
static alt_u8 key_gap, key_q[KEY_QUEUE], key_qn;

static void write_misc(void)
{
    osd_popup_misc = popup_bits | key_bits;
    IOWR_32DIRECT(SC_CONFIG_0_BASE, SC_MISC_CONFIG_OFFS,
                  (IORD_32DIRECT(SC_CONFIG_0_BASE, SC_MISC_CONFIG_OFFS) & ~(POPUP_MASK|KEY_MASK)) | osd_popup_misc);
}

static void set_popup_misc(alt_u32 bits)
{
    popup_bits = bits;
    write_misc();
}

static void set_slide(alt_u16 slide)
{
    set_popup_misc(POPUP_MODE |
                   ((alt_u32)pop.xs << POPUP_XS_OFFS) |
                   ((alt_u32)pop.ys << POPUP_YS_OFFS) |
                   ((alt_u32)(pop.rows-1) << POPUP_ROWS_OFFS) |
                   ((alt_u32)slide << POPUP_SLIDE_OFFS) |
                   ((pop.status != KIND_POPUP) ? POPUP_STATUS : 0));
}

// ms since the previous call, from the timestamp timer. The main loop
// restarts that timer now and then; a smaller value than before counts
// from the restart.
static alt_u32 last_ts, ts_rem;

static alt_u32 ts_now(void)
{
    // the timestamp timer runs once through its 32-bit period (~159 s at
    // 27 MHz) and then stops; restart it so that time keeps advancing
    if (!(IORD_ALTERA_AVALON_TIMER_STATUS(TIMER_0_BASE) & ALTERA_AVALON_TIMER_STATUS_RUN_MSK)) {
        alt_timestamp_start();
        last_ts = 0;
    }
    return alt_timestamp();
}

static alt_u32 elapsed_ms(void)
{
    alt_u32 now, d;

    now = ts_now();
    d = (now >= last_ts) ? (now - last_ts) : now;

    last_ts = now;
    d += ts_rem;
    ts_rem = d % (TIMER_0_FREQ/1000);
    d /= (TIMER_0_FREQ/1000);
    return (d > 100) ? 100 : d;     // limit jumps after long blocking calls
}

static void popup_end(int restore_text)
{
    set_popup_misc(0);
    osd->osd_config.data &= ~OSD_POPUP_STYLE;
    osd->osd_config.x_offset = pop.saved_cfg.x_offset;
    osd->osd_config.y_offset = pop.saved_cfg.y_offset;
    osd->osd_config.border_color = pop.saved_cfg.border_color;
    osd->osd_config.x_size = pop.saved_cfg.x_size;
    osd->osd_config.y_size = pop.saved_cfg.y_size;
    osd->osd_config.enable = pop.saved_cfg.enable;
    osd->osd_config.status_timeout = pop.saved_cfg.status_timeout;
    if (restore_text) {
        osd->osd_sec_enable[0].mask = 0;
        osd->osd_sec_enable[1].mask = 0;
        osd->osd_row_color.mask = pop.saved_color;
    }
    pop.state = POP_IDLE;
}

// Write one row from p up to '|' or the end of the line; returns the position
// of that '|' or end. Records sparkles and a scrolling area.
static const char *put_row(alt_u8 row, const char *p)
{
    alt_u8 col;
    char c;

    for (col = 0; *p && (*p != '|'); p++, col++) {
        c = *p;
        if ((c == CHR_SCROLL) && p[1] && p[2]) {
            // scrolling area: 0x1e, '@'+column, '@'+width, text up to the row end
            pop.scroll_row = row;
            pop.scroll_col = p[1] - '@';
            pop.scroll_w = p[2] - '@';
            for (p += 3, pop.scroll_len = 0; *p && (*p != '|'); p++)
                if (pop.scroll_len < OSDTXT_SCROLL_MAX)
                    pop.scroll_txt[pop.scroll_len++] = *p;
            if ((pop.scroll_col >= 2*OSD_CHAR_COLS) || (pop.scroll_col + pop.scroll_w > 2*OSD_CHAR_COLS))
                pop.scroll_len = 0;
            break;
        }
        if (col >= 2*OSD_CHAR_COLS)
            continue;
        if ((c == CHR_SPARKLE) && (pop.n_sparkles < OSDTXT_MAX_SPARKLES)) {
            pop.sparkle_row[pop.n_sparkles] = row;
            pop.sparkle_col[pop.n_sparkles] = col;
            pop.n_sparkles++;
        } else if ((c == CHR_BIG_SPARKLE) && (pop.n_big < OSDTXT_MAX_BIG)) {
            pop.big_row[pop.n_big] = row;
            pop.big_col[pop.n_big] = col;
            pop.n_big++;
        }
        osd->osd_array.data[row][col/OSD_CHAR_COLS][col%OSD_CHAR_COLS] = c;
    }
    return p;
}

static int list_shown(void)
{
    return ((pop.state == POP_IN) || (pop.state == POP_HOLD)) && (pop.status == KIND_LIST);
}

// R<r><text>: replace one row of a shown list
static int replace_row(const char *p)
{
    alt_u8 row = (alt_u8)(*p - 'A');

    if (!list_shown() || (row >= pop.rows) || menu_active)
        return -1;
    if (pop.scroll_len && (pop.scroll_row == row))
        pop.scroll_len = 0;
    memset((void*)osd->osd_array.data[row], 0, sizeof(osd->osd_array.data[0]));
    put_row(row, p+1);
    if (pop.scroll_len && (pop.scroll_row == row)) {
        scroll_draw(0);
        pop.elapsed_ms = 0;     // scrolling starts again with its pause
    }
    return 0;
}

// H<r>: highlight row r of a shown list besides the first row
static int highlight_row(const char *p)
{
    alt_u8 row = (alt_u8)(*p - 'A');

    if (!list_shown())
        return -1;
    osd->osd_row_color.mask = 1 | (((*p >= 'A') && (row < pop.rows)) ? (1UL << row) : 0);
    return 0;
}

static int show(const char *p, alt_u8 status)
{
    alt_u8 row = 0, col, old_rows = pop.rows;
    popup_state old_state = pop.state;

    if ((*p < '0') || (*p > '3') || menu_active)
        return -1;
    // '3': stays until the next message replaces it or C removes it
    pop.hold_ms = (*p == '0') ? 2000 : (*p == '1') ? 5000 : (*p == '2') ? 10000 : 0xFFFFFFFFUL;
    p++;

    if (pop.state == POP_IDLE) {
        pop.saved_cfg.data = osd->osd_config.data;
        pop.saved_color = osd->osd_row_color.mask;
    }

    memset((void*)osd->osd_array.data, 0, OSDTXT_MAX_ROWS*sizeof(osd->osd_array.data[0]));
    pop.n_sparkles = 0;
    pop.n_big = 0;
    pop.scroll_len = 0;

    while (row < OSDTXT_MAX_ROWS) {
        p = put_row(row, p);
        row++;
        if (*p != '|')
            break;
        p++;
    }
    pop.rows = row;
    for (col = 0; col < pop.n_big; col++)
        put_big(col, 2);
    if (pop.scroll_len) {
        scroll_draw(0);
        // stay until the whole text has been shown
        if (pop.scroll_len > pop.scroll_w) {
            alt_u32 need = SCROLL_PAUSE_MS + (alt_u32)(pop.scroll_len - pop.scroll_w)*SCROLL_MS + SCROLL_END_MS;
            if (need > pop.hold_ms)
                pop.hold_ms = need;
        }
    }

    // A popup that is already up with the same number of rows is updated in
    // place (no new slide-in), e.g. for a progress bar.
    if (((old_state == POP_IN) || (old_state == POP_HOLD)) && (row == old_rows) && (pop.status == status)) {
        osd->osd_row_color.mask = 1;
        osd->osd_sec_enable[0].mask = (1<<row)-1;
        osd->osd_sec_enable[1].mask = (1<<row)-1;
        osd->osd_config.status_refresh = 1;
        if (old_state == POP_HOLD)
            pop.elapsed_ms = 0;   // hold time starts again
        return 0;
    }

    // size: as the menu for the current mode, doubled for high-line sources
    {
        alt_u8 add = (video_modes[cm.id].v_active > POPUP_BIG_LINES) ? 1 : 0;
        pop.xs = (pop.saved_cfg.x_size + add > 3) ? 3 : pop.saved_cfg.x_size + add;
        pop.ys = (pop.saved_cfg.y_size + add > 3) ? 3 : pop.saved_cfg.y_size + add;
    }

    // start below the visible area: box height + bottom margin, in units of
    // 2 OSD pixels (rtl/ossc.v scales them with the y size)
    pop.dist = (((alt_u16)row*8 + 24) >> 1) + 2;

    osd->osd_row_color.mask = 1;
    osd->osd_sec_enable[0].mask = (1<<row)-1;
    osd->osd_sec_enable[1].mask = (1<<row)-1;

    pop.status = status;
    set_slide(pop.dist);
    osd->osd_config.x_offset = 1;
    osd->osd_config.y_offset = 1;
    osd->osd_config.border_color = 2;
    osd->osd_config.x_size = pop.xs;
    osd->osd_config.y_size = pop.ys;
    osd->osd_config.data |= OSD_POPUP_STYLE;
    osd->osd_config.enable = 1;
    osd->osd_config.status_timeout = 2;
    osd->osd_config.status_refresh = 1;

    pop.state = POP_IN;
    pop.elapsed_ms = 0;
    elapsed_ms();   // start counting from now
    return 0;
}

// The OSSC's own status line or menu is about to use the OSD: end a popup at
// once and restore the OSD settings (text and row enables are rewritten by the caller).
void osd_text_yield(void)
{
    if (pop.state != POP_IDLE)
        popup_end(0);
}

static int clear(void)
{
    if ((pop.state == POP_IN) || (pop.state == POP_HOLD)) {
        pop.state = POP_OUT;
        pop.elapsed_ms = 0;
    }
    return 0;
}

static void key_tick(void);

// Remote control key outside the menu (OSD_KEY_*, see osd_text.h)
alt_u8 osd_text_key(alt_u8 key)
{
    alt_u8 list = list_shown();
    // The host highlights no entry row (only row 0) while it shows the
    // details of an entry, see highlight_row().
    alt_u8 details = list && (osd->osd_row_color.mask == 1);
    alt_u32 code;

    if (key == OSD_KEY_BACK) {
        if (list) {
            clear();
            key_qn = 0;
        }
        return list;
    } else if (key == OSD_KEY_OK) {
        code = 1;       // opens the list, or toggles the details of the selected entry
    } else if (!list) {
        return 0;
    } else if ((key == OSD_KEY_LEFT) || (key == OSD_KEY_RIGHT)) {
        // LEFT back from the details, RIGHT into them; both toggle like OK
        if (details != (key == OSD_KEY_LEFT))
            return 1;
        code = 1;
    } else {
        code = (key == OSD_KEY_UP) ? 2 : 3;
    }
    if (key_qn < KEY_QUEUE)
        key_q[key_qn++] = (alt_u8)code;
    key_tick();
    return 1;
}

// Reports queued keys one after another: KEY_HOLD_MS set, KEY_GAP_MS clear.
static void key_tick(void)
{
    alt_u32 now = ts_now();
    alt_u32 t = (now < key_t0) ? 0xffffffffUL : now - key_t0;
    alt_u8 i;

    if (key_bits) {
        if (t < (alt_u32)KEY_HOLD_MS*(TIMER_0_FREQ/1000))
            return;
        key_bits = 0;
        key_gap = 1;
        key_t0 = now;
        write_misc();
        return;
    }
    if (key_gap) {
        if (t < (alt_u32)KEY_GAP_MS*(TIMER_0_FREQ/1000))
            return;
        key_gap = 0;
    }
    if (!key_qn)
        return;
    key_bits = (alt_u32)key_q[0] << KEY_OFFS;
    for (i = 1; i < key_qn; i++)
        key_q[i-1] = key_q[i];
    key_qn--;
    key_t0 = now;
    write_misc();
}

static void popup_tick(void)
{
    alt_u32 t, f, s;
    alt_u8 i, frame;

    if (pop.state == POP_IDLE)
        return;

    if (menu_active) {          // the menu takes over the OSD
        popup_end(0);
        return;
    }

    pop.elapsed_ms += elapsed_ms();
    t = pop.elapsed_ms;
    osd->osd_config.status_refresh = 1;     // keep the OSD visible

    switch (pop.state) {
    case POP_IN:
        if (t >= SLIDE_IN_MS) {
            set_slide(0);
            pop.state = POP_HOLD;
            pop.elapsed_ms = 0;
        } else {
            // ease out: distance * (1 - t/T)^2
            f = SLIDE_IN_MS - t;
            set_slide((alt_u16)(((alt_u32)pop.dist * f * f) / ((alt_u32)SLIDE_IN_MS*SLIDE_IN_MS)));
        }
        break;
    case POP_HOLD:
        if (t >= pop.hold_ms) {
            pop.state = POP_OUT;
            pop.elapsed_ms = 0;
            break;
        }
        if (pop.status == KIND_POPUP)
            osd->osd_row_color.mask = ((t / PULSE_MS) & 1) ? 0 : 1;
        frame = sparkle_seq[(t / SPARKLE_MS) % sizeof(sparkle_seq)];
        for (i = 0; i < pop.n_sparkles; i++) {
            s = (i & 1) ? (frame + 2) % 4 : frame;  // neighbours out of phase
            osd->osd_array.data[pop.sparkle_row[i]][pop.sparkle_col[i]/OSD_CHAR_COLS][pop.sparkle_col[i]%OSD_CHAR_COLS] = CHR_SPARKLE_F0 + s;
        }
        for (i = 0; i < pop.n_big; i++)
            put_big(i, (i & 1) ? (frame + 2) % 4 : frame);
        if (pop.scroll_len > pop.scroll_w) {
            // a list stays open: its scrolling text starts over after the end pause
            if ((pop.status == KIND_LIST) &&
                (t >= SCROLL_PAUSE_MS + (alt_u32)(pop.scroll_len - pop.scroll_w)*SCROLL_MS + SCROLL_END_MS)) {
                pop.elapsed_ms = 0;
                t = 0;
            }
            s = (t < SCROLL_PAUSE_MS) ? 0 : (t - SCROLL_PAUSE_MS) / SCROLL_MS;
            if (s > (alt_u32)(pop.scroll_len - pop.scroll_w))
                s = pop.scroll_len - pop.scroll_w;
            if (s != pop.scroll_pos)
                scroll_draw((alt_u8)s);
        }
        break;
    case POP_OUT:
        osd->osd_row_color.mask = 1;
        if (t >= SLIDE_OUT_MS) {
            popup_end(1);
        } else {
            // ease in: distance * (t/T)^2
            set_slide((alt_u16)(((alt_u32)pop.dist * t * t) / ((alt_u32)SLIDE_OUT_MS*SLIDE_OUT_MS)));
        }
        break;
    default:
        break;
    }
}

static alt_u32 rx_status(void)
{
    return (IORD_32DIRECT(SC_CONFIG_0_BASE, SC_STATUS2_OFFS) >> 20) & 0x3ff;
}

static void feed(char c)
{
    int ret;

    if (c == '\r')
        return;

    if (c != '\n') {
        if (line_len < OSDTXT_LINE_MAX-1)
            line[line_len++] = c;
        return;
    }

    line[line_len] = 0;
    if (line[0] == 'M')
        ret = show(line+1, 0);
    else if (line[0] == 'S')
        ret = show(line+1, KIND_STATUS);
    else if (line[0] == 'L')
        ret = show(line+1, KIND_LIST);
    else if ((line[0] == 'R') && (line_len >= 2))
        ret = replace_row(line+1);
    else if ((line[0] == 'H') && (line_len == 2))
        ret = highlight_row(line+1);
    else if ((line[0] == 'C') && (line_len == 1))
        ret = clear();
    else
        ret = -1;
    line_len = 0;

    reply(ret ? "ERR\n" : "OK\n");
}

void osd_text_poll(void)
{
    alt_u32 d, s;
    int n, i;
    char w[4];
    alt_u8 got = 0;

#ifdef OSDTXT_SELFTEST
    // test builds only: show a fixed popup periodically
    static alt_u32 selftest_ctr;
    if (++selftest_ctr == 900) {
        selftest_ctr = 0;
        show("1\x01\x02 ACHIEVEMENT  UNLOCKED! \x02|   Self test|   Popup ready", 0);
    }
#endif

    popup_tick();
    key_tick();

    while ((d = IORD_ALTERA_AVALON_JTAG_UART_DATA(JTAG_UART_0_BASE)) & ALTERA_AVALON_JTAG_UART_DATA_RVALID_MSK)
        feed(d & ALTERA_AVALON_JTAG_UART_DATA_DATA_MSK);

    // virtual JTAG mailbox: sc_status2[29:20] = {echo, empty, byte[7:0]},
    // byte selected by sys_ctrl[11:10]. Once a line has started, wait a
    // little for the following words so that a message is handled in one go.
    // After a complete line, wait shortly for a next one: one remote key sends
    // several lines, and each return to the main loop costs a video frame.
    for (n = 0; n < OSDTXT_WAIT_LOOPS; n++) {
        s = rx_status();
        if (((s >> 9) & 1) != ((sys_ctrl & OSD_TEXT_POP) ? 1 : 0))
            continue;  // previous pop not finished yet (takes a few cycles)
        if (s & (1<<8)) {
            if ((line_len == 0) && (!got || (n >= OSDTXT_NEXT_LOOPS)))
                break;
            continue;
        }
        got = 1;
        for (i = 0; i < 4; i++) {
            sys_ctrl = (sys_ctrl & ~OSD_TEXT_SEL_MASK) | (i << OSD_TEXT_SEL_OFFS);
            IOWR_ALTERA_AVALON_PIO_DATA(PIO_0_BASE, sys_ctrl);
            w[i] = rx_status() & 0xff;
        }
        sys_ctrl ^= OSD_TEXT_POP;
        IOWR_ALTERA_AVALON_PIO_DATA(PIO_0_BASE, sys_ctrl);
        for (i = 0; i < 4; i++)
            if (w[i])
                feed(w[i]);
        n = 0;
    }
    if (line_len)
        line_len = 0;  // sender stopped in the middle of a line: drop it
}
