#pragma once
// Shared GFx Microkernel Protocol between in-process CAVE_B04 stub and external ViceHUD-Native.elf
// GTA VI PPSA38500 01.002.001 (base 0x400000, no ASLR)

#include <stdint.h>

#define VH_CAVE_B04_ADDR  0x050c6f00ULL // 4,832 B RX code cave (100% code in v0.6.0)
#define VH_MBOX_ADDR      0x0e4d8000ULL // 16 KiB RW mailbox in BSS_MODLOADER_ARENA tail (0x0e4d8000..0x0e4dc000)
#define VH_STATE_ADDR     0x0e4dc000ULL // 16 KiB RW internal GFx handle + anim state (0x0e4dc000..0x0e4e0000)
#define VH_OLD_MBOX_ADDR  0x0628fd40ULL // Legacy v0.5.3 CAVE_A13 mailbox (for seamless hot-upgrade)

#define VH_MBOX_MAGIC     0x56484D424F583038ULL // "VHMBOX08" (v0.14.0: 17 text slots / 16 rects / 640 B HTML)
#define VH_MBOX_MAGIC_V7  0x56484D424F583037ULL // "VHMBOX07" (v0.13.0 legacy magic for seamless hot-upgrade)
#define VH_MBOX_MAGIC_V6  0x56484D424F583036ULL // "VHMBOX06" (v0.12.x legacy magic for unclean hot-upgrade recovery)
#define VH_STATE_MAGIC    0x5648535441543130ULL // "VHSTAT10" (v0.14.0: 17 text slots / 16 rects)

#define VH_MAX_RECTS       16
#define VH_MAX_TEXTS       17
#define VH_MENU_RECT_FOCUS_BG   12 // Menu full-row focus highlight plate (#17424B), above panel rect 1 & behind row text
#define VH_MENU_RECT_FOCUS_BAR  13 // Menu left cyan focus accent bar (#56E1D4), above rect 12
#define VH_MENU_RECT_HDR_DIV    14 // Menu header bottom subtle divider (#243447)
#define VH_MENU_RECT_SCROLL_THB 15 // Menu scrollbar cyan thumb (#56E1D4), above rect 6 track
#define VH_LYRIC_SLOT_MIN  3  // Slots 3..7 are children of lyric_clip Sprite (5-row recycled pool)
#define VH_LYRIC_SLOT_MAX  7
#define VH_BANNER_SLOT     8  // Song / Artist / Station banner slot (child of root, with shadow)
#define VH_BILINGUAL_SLOT  12 // Dedicated 4K standalone dialogue bar slot 0 (child of root; never borrowed by menu)
#define VH_BILINGUAL_SLOT2 13 // Dedicated 4K standalone dialogue bar slot 1 (child of root; never borrowed by menu)
#define VH_PILL_SLOT       14 // Menu-only preview of police tactical pill (rect 10 bg, rect 11 bar)
#define VH_MENU_ROW_SLOT3  15 // Menu-only row block 3 (rows 7..8)
#define VH_MENU_ROW_SLOT4  16 // Menu-only row block 4 (rows 9..10)
#define VH_HTML_CAP        640

// Text slot flags
#define VH_TF_VISIBLE       (1u << 0)
#define VH_TF_SHADOW        (1u << 1) // render synced drop-shadow TextField
#define VH_TF_HUG_STRIP     (1u << 2) // auto-hug bg_rect_idx & bar_rect_idx to measured_w/h (police strips)
#define VH_TF_FADE_HIDE     (1u << 3) // auto-hide once animation ends at alpha <= 0.01
#define VH_TF_FROM_EXPLICIT (1u << 4) // on new anim_seq, start from (from_x, from_y, from_alpha) instead of live cur
#define VH_TF_BG_TIGHT      (1u << 6) // centered 4K standalone dialogue bar backdrop: tighter vertical padding, centered horizontally

// Rect slot flags
#define VH_RF_VISIBLE       (1u << 0)
#define VH_RF_OWNED_BY_TEXT (1u << 1) // managed automatically by a VH_TF_HUG_STRIP text slot
#define VH_RF_FADE_HIDE     (1u << 2)
#define VH_RF_FROM_EXPLICIT (1u << 3)

typedef struct VhRectSlot {
    uint32_t flags;
    uint32_t rgb;
    uint32_t anim_seq;
    uint32_t anim_dur_ms;
    float x;
    float y;
    float w;
    float h;
    float alpha;
    float from_x;
    float from_y;
    float from_alpha;
} VhRectSlot; // 48 bytes

typedef struct VhTextSlot {
    uint32_t flags;
    uint32_t html_seq;
    uint32_t anim_seq;
    uint32_t anim_dur_ms;
    uint32_t measured_seq; // written by microkernel when html_seq is measured
    int16_t  bg_rect_idx;  // -1 if none
    int16_t  bar_rect_idx; // -1 if none
    float x;
    float y;
    float w;
    float alpha;
    float from_x;
    float from_y;
    float from_alpha;
    float shadow_dx;
    float shadow_dy;
    float shadow_alpha_mul;
    float measured_w;      // written by microkernel
    float measured_h;      // written by microkernel
    float bg_alpha;        // used when VH_TF_HUG_STRIP is set
    float bar_alpha;       // used when VH_TF_HUG_STRIP is set
    uint32_t bar_rgb;      // used when VH_TF_HUG_STRIP is set
    uint32_t pad0;
    char html[VH_HTML_CAP];
} VhTextSlot; // 88 + 448 = 536 bytes

typedef struct VhMailbox {
    volatile uint64_t magic;          // +0x00 VH_MBOX_MAGIC
    volatile uint64_t hud_obj;        // +0x08 target HUD movie wrapper object
    volatile uint64_t orig_acq;       // +0x10 original [0x0a6caff0] fn ptr to chain to
    volatile uint32_t revision;       // +0x18 bumped by external payload on updates
    volatile uint32_t applied_rev;    // +0x1c written by microkernel after applying revision
    volatile uint32_t ticks;          // +0x20 incremented on every hud_obj acquire
    volatile uint32_t init_ok;        // +0x24 1 once GFx widgets created
    volatile uint32_t master_visible; // +0x28 global visibility gate (0 = hide all panels)
    volatile uint32_t embed_fonts;    // +0x2c 1 = embedFonts true
    volatile uint32_t clip_seq;       // +0x30 bumped when lyric_clip geometry changes
    volatile uint32_t pad0;           // +0x34
    volatile float clip_x;            // +0x38 lyric_clip Sprite X
    volatile float clip_y;            // +0x3c lyric_clip Sprite Y
    volatile float clip_w;            // +0x40 lyric_clip scrollRect W
    volatile float clip_h;            // +0x44 lyric_clip scrollRect H
    VhRectSlot rects[VH_MAX_RECTS];   // +0x48 (768 bytes = 16 * 48)
    VhTextSlot texts[VH_MAX_TEXTS];   // +0x348 (12,376 bytes = 17 * 728)
} VhMailbox; // 13,216 bytes (fits cleanly below VH_PAD_MBOX_OFFSET = 14,336 B, 1,120 B free)

#ifdef __cplusplus
static_assert(sizeof(VhTextSlot) == 728, "VhTextSlot layout mismatch");
static_assert(sizeof(VhMailbox) <= 0x3800u, "VhMailbox exceeds VH_PAD_MBOX_OFFSET (0x3800)");
#else
_Static_assert(sizeof(VhTextSlot) == 728, "VhTextSlot layout mismatch");
_Static_assert(sizeof(VhMailbox) <= 0x3800u, "VhMailbox exceeds VH_PAD_MBOX_OFFSET (0x3800)");
#endif

// Shared Gamepad Hook Mailbox inside unused tail of card_mbox_addr (+0x3800, 64 bytes)
// Code lives in unused 320 B RX gap inside CAVE_SUB (+0x2c0..+0x3ff).
#define VH_PAD_STUB_OFFSET        0x2c0ULL
#define VH_PAD_MBOX_OFFSET        0x3800ULL
#define VH_PAD_MBOX_OFFSET_LEGACY 0x2000ULL // v0.12.x VHMBOX06 pad mailbox offset for safe unclean hot-upgrade recovery
#define VH_PAD_MAGIC              0x5648504144313030ULL // "VHPAD100"

// Standard PS5 DualSense ScePadData.buttons bitmasks (+0x00)
#define VH_BTN_L3          0x00000002u
#define VH_BTN_R3          0x00000004u
#define VH_BTN_OPTIONS     0x00000008u
#define VH_BTN_UP          0x00000010u
#define VH_BTN_RIGHT       0x00000020u
#define VH_BTN_DOWN        0x00000040u
#define VH_BTN_LEFT        0x00000080u
#define VH_BTN_DPAD        (VH_BTN_UP | VH_BTN_RIGHT | VH_BTN_DOWN | VH_BTN_LEFT)
#define VH_BTN_L2          0x00000100u
#define VH_BTN_R2          0x00000200u
#define VH_BTN_L1          0x00000400u
#define VH_BTN_R1          0x00000800u
#define VH_BTN_TRIANGLE    0x00001000u
#define VH_BTN_CIRCLE      0x00002000u
#define VH_BTN_CROSS       0x00004000u
#define VH_BTN_SQUARE      0x00008000u
#define VH_BTN_TOUCHPAD    0x00100000u
#define VH_BTN_INTERCEPTED 0x80000000u

typedef struct VhPadMailbox {
    volatile uint64_t magic;         // +0x00 VH_PAD_MAGIC
    volatile uint64_t orig_fn;       // +0x08 scePadReadState@PLT (or chained hook)
    volatile uint32_t buttons;       // +0x10 raw ScePadData.buttons
    volatile uint32_t pad_ticks;     // +0x14 incremented every ioPad::Update() call
    volatile uint32_t hb_pad_ticks;  // +0x18 echoed by external payload while suppressing
    volatile uint32_t suppress_mask; // +0x1c bits cleared from ScePadData.buttons when watchdog alive
    volatile uint32_t connected;     // +0x20 ScePadData.connected (0/1)
    volatile uint32_t enabled;       // +0x24 1=active, 0=pure passthrough
    volatile uint32_t touch_info;    // +0x28 bits[0..7]=touchNum (0..2), bits[8..15]=touch[0].id
    volatile uint32_t touch_xy;      // +0x2c bits[0..15]=touch[0].x (0..1919), bits[16..31]=touch[0].y (0..1079)
    volatile uint32_t reserved[4];   // +0x30..+0x3f
} VhPadMailbox; // 64 bytes
