/* lui_theme.h - Palette, geometry and shared widgets for the ImGui loader.
 *
 * Geometry follows the AVETRA shell: a heavily rounded borderless window, a
 * fixed-width rail on the left, tall rounded input frames, generous spacing.
 * Colours stay in the loader's own family so the loader and the in-game menu
 * read as one product.
 */
#ifndef LUI_THEME_H
#define LUI_THEME_H

#include "imgui/imgui.h"

/* Window geometry. The in-game menu is 1080 x 690; the loader sits just
 * under it so the two feel related without being the same box. */
#define LUI_WIN_W      1000
#define LUI_WIN_H      725
#define LUI_WIN_ROUND  30.0f
#define LUI_RAIL_W     174.0f
#define LUI_FRAME_H    58.0f
#define LUI_FIELD_W    390.0f

namespace lui {

/* The palette, as ImU32 so draw-list calls can use it directly. */
struct Palette {
    ImU32 bg;
    ImU32 bg_top;
    ImU32 rail;
    ImU32 line;
    ImU32 line_soft;
    ImU32 text;
    ImU32 text_dim;
    ImU32 text_mute;
    ImU32 primary;
    ImU32 secondary;
    ImU32 highlight;
    ImU32 accent;
    ImU32 glow;
    ImU32 ok;
    ImU32 err;
    ImU32 field;
    ImU32 field_hot;
};

const Palette& palette();

/* Install style and colours. Call once after ImGui::CreateContext. */
void apply_style();

/* Load the UI font at the given pixel size, falling back to the built-in
 * font when no system face can be read. Returns the face actually used. */
ImFont* load_font(float px);

/* The two blurred circles AVETRA bleeds in from the top corners. */
void draw_corner_glow(ImDrawList* dl, ImVec2 win_pos, ImVec2 win_size);

/* A labelled input with the label riding above the text once the field has
 * focus or content. Returns true while the field is active. */
bool field(const char* id, const char* label, char* buf, size_t buf_len,
           bool password, bool* reveal);

/* Full-width gradient action button. Returns true on click. */
bool action_button(const char* label, ImVec2 size);

/* A left-rail entry. `locked` draws it dimmed and non-interactive. */
bool rail_item(const char* label, bool selected, bool locked);

/* A status dot plus caption, used in the rail foot. 0 idle, 1 ok, 2 warn. */
void rail_status(const char* label, int state);

/* Text with one highlighted span: "prefix<accent>accent</accent>suffix". */
void accent_line(const char* prefix, const char* accent, const char* suffix);

/* A bordered note card. Call lui::note_end() to close it. */
void note_begin(const char* id, const char* heading, ImVec2 size);
void note_end();

} /* namespace lui */

#endif /* LUI_THEME_H */
