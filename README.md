# PS2 Video Test Patterns

A test pattern generator for the PlayStation 2, built to **set up a RetroTink 4K**
(or any scaler / video processor) against a known reference at *every* output
the PS2 Graphics Synthesizer can produce.

Two patterns, because they answer different questions:

- **100% SMPTE color bars** — levels and per-channel gain. The 7 full-intensity
  vertical bars (white, yellow, cyan, green, magenta, red, blue) are the same
  reference used by the
  [240p Test Suite](https://github.com/ArtemioUrbina/240pTestSuite) in its 100%
  variant.
- **1-pixel vertical grating** — horizontal sample rate and sampling phase. See
  [Horizontal sample rate](#horizontal-sample-rate-sdtv).

## Supported resolutions

Selectable at runtime from a menu (see *Controls*):

| Group | Modes | Required output |
|---|---|---|
| SDTV | 240p, 288p, 480i, 576i — each at 640/512/384/320/256 wide | Composite / S-Video / RGB / Component |
| HD/DTV | 480p, 576p, 720p, 1080i | **Component (YPbPr)** |
| VGA/VESA | 640×480, 800×600, 1024×768 (60–85 Hz), 1280×1024 (60/75 Hz) | **VGA RGBHV** |

Notes:
- **240p / 288p** are produced natively by setting the SDTV modes
  non-interlaced — no PS1 backwards-compatibility needed.
- **HD modes are YPbPr-only** out of the multi-AV connector.
- **VGA modes** are RGBHV (separate H/V sync): they need a suitable cable and an
  input that accepts them (e.g. the RetroTink 4K analog port).

**576p on older consoles:** native 576p (`SetGsCrt` mode `0x53`) was only added
to the PS2 BIOS in ROM v1.80. On earlier consoles (most fat models, e.g.
SCPH-30000/50000) the BIOS sets no valid 576p timing, so the GS produces no
vsync and the mode would hang. This program reads the ROM version at boot and,
when it is older than 1.80, programs the GS PCRTC timing registers directly
(the values used by GS Mode Selector) so 576p works anyway. Consoles with ROM
≥ 1.80 use the native path unchanged. A bounded vsync wait is also in place as a
safety net, so a non-syncing mode can never hard-lock the console — Triangle
always recovers.

The cable tag shown in the HUD (`any cable` / `component` / `VGA RGBHV`) is a
**hint for which cable you need**, not a detected signal — the PS2 emits
composite/S-Video/RGB/YPbPr simultaneously and cannot know which one you plugged
in.

### Color precision (matters for calibration)

Almost every mode uses a **32-bit framebuffer (8 bits/channel)**, so peak white
is exactly **255** and the levels are accurate.

Two modes do not fit in the GS's 4 MB of VRAM at 32-bit and fall back to
**16-bit (5 bits/channel)** — peak white becomes ~248, not 255. They are tagged
`(16-bit)` in the menu:

- `1080i` (rendered as a single 1920×540 field)
- `VGA 1280×1024`

For fine gain calibration prefer the other modes; these two are still useful for
checking sync/geometry.

## Horizontal sample rate (SDTV)

In `GS_MODE_NTSC` / `GS_MODE_PAL` the PCRTC video clock is **54 MHz** and the
dot clock — the rate at which distinct pixels actually leave the console — is
`54 MHz / (MAGH+1)`. The framebuffer width picks the dot clock; the line timing
never changes. So **240p, 288p, 480i and 576i all behave identically
horizontally** and differ only in vertical scan.

`MAGH+1` is exactly what the RetroTink 4K calls the **Decimation Factor**, and
these five widths are precisely the PS2 rows of its Master Sample Rate chart:

| Width | Decimation factor | Dot clock | Samples/line NTSC | Samples/line PAL |
|---|---|---|---|---|
| 640 | 4 | 13.500 MHz | 858.0 | 864.0 |
| 512 | 5 | 10.800 MHz | 686.4 | 691.2 |
| 384 | 7 | 7.714 MHz | 490.3 | 493.7 |
| 320 | 8 | 6.750 MHz | 429.0 | 432.0 |
| 256 | 10 | 5.400 MHz | 343.2 | 345.6 |

Set the scaler's **ADC Sample Rate** to **3432** (NTSC) or **3456** (PAL) and
step through the widths with ◀ / ▶ to see how its detection behaves on each. The
HUD shows the expected value so you can compare it directly with what the scaler
reports.

**Use the grating, not the bars, for this.** Seven flat color fields give a
sample-rate detector almost no horizontal transitions to lock onto, so they
cannot distinguish a correct lock from a wrong one. The 1-pixel grating is the
highest frequency the current dot clock can carry: a correct decimation factor
and phase render crisp alternating lines, a wrong one collapses them into
moiré, beating or flat grey. Press **Select** to hide the HUD first — it sits on
top of the pattern.

All widths keep the same on-screen position and width (2560 VCK units), so
stepping through them does not shift the picture. The exception is **384**,
whose window is 2688 units — genuinely ~1.2 µs wider on each side, which is why
its factor is 7 rather than 6.

`gsKit` derives `MagH` itself as `DW / Width - 1`; that lands on the right
factor for 640/512/384 but picks 9 for 320 and 11 for 256 — dot clocks no PS2
game produces. This program therefore programs `MagH`/`DW`/`StartX` explicitly
for every width via `gsKit_set_display_offset()`.

## Controls

It boots into a **menu** listing every resolution; pick one to show the pattern.

**Menu**

| Button | Action |
|---|---|
| D-Pad ▲ / ▼ | Move selection |
| D-Pad ◀ / ▶ | Change SDTV width (staged — applied on ✕) |
| L1 / R1 | Page up / down |
| ✕ (Cross) | Apply selected resolution → pattern |
| △ (Triangle) | Jump to the safe **480i NTSC / 640** mode (blind recovery) |

**Pattern**

| Button | Action |
|---|---|
| D-Pad ◀ / ▶ | Change SDTV width **live** (applied immediately) |
| □ (Square) | Switch pattern: SMPTE bars ↔ 1px grating |
| ✕ (Cross) | Cycle level preset |
| Select | Show/hide the text HUD |
| ○ (Circle) / Start | Back to the menu |
| △ (Triangle) | Jump back to the safe **480i NTSC / 640** mode (blind recovery) |

The width is a single global setting shared by all four SDTV modes: switching
from 480i to 576i keeps the width you picked.

### Level presets

| Preset | Floor (black) | Peak (white / primaries) |
|---|---|---|
| Full 0-255 | 0 | 255 |
| Studio 16-235 | 16 | 235 |
| 240pTS 16-255 | 16 | 255 |

The HUD in the top-left shows the current mode and signal type, the sampling
summary (width, ADC sample rate, decimation factor, expected samples/line), and
the active preset and pattern. Hide it with **Select** for a clean measurement.

At 384 pixels wide and below, the text stops shrinking with the framebuffer: a
40-column line would be 7 pixels tall there, so the glyph cell holds a 10-pixel
floor and the HUD, the menu rows and the bottom hint switch to shorter wordings
(`256w dec10 343.2spl`, truncated mode names) to fit the columns that are left.
It is visibly blocky at 256 — the mode has that few pixels to draw it with — but
it stays readable.

> If you switch to a mode your display/scaler can't sync and lose the picture,
> press **△** to return to 480i NTSC.

## Build

Only **Docker** is required (uses the official `ps2dev/ps2dev` image, nothing to
install on the host):

```sh
./build.sh          # produces smpte-bars.elf
./build.sh clean    # cleanup
```

Alternatively, with the ps2dev toolchain installed natively (`$PS2SDK` and
`$GSKIT` exported):

```sh
make
```

## Running

- **Emulator:** load `smpte-bars.elf` in [PCSX2](https://pcsx2.net/) (handy for
  development; real calibration must be done on actual hardware).
- **Real hardware:** launch the `.elf` via uLaunchELF (USB/MC), PS2Link/ps2client
  over the network, or an equivalent loader.

## Layout

```
src/
  main.c          # GS/DMA/pad init, input loop, rendering
  video_modes.c   # table of every GS output mode + the SDTV width axis
  smpte.c         # test patterns (bars, grating) + level presets
Makefile          # EE build (PS2SDK + gsKit)
build.sh          # Docker wrapper for reproducible builds
```

## License

MIT — see [LICENSE](LICENSE).
