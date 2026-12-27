/* drumpad.h for programs that are not C++. The behaviour and the thread rules
 * are those of drumpad.h: `trigger` and `wake` are called on the reader thread,
 * everything else from opsl_drumpad_poll().
 *
 * SPDX-License-Identifier: Unlicense */
#pragma once

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* features() returns these bits, the values of drumpad.h's Feature. A callback
 * whose bit is never set may be null; features may be null for none. */
enum {
    OPSL_DRUMPAD_ERASE = 1 << 0,
    OPSL_DRUMPAD_CLEAR_ALL = 1 << 1,
    OPSL_DRUMPAD_COPY = 1 << 2,
    OPSL_DRUMPAD_PATTERNS = 1 << 3,
    OPSL_DRUMPAD_LENGTH = 1 << 4,
    OPSL_DRUMPAD_SWING = 1 << 5,
    OPSL_DRUMPAD_TEMPO = 1 << 6,
    OPSL_DRUMPAD_LEVEL = 1 << 7,
    OPSL_DRUMPAD_FAVOURITES = 1 << 8,
    OPSL_DRUMPAD_VIEWS = 1 << 9,
    OPSL_DRUMPAD_KITS = 1 << 10,
    OPSL_DRUMPAD_OWN_SOLO = 1 << 11
};

/* Strings are written into `out`, at most `size` bytes with the final zero.
 * Every callback gets `user`; those up to nudge may not be null. */
typedef struct opsl_drumpad_host {
    void* user;
    void (*title)(void* user, char* out, size_t size);
    int (*voices)(void* user);
    void (*voice_name)(void* user, int voice, char* out, size_t size);
    void (*trigger)(void* user, int voice);
    void (*wake)(void* user); /* something changed: poll soon */
    int (*steps)(void* user, int voice);
    int (*step)(void* user, int voice, int step);
    void (*set_step)(void* user, int voice, int step, int on);
    int (*playhead)(void* user, int voice); /* -1: none */
    int (*playing)(void* user);
    void (*set_playing)(void* user, int on);
    void (*restart)(void* user);
    int (*muted)(void* user, int voice);
    void (*set_muted)(void* user, int voice, int on);
    int (*banks)(void* user);
    int (*bank)(void* user);
    void (*set_bank)(void* user, int bank);
    int (*params)(void* user, int voice);
    void (*param)(void* user, int voice, int param, char* name, size_t name_size, char* value,
                  size_t value_size);
    void (*nudge)(void* user, int voice, int param, int delta);

    unsigned (*features)(void* user);
    void (*clear_voice)(void* user, int voice);
    void (*clear_pattern)(void* user);
    void (*copy_voice)(void* user, int from, int to);
    int (*patterns)(void* user);
    int (*pattern)(void* user);
    void (*set_pattern)(void* user, int pattern);
    void (*set_length)(void* user, int voice, int steps);
    void (*nudge_swing)(void* user, int delta, char* out, size_t size);
    void (*nudge_tempo)(void* user, int delta, char* out, size_t size);
    void (*nudge_level)(void* user, int voice, int delta, char* out, size_t size);
    int (*favourite)(void* user, int voice, int slot); /* -1: none */
    void (*next_view)(void* user);
    int (*kits)(void* user);
    void (*load_kit)(void* user, int kit);
    void (*toggle_solo)(void* user, int voice);
    int (*soloed)(void* user, int voice);
    /* An app's own actions (DrumHost::handles and act). */
    int (*handles)(void* user, const char* action);
    void (*act)(void* user, const char* action, int value, char* out, size_t size);
} opsl_drumpad_host;

typedef struct opsl_drumpad opsl_drumpad;

/* The callbacks are copied; `user` must outlive the handle. */
opsl_drumpad* opsl_drumpad_new(const opsl_drumpad_host* host);
void opsl_drumpad_free(opsl_drumpad* pad); /* stops it, and darkens the unit */
void opsl_drumpad_start(opsl_drumpad* pad);
int opsl_drumpad_connected(const opsl_drumpad* pad);
void opsl_drumpad_poll(opsl_drumpad* pad);
/* The Mikro's gestures, from a layout document. 0, and why in `error`, keeps the old ones. */
int opsl_drumpad_set_layout(opsl_drumpad* pad, const char* json, char* error, size_t size);
/* For an app's own tests, with no unit: take one input report as if it came
 * from the unit, then apply it. */
void opsl_drumpad_simulate(opsl_drumpad* pad, const uint8_t* report, size_t size);
/* The Launchkey Mini MK4 25's gestures, from a layout document, as
 * opsl_drumpad_set_layout does for the Mikro. */
int opsl_drumpad_set_launchkey_layout(opsl_drumpad* pad, const char* json, char* error, size_t size);
/* For an app's own tests, with no unit: take MIDI bytes as if they came from
 * the Launchkey's DAW port, then apply them. */
void opsl_drumpad_simulate_launchkey(opsl_drumpad* pad, const uint8_t* midi, size_t size);

#ifdef __cplusplus
}
#endif
