// tests/test_ui_fui_ppt_layout.c — verifies the static layout rectangles of
// the FUI home view fit inside the 240x320 panel and never overlap, plus the
// pure text/colour vocabularies and label pixel budgets. No LVGL calls.
#include <assert.h>
#include <stdio.h>
#include <string.h>

#include "../main/ui_fui_ppt.h"

/* Label pixel budgets use the rounded-up Kode Mono advance widths from
 * ui_fui_ppt.h (regular_11 6.625, bold_13 7.8125, bold_15 9.0, bold_21
 * 12.625, bold_32 19.1875 px). */
#define W_REGULAR_11 UI_FUI_PPT_ADV_REGULAR_11
#define W_BOLD_13    UI_FUI_PPT_ADV_BOLD_13
#define W_BOLD_15    UI_FUI_PPT_ADV_BOLD_15
#define W_BOLD_21    UI_FUI_PPT_ADV_BOLD_21
#define W_BOLD_32    UI_FUI_PPT_ADV_BOLD_32

static void within(int x, int y, int w, int h, const char *name) {
    assert(x >= 0);
    assert(y >= 0);
    assert(x + w <= 240);
    assert(y + h <= 320);
    assert(w > 0 && h > 0);
    (void)name;
}

static void no_overlap(const ui_fui_ppt_layout_rect_t *a,
                       const ui_fui_ppt_layout_rect_t *b,
                       const char *an, const char *bn) {
    int ax2 = a->x + a->w;
    int ay2 = a->y + a->h;
    int bx2 = b->x + b->w;
    int by2 = b->y + b->h;
    bool overlap = (a->x < bx2) && (ax2 > b->x) &&
                   (a->y < by2) && (ay2 > b->y);
    assert(!overlap);
    (void)an; (void)bn;
}

static void inside(const ui_fui_ppt_layout_rect_t *child,
                   const ui_fui_ppt_layout_rect_t *parent,
                   const char *name) {
    assert(child->x >= parent->x);
    assert(child->y >= parent->y);
    assert(child->x + child->w <= parent->x + parent->w);
    assert(child->y + child->h <= parent->y + parent->h);
    (void)name;
}

int main(void) {
    ui_fui_ppt_layout_t l = ui_fui_ppt_home_layout();

    /* screen bands */
    within(l.top_bar.x, l.top_bar.y, l.top_bar.w, l.top_bar.h, "top_bar");
    within(l.accent_line.x, l.accent_line.y, l.accent_line.w,
           l.accent_line.h, "accent_line");
    within(l.main_panel.x, l.main_panel.y, l.main_panel.w, l.main_panel.h,
           "main_panel");
    within(l.link_panel.x, l.link_panel.y, l.link_panel.w, l.link_panel.h,
           "link_panel");
    within(l.hint_bar.x, l.hint_bar.y, l.hint_bar.w, l.hint_bar.h,
           "hint_bar");

    /* bands stack top-to-bottom with no overlap or gap regression */
    assert(l.accent_line.y >= l.top_bar.y + l.top_bar.h);
    assert(l.main_panel.y >= l.accent_line.y + l.accent_line.h);
    assert(l.link_panel.y >= l.main_panel.y + l.main_panel.h);
    assert(l.hint_bar.y >= l.link_panel.y + l.link_panel.h);
    no_overlap(&l.top_bar, &l.main_panel, "top_bar", "main_panel");
    no_overlap(&l.main_panel, &l.link_panel, "main_panel", "link_panel");
    no_overlap(&l.link_panel, &l.hint_bar, "link_panel", "hint_bar");

    /* top bar budget: the "PPT CTRL" title (bold_15) starts at x=48 and must
     * stop before the battery separator at x=139-7=132; the percentage box is
     * 30 px wide at x=139; the 5 battery segments end at x=232. */
    assert(48 + 8 * W_BOLD_15 <= 132);
    assert(139 + 4 * W_REGULAR_11 <= 175); /* "100%" fits its 30 px box */
    assert(175 + 5 * 9 + 4 * 3 <= 240);    /* segments stay on screen */

    /* main panel internals: timer (hero) flanked by arrows, action line, and
     * the outlined state chip; everything stays inside the panel and
     * disjoint. The numbered header and its two-tone rule were removed. */
    ui_fui_ppt_main_layout_t mi = ui_fui_ppt_main_layout();
    inside(&mi.timer,       &l.main_panel, "timer");
    inside(&mi.prev_arrow,  &l.main_panel, "prev_arrow");
    inside(&mi.next_arrow,  &l.main_panel, "next_arrow");
    inside(&mi.action,      &l.main_panel, "action");
    inside(&mi.state_chip,  &l.main_panel, "state_chip");

    no_overlap(&mi.prev_arrow,  &mi.timer,       "prev_arrow", "timer");
    no_overlap(&mi.next_arrow,  &mi.timer,       "next_arrow", "timer");
    no_overlap(&mi.prev_arrow,  &mi.next_arrow,  "prev_arrow", "next_arrow");
    no_overlap(&mi.timer,       &mi.action,      "timer", "action");
    no_overlap(&mi.action,      &mi.state_chip,  "action", "state_chip");
    no_overlap(&mi.prev_arrow,  &mi.action,      "prev_arrow", "action");
    no_overlap(&mi.next_arrow,  &mi.action,      "next_arrow", "action");

    /* timer must fit "HH:MM:SS" at bold_32 (8 glyphs); the 32 px chevrons
     * must fit their 20 px boxes */
    assert(mi.timer.w >= 8 * W_BOLD_32);
    assert(mi.prev_arrow.w >= W_BOLD_32);
    assert(mi.next_arrow.w >= W_BOLD_32);
    assert(mi.prev_arrow.h >= 37 && mi.next_arrow.h >= 37);

    /* state chip must fit the longest state word ("HOLD DOWN", 9 glyphs at
     * bold_13) with horizontal breathing room */
    assert(mi.state_chip.w >= 9 * W_BOLD_13);
    assert(mi.state_chip.x > l.main_panel.x &&
           mi.state_chip.x + mi.state_chip.w <
               l.main_panel.x + l.main_panel.w);

    /* every action string fits the action box at bold_21 */
    for (int a = UI_FUI_PPT_ACTION_READY; a <= UI_FUI_PPT_ACTION_OK_TO_PAIR; ++a) {
        const char *txt = ui_fui_ppt_action_text((ui_fui_ppt_action_t)a);
        assert(txt != NULL && txt[0] != '\0');
        assert((int)strlen(txt) * W_BOLD_21 <= mi.action.w);
    }

    /* link panel: one compact row — dot + link word on the left, signal
     * quality on the right. All inside the 224x40 panel and disjoint. */
    ui_fui_ppt_link_layout_t li = ui_fui_ppt_link_layout();
    inside(&li.status_dot,   &l.link_panel, "status_dot");
    inside(&li.status_value, &l.link_panel, "status_value");
    inside(&li.signal_label, &l.link_panel, "signal_label");
    inside(&li.signal_value, &l.link_panel, "signal_value");

    no_overlap(&li.status_dot,   &li.status_value,  "status_dot", "status_value");
    no_overlap(&li.status_value, &li.signal_label,  "status_value", "signal_label");
    no_overlap(&li.signal_label, &li.signal_value,  "signal_label", "signal_value");

    /* status value must fit the longest link word ("CONNECTED", 9 glyphs at
     * bold_13); "SIGNAL" (6 glyphs at regular_11) fits its label box and the
     * quality word ("MEDIUM"/"STRONG", 6 glyphs at bold_13) fits its box;
     * all four quality words are covered. */
    assert(li.status_value.w >= 9 * W_BOLD_13);
    assert(li.signal_label.w >= 6 * W_REGULAR_11);
    assert(li.signal_value.w >= 6 * W_BOLD_13);
    const char *quality_words[] = { "--", "WEAK", "MEDIUM", "STRONG" };
    for (unsigned i = 0; i < sizeof quality_words / sizeof quality_words[0]; i++) {
        assert((int)strlen(quality_words[i]) * W_BOLD_13 <=
               li.signal_value.w);
    }

    /* hint bar: every shipped hint fits the 240 px screen at regular_11
     * (the longest is 30 glyphs) and the label sits below the divider line
     * inside the 30 px bar */
    const char *hints[] = {
        "PRESS OK TO PAIR",
        "SEARCH \"PPT-Remote\" ON PC",
        "UP PREV | DOWN NEXT | OK START",
        "HOLD DOWN TO RESET BOND",
        "DEVICE WILL RESTART",
        "RESTART DEVICE",
    };
    for (unsigned i = 0; i < sizeof hints / sizeof hints[0]; i++) {
        assert((int)strlen(hints[i]) * W_REGULAR_11 <= 240);
    }
    assert(l.hint_bar.h >= 13 + 8);

    /* status strip (accent line) is the link gauge: its fill is a pure
     * fraction of the strip width per quality bucket, and never exceeds it */
    const unsigned strip_w = (unsigned)l.accent_line.w;
    assert(ui_fui_ppt_accent_fill(strip_w, UI_FUI_PPT_LINK_NONE) == 0u);
    assert(ui_fui_ppt_accent_fill(strip_w, UI_FUI_PPT_LINK_WEAK) == strip_w / 3u);
    assert(ui_fui_ppt_accent_fill(strip_w, UI_FUI_PPT_LINK_MEDIUM) ==
           (strip_w * 2u) / 3u);
    assert(ui_fui_ppt_accent_fill(strip_w, UI_FUI_PPT_LINK_STRONG) == strip_w);
    for (unsigned w = 0; w <= 240; w += 7) {
        for (int q = UI_FUI_PPT_LINK_NONE; q <= UI_FUI_PPT_LINK_STRONG; ++q) {
            assert(ui_fui_ppt_accent_fill(w, (ui_fui_ppt_link_quality_t)q)
                   <= w);
        }
        assert(ui_fui_ppt_accent_fill(w, UI_FUI_PPT_LINK_WEAK) <=
               ui_fui_ppt_accent_fill(w, UI_FUI_PPT_LINK_MEDIUM));
        assert(ui_fui_ppt_accent_fill(w, UI_FUI_PPT_LINK_MEDIUM) <=
               ui_fui_ppt_accent_fill(w, UI_FUI_PPT_LINK_STRONG));
    }

    /* link-quality buckets: every threshold edge + invalid samples */
    assert(ui_fui_ppt_link_quality(-55)  == UI_FUI_PPT_LINK_STRONG);
    assert(ui_fui_ppt_link_quality(-56)  == UI_FUI_PPT_LINK_MEDIUM);
    assert(ui_fui_ppt_link_quality(-75)  == UI_FUI_PPT_LINK_MEDIUM);
    assert(ui_fui_ppt_link_quality(-76)  == UI_FUI_PPT_LINK_WEAK);
    assert(ui_fui_ppt_link_quality(-100) == UI_FUI_PPT_LINK_WEAK);
    assert(ui_fui_ppt_link_quality(-101) == UI_FUI_PPT_LINK_NONE);
    assert(ui_fui_ppt_link_quality(0)    == UI_FUI_PPT_LINK_NONE);
    assert(ui_fui_ppt_link_quality(127)  == UI_FUI_PPT_LINK_NONE);
    assert(strcmp(ui_fui_ppt_link_quality_text(UI_FUI_PPT_LINK_NONE), "--") == 0);
    assert(strcmp(ui_fui_ppt_link_quality_text(UI_FUI_PPT_LINK_STRONG),
                  "STRONG") == 0);

    printf("test_ui_fui_ppt_layout: PASS\n");
    return 0;
}
