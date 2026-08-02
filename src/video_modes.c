#include "video_modes.h"

/* Recommended/required cable for the mode. NOTE: this is a hint, not a probe:
 * the PS2 multi-AV connector carries composite, S-Video, RGB and YPbPr at the
 * same time on different pins, so what actually reaches the scaler depends on
 * the cable you plugged in. The software cannot detect that. */
#define SD_SIGNAL  "any cable"
#define HD_SIGNAL  "component"
#define VGA_SIGNAL "VGA RGBHV"

#define ON  GS_SETTING_ON
#define OFF GS_SETTING_OFF
#define I   GS_INTERLACED
#define NI  GS_NONINTERLACED
#define FRAME GS_FRAME
#define FIELD GS_FIELD
#define SD  1   /* horizontal-width axis applies */
#define FIX 0   /* fixed width                   */

/*
 * Every output the PS2 Graphics Synthesizer can drive, grouped by signal type.
 *
 * 240p / 288p are produced natively by setting the SDTV modes non-interlaced
 * (no PS1 backwards-compatibility needed). 480i/576i use FIELD (gsKit's own
 * working default): with FRAME, gsKit does `MagV--` for interlaced modes, which
 * underflows our MagV to -1 and corrupts the vertical scaling.
 *
 * The four SDTV modes are marked SD: their listed width is only the default,
 * the user picks it at runtime from g_sd_widths (see video_modes.h). All four
 * share the same horizontal timing, so the width axis behaves identically on
 * 240p and 480i -- only the vertical scan differs.
 *
 * HD (480p..1080i) is YPbPr-only out of the multi-AV connector.
 * 1080i does not fit VRAM at 32-bit, so it is a single 1920x540 field at 16-bit.
 *
 * VGA/VESA modes are RGBHV; they need a display/scaler input that accepts
 * separate H/V sync (e.g. the RetroTink 4K analog port via the proper cable).
 */
const VideoMode g_modes[] = {
    /* --- SDTV ------------------------------------------------------------ */
    { "240p (NTSC)", SD_SIGNAL, GS_MODE_NTSC, NI, FRAME,  640, 224, GS_PSM_CT32, ON, SD },
    { "288p (PAL)",  SD_SIGNAL, GS_MODE_PAL,  NI, FRAME,  640, 256, GS_PSM_CT32, ON, SD },
    { "480i (NTSC)", SD_SIGNAL, GS_MODE_NTSC, I,  FIELD,  640, 448, GS_PSM_CT32, ON, SD },
    { "576i (PAL)",  SD_SIGNAL, GS_MODE_PAL,  I,  FIELD,  640, 512, GS_PSM_CT32, ON, SD },

    /* --- HD / DTV (component) -------------------------------------------
     * No width axis here: the RT4K master-sample-rate chart only covers the
     * PS2's SDTV family, and no game varies horizontal resolution at 480p+. */
    { "480p",            HD_SIGNAL, GS_MODE_DTV_480P,  NI, FRAME,  640,  480, GS_PSM_CT32, ON,  FIX },
    { "576p",            HD_SIGNAL, GS_MODE_DTV_576P,  NI, FRAME,  640,  576, GS_PSM_CT32, ON,  FIX },
    { "720p",            HD_SIGNAL, GS_MODE_DTV_720P,  NI, FRAME, 1280,  720, GS_PSM_CT32, OFF, FIX },
    { "1080i (16-bit)",  HD_SIGNAL, GS_MODE_DTV_1080I, I,  FIELD, 1920,  540, GS_PSM_CT16, OFF, FIX },

    /* --- VGA / VESA (RGBHV) --------------------------------------------- */
    { "VGA 640x480 60Hz",   VGA_SIGNAL, GS_MODE_VGA_640_60,  NI, FRAME,  640,  480, GS_PSM_CT32, ON,  FIX },
    { "VGA 640x480 72Hz",   VGA_SIGNAL, GS_MODE_VGA_640_72,  NI, FRAME,  640,  480, GS_PSM_CT32, ON,  FIX },
    { "VGA 640x480 75Hz",   VGA_SIGNAL, GS_MODE_VGA_640_75,  NI, FRAME,  640,  480, GS_PSM_CT32, ON,  FIX },
    { "VGA 640x480 85Hz",   VGA_SIGNAL, GS_MODE_VGA_640_85,  NI, FRAME,  640,  480, GS_PSM_CT32, ON,  FIX },
    { "VGA 800x600 56Hz",   VGA_SIGNAL, GS_MODE_VGA_800_56,  NI, FRAME,  800,  600, GS_PSM_CT32, OFF, FIX },
    { "VGA 800x600 60Hz",   VGA_SIGNAL, GS_MODE_VGA_800_60,  NI, FRAME,  800,  600, GS_PSM_CT32, OFF, FIX },
    { "VGA 800x600 72Hz",   VGA_SIGNAL, GS_MODE_VGA_800_72,  NI, FRAME,  800,  600, GS_PSM_CT32, OFF, FIX },
    { "VGA 800x600 75Hz",   VGA_SIGNAL, GS_MODE_VGA_800_75,  NI, FRAME,  800,  600, GS_PSM_CT32, OFF, FIX },
    { "VGA 800x600 85Hz",   VGA_SIGNAL, GS_MODE_VGA_800_85,  NI, FRAME,  800,  600, GS_PSM_CT32, OFF, FIX },
    { "VGA 1024x768 60Hz",  VGA_SIGNAL, GS_MODE_VGA_1024_60, NI, FRAME, 1024,  768, GS_PSM_CT32, OFF, FIX },
    { "VGA 1024x768 70Hz",  VGA_SIGNAL, GS_MODE_VGA_1024_70, NI, FRAME, 1024,  768, GS_PSM_CT32, OFF, FIX },
    { "VGA 1024x768 75Hz",  VGA_SIGNAL, GS_MODE_VGA_1024_75, NI, FRAME, 1024,  768, GS_PSM_CT32, OFF, FIX },
    { "VGA 1024x768 85Hz",  VGA_SIGNAL, GS_MODE_VGA_1024_85, NI, FRAME, 1024,  768, GS_PSM_CT32, OFF, FIX },
    { "VGA 1280x1024 60Hz (16-bit)", VGA_SIGNAL, GS_MODE_VGA_1280_60, NI, FRAME, 1280, 1024, GS_PSM_CT16, OFF, FIX },
    { "VGA 1280x1024 75Hz (16-bit)", VGA_SIGNAL, GS_MODE_VGA_1280_75, NI, FRAME, 1280, 1024, GS_PSM_CT16, OFF, FIX },
};

const int g_mode_count = sizeof(g_modes) / sizeof(g_modes[0]);

/* NTSC 480i: works on virtually any display via composite. */
const int g_default_mode = 2;

/* The five PS2 SDTV dot clocks, widest first. See the long comment in
 * video_modes.h for where these numbers come from. */
const SdtvWidth g_sd_widths[] = {
    { 640,  4, 2560 },
    { 512,  5, 2560 },
    { 384,  7, 2688 },
    { 320,  8, 2560 },
    { 256, 10, 2560 },
};

const int g_sd_width_count   = sizeof(g_sd_widths) / sizeof(g_sd_widths[0]);
const int g_sd_width_default = 0;   /* 640 */

int sdtv_master_rate(int mode)
{
    /* PS2 SDTV master sample rate == VCK == 54 MHz spread over one line:
     * 3432 samples in NTSC (63.5556 us), 3456 in PAL (64 us). */
    return (mode == GS_MODE_PAL) ? 3456 : 3432;
}

int sdtv_samples_x10(int mode, int factor)
{
    int master = sdtv_master_rate(mode);

    return (master * 10 + factor / 2) / factor;   /* rounded tenths */
}
