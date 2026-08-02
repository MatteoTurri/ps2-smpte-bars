#ifndef SMPTE_H
#define SMPTE_H

#include <gsKit.h>

/*
 * A black/white level pair. SMPTE "100%" bars use full-saturation primaries,
 * so each of the 7 bars is just R/G/B switched between "peak" and "floor".
 *
 *  - Full 0-255   : PC / full range. True peak white = 255.
 *  - Studio 16-235: limited range as broadcast gear expects.
 *  - 240pTS 16-255: matches the 240p Test Suite note (black floor at 16,
 *                   colour peak at 255).
 *
 * Toggle between them to verify your RetroTink 4K gain across the range.
 */
typedef struct {
    const char *name;
    int peak;   /* 0-255 */
    int floor;  /* 0-255 */
} LevelPreset;

extern const LevelPreset g_levels[];
extern const int g_level_count;

/*
 * Test patterns.
 *
 * BARS measures *levels*: seven flat full-height fields, ideal for setting
 * per-channel gain, useless for anything to do with sampling.
 *
 * GRATING measures *sampling*: alternating one-pixel-wide vertical columns,
 * i.e. the highest horizontal frequency the current dot clock can carry. It is
 * the pattern to use when checking that a scaler has locked onto the right
 * sample rate and sampling phase -- a correct lock renders crisp alternating
 * lines, a wrong decimation factor or phase collapses them into moire, beating
 * or flat grey. Flat bars give a sample-rate detector almost no horizontal
 * transitions to work with, so they cannot tell a good lock from a bad one.
 */
enum {
    PATTERN_BARS = 0,
    PATTERN_GRATING,
    PATTERN_COUNT
};

const char *pattern_name(int pattern);

/* Draw the pattern over the whole active framebuffer.
 * The caller must already have cleared the screen to lvl->floor: GRATING only
 * paints its "on" columns and relies on that background for the "off" ones. */
void pattern_draw(GSGLOBAL *gsGlobal, int pattern, const LevelPreset *lvl);

#endif /* SMPTE_H */
