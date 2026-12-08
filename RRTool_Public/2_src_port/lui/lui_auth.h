/* lui_auth.h - Sign in and sign up screens for the ImGui loader.
 *
 * The screens own their input buffers and report what the operator asked for.
 * No network call lives here: the host decides what a submit means, so the
 * same screens work against KeyAuth, an own backend, or nothing at all while
 * the design is being judged.
 */
#ifndef LUI_AUTH_H
#define LUI_AUTH_H

#include "imgui/imgui.h"

namespace lui {

enum AuthScreen { AUTH_SIGN_IN, AUTH_SIGN_UP };

/* What the screen asked the host to do on this frame. */
enum AuthAction { AUTH_NONE, AUTH_SUBMIT_SIGN_IN, AUTH_SUBMIT_SIGN_UP };

struct AuthState {
    AuthScreen screen;
    char  user[128];
    char  pass[64];
    char  key[64];
    bool  reveal_pass;
    bool  reveal_key;
    bool  remember;
    bool  accept_terms;
    /* Set by the host after a submit; shown under the form. 0 none, 1 ok,
     * 2 working, 3 error. */
    int   status_kind;
    char  status[160];
};

void auth_init(AuthState* st);
/* Draw the whole shell for the current screen inside the already-begun
 * window, and return the action the operator triggered this frame. */
AuthAction auth_draw(AuthState* st, float pane_x, float pane_w, float pane_h);

} /* namespace lui */

#endif /* LUI_AUTH_H */
