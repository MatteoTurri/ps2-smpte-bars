/*
 * PS2 video test pattern generator.
 *
 * Drives every output mode the GS can produce and, in the SDTV modes, every
 * horizontal dot clock it can produce, so you can set up a RetroTink 4K (or
 * any scaler) against a known reference:
 *
 *   100% SMPTE bars  - per-channel gain and levels.
 *   1px grating      - horizontal sample rate and sampling phase.
 *
 * Two views:
 *   MENU    - scrollable list to pick a resolution (Left/Right stage the SDTV
 *             width).
 *   PATTERN - the pattern in the selected mode, with an optional HUD.
 *             Left/Right step the dot clock live.
 */
#include <stdio.h>
#include <string.h>
#include <kernel.h>
#include <sifrpc.h>
#include <loadfile.h>
#include <libpad.h>

#include <rom0_info.h>

#include <gsKit.h>
#include <dmaKit.h>
#include <gsToolkit.h>
#include <gsFontM.h>

#include "video_modes.h"
#include "smpte.h"

/* Bounded vsync wait — overrides gsKit's own symbol.
 *
 * gsKit_vsync_wait() in the library spins forever on the GS vsync flag:
 *     *GS_CSR = *GS_CSR & 8;  while(!(*GS_CSR & 8));
 * If a video mode never produces a vsync (observed with 576p on some
 * consoles/BIOSes), that bit is never set and the EE hangs hard — even when
 * the wait happens deep inside gsKit_init_screen, so nothing can recover and
 * even Triangle is dead. gsKit is archived one-function-per-object, so defining
 * the symbol here makes the linker use this bounded version everywhere: normal
 * modes still exit on the real vsync immediately, but a non-syncing mode gives
 * up after a timeout instead of locking the machine. */
#define VSYNC_TIMEOUT 0x800000
void gsKit_vsync_wait(void)
{
    u32 t = 0;
    *GS_CSR = *GS_CSR & 8;
    while (!(*GS_CSR & 8) && ++t < VSYNC_TIMEOUT) { }
}

/* Native 576p (SetGsCrt mode 0x53) was added to the PS2 BIOS in ROM v1.80.
 * On older consoles SetGsCrt(0x53) sets no valid timing, so the GS produces no
 * vsync and 576p hangs/black-screens. We detect the ROM version and, when it is
 * older than 1.80, drive the PCRTC timing registers directly with the values GS
 * Mode Selector uses. gsKit's DISPLAY/DISPFB (DW=1280, MagH=1 for our 640-wide
 * framebuffer) are already correct, so only the analog timing needs poking. */
#define GS_REG(off) (*(volatile u64 *)(0x12000000 + (off)))

static int g_rom_ver = 0;   /* e.g. 170 == ROM 1.70; < 180 lacks native 576p */

static int read_rom_version(void)
{
    char rn[16];
    int i;
    GetRomName(rn);             /* "VVVVRTYYYYMMDD", 14 chars, not terminated */
    for (i = 0; i < 4; i++)
        if (rn[i] < '0' || rn[i] > '9')
            return 0;           /* unparsable -> treat as old (safe to poke) */
    return (rn[0]-'0')*1000 + (rn[1]-'0')*100 + (rn[2]-'0')*10 + (rn[3]-'0');
}

static void force_576p_timing(void)
{
    volatile int sink = 0;
    int i;
    GS_REG(0x10) = 0x00000017424B0504ULL;  /* SMODE1 */
    GS_REG(0x40) = 0x000402E02003C827ULL;  /* SYNCH1 */
    GS_REG(0x50) = 0x0019CA67ULL;          /* SYNCH2 */
    GS_REG(0x60) = 0x00A9000002700005ULL;  /* SYNCV  (576p @50Hz) */
    GS_REG(0x20) = 0x0ULL;                 /* SMODE2 progressive    */
    GS_REG(0x30) = 0x4ULL;                 /* SRFSH  */
    GS_REG(0x10) = 0x0000001742490504ULL;  /* SMODE1 PLL program     */
    for (i = 0; i < 500000; i++) sink = i; /* let the PLL settle     */
    GS_REG(0x10) = 0x0000001742480504ULL;  /* SMODE1 release PLL reset */
    (void)sink;
}

/* FontM renders a fixed 26x26 monospace cell at scale 1.0: both the per-glyph
 * X advance and the line height are 26*scale pixels, so a single number -- the
 * cell size in framebuffer pixels -- fixes the text size and the layout.
 *
 * We derive it from the *width* (how many columns must fit), so a line of N
 * characters always spans the same fraction of the screen and can never run
 * past the edge. The SDTV width axis makes that alone insufficient: at 320 or
 * 256 pixels wide a 40-column cell is 7 pixels, and a 26x26 glyph scaled to 7
 * pixels is mush -- the height does not shrink with the width, so it is also
 * only 7 scanlines tall where 640-wide gets 15. Hence the floor below: when it
 * kicks in fewer columns fit, and callers ask text_cols() how much room they
 * really have and pick a shorter wording. */
#define FONTM_CELL 26.0f
#define MENU_COLS  40.0f   /* design width: 40 chars span ~92% of the screen */
#define HUD_COLS   44.0f
#define TEXT_MARGIN   0.04f  /* left/right margin as a fraction of width      */
#define TEXT_MIN_CELL 10.0f  /* smallest legible cell, framebuffer pixels     */

enum { VIEW_MENU, VIEW_PATTERN };

static GSGLOBAL *gsGlobal;
static GSFONTM  *gsFontM;

/* libpad working buffer: 256 bytes, 64-byte aligned. */
static char pad_buf[256] __attribute__((aligned(64)));

/* ------------------------------------------------------------------ pads */

static void load_pad_modules(void)
{
    SifInitRpc(0);
    SifLoadModule("rom0:SIO2MAN", 0, NULL);
    SifLoadModule("rom0:PADMAN", 0, NULL);
}

static void wait_pad_ready(void)
{
    int state;
    do {
        state = padGetState(0, 0);
    } while (state != PAD_STATE_STABLE && state != PAD_STATE_FINDCTP1);
}

static void pad_init(void)
{
    padInit(0);
    padPortOpen(0, 0, pad_buf);
    wait_pad_ready();
}

/* ----------------------------------------------------------------- video */

/* Force the PCRTC decimation factor for an SDTV mode.
 *
 * gsKit derives MagH as `DW / Width - 1` (gsInit.c) with integer division from
 * a nominal DW of 2880 VCK units. That lands on the factor real PS2 software
 * uses for 640/512/384, but on 320 it picks 9 and on 256 it picks 11 -- dot
 * clocks no game produces and that no scaler's PS2 sample-rate table knows
 * about. So we set MagH/DW ourselves for every width and stop depending on
 * that truncation.
 *
 * gsKit_init_screen() has already centred the framebuffer using its own DW
 * (it leaves gsGlobal->DW == (MagH+1) * Width), so shifting StartX by half the
 * difference keeps the picture exactly where gsKit put it. DISPLAY1/2 are only
 * written by gsInit.c -- never per frame -- so re-emitting them here sticks. */
static void apply_sdtv_decimation(const SdtvWidth *sw)
{
    gsGlobal->StartX += (gsGlobal->DW - sw->dw) / 2;
    gsGlobal->MagH    = sw->factor - 1;
    gsGlobal->DW      = sw->dw;

    gsKit_set_display_offset(gsGlobal, 0, 0);
}

/* (Re)configure the GS for the given mode index and prepare it for drawing.
 * w_idx selects the horizontal width; it is ignored for non-SDTV modes. */
static void apply_mode(int idx, int w_idx)
{
    const VideoMode *m  = &g_modes[idx];
    const SdtvWidth *sw = m->sdtv ? &g_sd_widths[w_idx] : NULL;

    gsGlobal->Mode            = m->mode;
    gsGlobal->Interlace       = m->interlace;
    gsGlobal->Field           = m->field;
    gsGlobal->Width           = sw ? sw->width : m->width;
    gsGlobal->Height          = m->height;
    gsGlobal->PSM             = m->psm;
    gsGlobal->PSMZ            = GS_PSMZ_16;       /* unused, Z disabled */
    gsGlobal->ZBuffering      = GS_SETTING_OFF;
    gsGlobal->DoubleBuffering = m->dbuf;
    gsGlobal->Dithering       = GS_SETTING_OFF;   /* exact, deterministic levels */
    gsGlobal->PrimAlphaEnable = GS_SETTING_OFF;   /* no blending: write colors verbatim */
    gsGlobal->PrimAAEnable    = GS_SETTING_OFF;   /* no AA on bar edges */

    gsKit_vram_clear(gsGlobal);
    gsKit_init_screen(gsGlobal);

    if (sw)
        apply_sdtv_decimation(sw);

    gsKit_mode_switch(gsGlobal, GS_ONESHOT);
    gsKit_set_test(gsGlobal, GS_ATEST_OFF);

    /* On pre-1.80 ROMs the BIOS can't set up 576p: drive the PCRTC ourselves. */
    if (m->mode == GS_MODE_DTV_576P && g_rom_ver < 180)
        force_576p_timing();

    /* The font texture lives in VRAM, which we just cleared: re-upload it. */
    gsKit_fontm_upload(gsGlobal, gsFontM);
}

/* Width available to text, in framebuffer pixels. */
static float text_usable(void)
{
    return gsGlobal->Width * (1.0f - 2.0f * TEXT_MARGIN);
}

/* Glyph cell for a `cols`-column design, honouring the legibility floor. */
static float text_cell(float cols)
{
    float cell = text_usable() / cols;
    return (cell < TEXT_MIN_CELL) ? TEXT_MIN_CELL : cell;
}

/* How many characters actually fit on a line drawn with `cell`: the design
 * columns, or fewer when the floor raised the cell above the fitting size. */
static int text_cols(float cell)
{
    return (int)(text_usable() / cell);
}

/* Menu layout.
 *
 * Only the top of the title and the bottom of the footer are fractions of the
 * height; everything between them is spaced off the line height. Fractions of
 * the height collapse when the height is small relative to the width -- 1080i
 * is 1920x540, where the line height is 44 pixels against a 0.06*H = 32 pixel
 * header gap, so title, subtitle and first row landed on top of each other --
 * and a footer pinned at 0.93*H hangs its cell off the bottom of the screen. */
#define MENU_TOP_Y 0.05f
#define MENU_BOT_Y 0.96f

static float menu_line_h(void)
{
    return text_cell(MENU_COLS);
}

static float menu_sub_y(void)
{
    return gsGlobal->Height * MENU_TOP_Y + menu_line_h() * 1.3f;
}

static float menu_list_top(void)
{
    return menu_sub_y() + menu_line_h() * 1.6f;
}

static float menu_foot_y(void)
{
    return gsGlobal->Height * MENU_BOT_Y - menu_line_h();
}

/* How many menu rows fit on screen in the current mode. */
static int menu_visible(void)
{
    float lineH = menu_line_h();
    float top   = menu_list_top();
    float bot   = menu_foot_y() - lineH * 0.4f;   /* gap above the footer */
    int v = (int)((bot - top) / lineH);
    if (v < 1) v = 1;
    if (v > g_mode_count) v = g_mode_count;
    return v;
}

/* ------------------------------------------------------------------ views */

/* Subtitle under the title: everything you need to set up a sampling scaler
 * for the highlighted mode, or just the cable hint when there is no width
 * axis. Drops to a compact wording when `cols` is all the line can hold -- the
 * narrow widths are exactly the ones whose numbers you need to read. Written
 * into `out` (>= 48 bytes). */
static void mode_summary(int idx, int w_idx, int cols, char *out, int outsz)
{
    const VideoMode *m = &g_modes[idx];

    if (m->sdtv) {
        const SdtvWidth *sw = &g_sd_widths[w_idx];
        int t = sdtv_samples_x10(m->mode, sw->factor);

        snprintf(out, outsz, "%dw  ADC %d  dec %d  %d.%d spl",
                 sw->width, sdtv_master_rate(m->mode), sw->factor, t / 10, t % 10);
        if ((int)strlen(out) > cols)
            snprintf(out, outsz, "%dw dec%d %d.%dspl",
                     sw->width, sw->factor, t / 10, t % 10);
    } else {
        snprintf(out, outsz, "(%s)", m->signal);
    }
}

/* Bottom hint, in decreasing length: the narrow SDTV widths cannot hold the
 * full one, and a line that does not fit is a line drawn off the screen. */
static const char *const menu_hints[] = {
    "Up/Dn move  L/R width  L1/R1 page  X sel",
    "Up/Dn move  L/R width  X sel",
    "Up/Dn  L/R width  X",
};

static void draw_menu(int cursor, int active, int w_idx)
{
    int   W = gsGlobal->Width;
    int   H = gsGlobal->Height;
    float lineH   = menu_line_h();
    int   cols    = text_cols(lineH);
    float scale   = lineH / FONTM_CELL;
    float x       = W * TEXT_MARGIN;
    float listTop = menu_list_top();
    int   visible = menu_visible();
    const char *hint = menu_hints[2];
    int   start, i;
    char  summary[48];

    u64 cBg    = GS_SETREG_RGBAQ(0x00, 0x00, 0x00, 0x80, 0x00);
    u64 cTitle = GS_SETREG_RGBAQ(0x80, 0xC0, 0xFF, 0x80, 0x00);
    u64 cDim   = GS_SETREG_RGBAQ(0x70, 0x70, 0x70, 0x80, 0x00);
    u64 cSel   = GS_SETREG_RGBAQ(0xFF, 0xFF, 0xFF, 0x80, 0x00);
    u64 cFoot  = GS_SETREG_RGBAQ(0x55, 0x55, 0x55, 0x80, 0x00);

    start = cursor - visible / 2;
    if (start > g_mode_count - visible) start = g_mode_count - visible;
    if (start < 0) start = 0;

    gsKit_clear(gsGlobal, cBg);

    float ax = W * (1.0f - TEXT_MARGIN) - lineH;   /* scroll arrow x */

    gsKit_fontm_print_scaled(gsGlobal, gsFontM, x, H * MENU_TOP_Y, 2,
                             scale, cTitle, "PS2 Video Test Patterns");

    mode_summary(cursor, w_idx, cols, summary, sizeof(summary));
    gsKit_fontm_print_scaled(gsGlobal, gsFontM, x, menu_sub_y(), 2,
                             scale, cFoot, summary);

    for (i = 0; i < visible; i++) {
        int  idx = start + i;
        char row[80];
        char wbuf[12];
        char cur  = (idx == cursor) ? '>' : ' ';
        char mark = (idx == active) ? '*' : ' ';
        u64  col  = (idx == cursor) ? cSel : cDim;
        int  namew, padw;

        /* The width is one global setting shared by all four SDTV modes, so
         * every SDTV row shows it; only the highlighted one gets the arrows
         * that say Left/Right will change it. */
        wbuf[0] = '\0';
        if (g_modes[idx].sdtv)
            snprintf(wbuf, sizeof(wbuf), (idx == cursor) ? "<%d>" : " %d ",
                     g_sd_widths[w_idx].width);

        /* Names get 17 columns so the width field lines up, and may run past
         * that (the long VGA names do) as long as the row still fits: at the
         * narrow widths it does not, so truncate rather than draw off-screen. */
        namew = cols - 3 - (g_modes[idx].sdtv ? 5 : 0);
        if (namew < 1) namew = 1;
        padw = (namew < 17) ? namew : 17;

        snprintf(row, sizeof(row), "%c%c %-*.*s%s", cur, mark, padw, namew,
                 g_modes[idx].name, wbuf);
        gsKit_fontm_print_scaled(gsGlobal, gsFontM, x,
                                 listTop + i * lineH, 2, scale, col, row);
    }

    if (start > 0)
        gsKit_fontm_print_scaled(gsGlobal, gsFontM, ax, listTop, 2,
                                 scale, cDim, "^");
    if (start + visible < g_mode_count)
        gsKit_fontm_print_scaled(gsGlobal, gsFontM, ax,
                                 listTop + (visible - 1) * lineH, 2, scale, cDim, "v");

    for (i = 0; i < (int)(sizeof(menu_hints) / sizeof(menu_hints[0])); i++)
        if ((int)strlen(menu_hints[i]) <= cols) { hint = menu_hints[i]; break; }

    gsKit_fontm_print_scaled(gsGlobal, gsFontM, x, menu_foot_y(), 2,
                             scale, cFoot, hint);

    gsKit_queue_exec(gsGlobal);
    gsKit_sync_flip(gsGlobal);
}

static void draw_pattern(int active, int w_idx, int pattern, int level_idx,
                         int show_hud)
{
    const VideoMode   *m   = &g_modes[active];
    const LevelPreset *lvl = &g_levels[level_idx];
    int W = gsGlobal->Width;
    int H = gsGlobal->Height;

    u64 floor_col = GS_SETREG_RGBAQ(lvl->floor, lvl->floor, lvl->floor, 0x80, 0x00);
    gsKit_clear(gsGlobal, floor_col);

    pattern_draw(gsGlobal, pattern, lvl);

    if (show_hud) {
        float lineH = text_cell(HUD_COLS);
        int   cols  = text_cols(lineH);
        float scale = lineH / FONTM_CELL;
        float x     = W * TEXT_MARGIN;
        float y     = H * 0.05f;
        u64   col   = GS_SETREG_RGBAQ(0x60, 0x60, 0x60, 0x80, 0x00);
        char  line[4][64];
        int   n = 0, i;

        /* The cable hint belongs to the summary line -- mode_summary() prints
         * it for every non-SDTV mode -- so the name stands alone here. Putting
         * m->signal in both made the HUD read "480p  (component)" and then
         * "(component)" on the next line. */
        snprintf(line[n++], sizeof(line[0]), "%s", m->name);
        mode_summary(active, w_idx, cols, line[n], sizeof(line[0]));
        n++;

        snprintf(line[n], sizeof(line[0]), "%s  %s  O=menu",
                 lvl->name, pattern_name(pattern));
        if ((int)strlen(line[n]) > cols) {
            snprintf(line[n++], sizeof(line[0]), "%s", lvl->name);
            snprintf(line[n++], sizeof(line[0]), "%s  O=menu",
                     pattern_name(pattern));
        } else {
            n++;
        }

        for (i = 0; i < n; i++)
            gsKit_fontm_print_scaled(gsGlobal, gsFontM, x, y + i * lineH, 2,
                                     scale, col, line[i]);
    }

    gsKit_queue_exec(gsGlobal);
    gsKit_sync_flip(gsGlobal);
}

/* ------------------------------------------------------------------- main */

int main(int argc, char *argv[])
{
    struct padButtonStatus buttons;
    u32 old_pad = 0;
    int view      = VIEW_MENU;
    int active    = g_default_mode;       /* currently applied GS mode        */
    int active_w  = g_sd_width_default;   /* width the GS is applied with     */
    int cursor    = g_default_mode;       /* menu highlight                   */
    int width_idx = g_sd_width_default;   /* width the menu will apply        */
    int pattern   = PATTERN_BARS;
    int level_idx = 0;
    int show_hud  = 1;
    int redraw    = 2;                /* frames left to draw (both buffers) */

    load_pad_modules();
    pad_init();

    g_rom_ver = read_rom_version();

    gsGlobal = gsKit_init_global();
    dmaKit_init(D_CTRL_RELE_OFF, D_CTRL_MFD_OFF, D_CTRL_STS_UNSPEC,
                D_CTRL_STD_OFF, D_CTRL_RCYC_8, 1 << DMA_CHANNEL_GIF);
    dmaKit_chan_init(DMA_CHANNEL_GIF);

    gsFontM = gsKit_init_fontm();
    gsKit_fontm_unpack(gsFontM);

    apply_mode(active, active_w);

    for (;;) {
        u32 pressed = 0;

        if (padRead(0, 0, &buttons) != 0) {
            u32 paddata = 0xffff ^ buttons.btns;  /* btns is active-low */
            pressed = paddata & ~old_pad;          /* rising edges only */
            old_pad = paddata;
        }

        if (view == VIEW_MENU) {
            int page = menu_visible();

            if (pressed & PAD_DOWN) {
                cursor = (cursor + 1) % g_mode_count;
                redraw = 2;
            }
            if (pressed & PAD_UP) {
                cursor = (cursor - 1 + g_mode_count) % g_mode_count;
                redraw = 2;
            }
            if (pressed & PAD_R1) {
                cursor += page;
                if (cursor > g_mode_count - 1) cursor = g_mode_count - 1;
                redraw = 2;
            }
            if (pressed & PAD_L1) {
                cursor -= page;
                if (cursor < 0) cursor = 0;
                redraw = 2;
            }
            /* In the menu the width is only staged, never applied on the spot:
             * the menu is drawn in whatever mode is currently active and we do
             * not want a re-init (and a scaler re-lock) on every keypress. */
            if ((pressed & PAD_RIGHT) && g_modes[cursor].sdtv) {
                width_idx = (width_idx + 1) % g_sd_width_count;
                redraw = 2;
            }
            if ((pressed & PAD_LEFT) && g_modes[cursor].sdtv) {
                width_idx = (width_idx - 1 + g_sd_width_count) % g_sd_width_count;
                redraw = 2;
            }
            if (pressed & PAD_CROSS) {              /* apply selection */
                if (cursor != active || width_idx != active_w) {
                    active   = cursor;
                    active_w = width_idx;
                    apply_mode(active, active_w);
                }
                view = VIEW_PATTERN;
                redraw = 2;
            }
            if (pressed & PAD_TRIANGLE) {           /* blind-recover safe mode */
                active    = g_default_mode;
                active_w  = g_sd_width_default;
                cursor    = active;
                width_idx = active_w;
                apply_mode(active, active_w);
                view = VIEW_PATTERN;
                redraw = 2;
            }
        } else { /* VIEW_PATTERN */
            /* Here Left/Right *do* apply immediately: stepping the dot clock
             * while watching the pattern is the whole point -- you see the
             * scaler re-detect without a round trip through the menu. */
            if ((pressed & (PAD_LEFT | PAD_RIGHT)) && g_modes[active].sdtv) {
                if (pressed & PAD_RIGHT)
                    active_w = (active_w + 1) % g_sd_width_count;
                else
                    active_w = (active_w - 1 + g_sd_width_count) % g_sd_width_count;
                width_idx = active_w;
                apply_mode(active, active_w);
                redraw = 2;
            }
            if (pressed & PAD_SQUARE) {             /* bars <-> 1px grating */
                pattern = (pattern + 1) % PATTERN_COUNT;
                redraw = 2;
            }
            if (pressed & PAD_CROSS) {              /* cycle level preset */
                level_idx = (level_idx + 1) % g_level_count;
                redraw = 2;
            }
            if (pressed & PAD_SELECT) {             /* toggle HUD */
                show_hud = !show_hud;
                redraw = 2;
            }
            if (pressed & (PAD_CIRCLE | PAD_START)) { /* back to menu */
                cursor    = active;
                width_idx = active_w;
                view = VIEW_MENU;
                redraw = 2;
            }
            if (pressed & PAD_TRIANGLE) {           /* blind-recover safe mode */
                if (active != g_default_mode || active_w != g_sd_width_default) {
                    active   = g_default_mode;
                    active_w = g_sd_width_default;
                    apply_mode(active, active_w);
                }
                cursor    = active;
                width_idx = active_w;
                redraw = 2;
            }
        }

        if (redraw > 0) {
            if (view == VIEW_MENU)
                draw_menu(cursor, active, width_idx);
            else
                draw_pattern(active, active_w, pattern, level_idx, show_hud);
            redraw--;
        } else {
            /* Nothing changed: just pace at vsync. Both buffers already hold
             * identical content, so this flip shows no visible change. */
            gsKit_sync_flip(gsGlobal);
        }
    }

    return 0;
}
