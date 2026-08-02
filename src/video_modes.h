#ifndef VIDEO_MODES_H
#define VIDEO_MODES_H

#include <gsKit.h>

/*
 * One selectable output mode for the GS CRTC.
 *
 * width/height are the *framebuffer* dimensions we render into. For solid
 * colour bars the exact vertical resolution is irrelevant (the bars are full
 * height), so interlaced modes that would normally flicker are rendered as a
 * single static field where convenient.
 *
 * psm:  GS_PSM_CT32 keeps true 8-bit-per-channel output (required for accurate
 *       gain calibration). A couple of very large modes do not fit in the 4 MB
 *       of GS VRAM at 32-bit and fall back to GS_PSM_CT16 (5 bits/channel ->
 *       peak white ~248, NOT 255). Those are flagged in their name.
 * dbuf: double buffering. Disabled for modes too large to hold two 32-bit
 *       buffers; harmless for a static image.
 * sdtv: the mode is GS_MODE_NTSC/GS_MODE_PAL, so the horizontal-width axis
 *       below applies to it and `width` is only the fallback default.
 */
typedef struct {
    const char *name;    /* short label shown in the menu/HUD       */
    const char *signal;  /* required-cable hint (NOT a detected signal) */
    s16  mode;           /* GS_MODE_*                               */
    s16  interlace;      /* GS_INTERLACED / GS_NONINTERLACED        */
    s16  field;          /* GS_FIELD / GS_FRAME                     */
    int  width;
    int  height;
    int  psm;            /* GS_PSM_CT32 / GS_PSM_CT16               */
    u8   dbuf;           /* GS_SETTING_ON / GS_SETTING_OFF          */
    u8   sdtv;           /* 1 -> horizontal-width axis applies      */
} VideoMode;

extern const VideoMode g_modes[];
extern const int g_mode_count;

/* Index of the default mode picked at boot (the most universally displayable
 * one: NTSC 480i over composite). */
extern const int g_default_mode;

/*
 * ---------------------------------------------------------------------------
 * SDTV horizontal-width axis
 * ---------------------------------------------------------------------------
 *
 * In GS_MODE_NTSC/GS_MODE_PAL the PCRTC video clock (VCK) is 54 MHz and the
 * nominal display window is 2880 VCK units (gsKit's own table). The dot clock
 * -- the rate at which distinct pixels actually leave the console -- is
 *
 *     dot clock = VCK / (MAGH + 1)
 *
 * so the framebuffer width picks the dot clock, NOT the line timing: 240p,
 * 288p, 480i and 576i all share the same 15.734/15.625 kHz line and only
 * differ vertically. Changing width changes what a sampling scaler must do.
 *
 * MAGH+1 is exactly what the RetroTINK-4K calls the "Decimation Factor", and
 * these five widths are precisely the PS2 rows of its Master Sample Rate chart
 * (ADC Sample Rate 3432 for NTSC, 3456 for PAL):
 *
 *   width  factor  dot clock   samples/line NTSC   samples/line PAL
 *     640     4     13.500 MHz      858.0              864.0
 *     512     5     10.800 MHz      686.4              691.2
 *     384     7      7.714 MHz      490.3              493.7
 *     320     8      6.750 MHz      429.0              432.0
 *     256    10      5.400 MHz      343.2              345.6
 *
 * `dw` is the display width in VCK units; factor*width, kept explicit because
 * 384 is the odd one out (2688 units instead of 2560), which is why its factor
 * is 7 rather than 6.
 *
 * NOTE: gsKit derives MagH itself as `DW / Width - 1` with integer division,
 * which lands on the right factor for 640/512/384 but NOT for 320 (it picks 9)
 * or 256 (it picks 11) -- dot clocks that no PS2 game produces and that are
 * absent from the RT4K chart. We therefore override MagH/DW/StartX after
 * gsKit_init_screen() for every width, so the result never depends on that
 * truncation.
 */
typedef struct {
    int width;   /* framebuffer width in pixels                       */
    int factor;  /* MAGH + 1 == RetroTINK-4K "Decimation Factor"      */
    int dw;      /* display area width in VCK units (factor * width)  */
} SdtvWidth;

extern const SdtvWidth g_sd_widths[];
extern const int g_sd_width_count;
extern const int g_sd_width_default;   /* index of the 640-wide entry */

/* The PS2 SDTV master sample rate for this signal: 3432 (NTSC) or 3456 (PAL).
 * This is the value to enter as "ADC Sample Rate" on a RetroTINK-4K. */
int sdtv_master_rate(int mode);

/* Total samples per line a scaler locked to the master rate should report for
 * this decimation factor, in tenths (8640 == 864.0). Integer-only so we never
 * need float formatting in printf. */
int sdtv_samples_x10(int mode, int factor);

#endif /* VIDEO_MODES_H */
