// control-lite: small keyboard remapper for macOS.
//
//   Caps Lock tapped alone      -> Escape
//   Caps Lock + key             -> Control + key   (done by hidutil, not by this code)
//   hold f, then h / j / k / l  -> Left / Down / Up / Right
//   hold f, then , / .          -> Option+Left / Option+Right (word jump)
//
// Needs the Accessibility permission. Sleeps until a key or mouse button is pressed.

#include <ApplicationServices/ApplicationServices.h>
#include <spawn.h>
#include <stdio.h>
#include <stdlib.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

// Once f has been held this long, h/j/k/l/,/. act as layer keys immediately.
// Pressed sooner, the key is withheld until one of the two is released:
// f released first means typing ("fl"), the other key released first means layer.
#define LAYER_HOLD_MS 120
// Caps Lock released within this time, with nothing else pressed, sends Escape.
#define ESC_TAP_MS 300

enum {
    K_F = 3, K_H = 4, K_L = 37, K_J = 38, K_K = 40, K_COMMA = 43, K_PERIOD = 47,
    K_ESC = 53, K_RCTRL = 62, K_LEFT = 123, K_RIGHT = 124, K_DOWN = 125, K_UP = 126,
};

#define RCTRL_BIT 0x2000 // set in event flags while Right Control is down
#define TAG 0x636c6974   // marks events this program posted
#define ARROW (kCGEventFlagMaskNumericPad | kCGEventFlagMaskSecondaryFn)
#define CHORD (kCGEventFlagMaskCommand | kCGEventFlagMaskControl | kCGEventFlagMaskAlternate)

static const struct { int from, to; CGEventFlags add; } layer[] = {
    {K_H, K_LEFT, ARROW},
    {K_J, K_DOWN, ARROW},
    {K_K, K_UP, ARROW},
    {K_L, K_RIGHT, ARROW},
    {K_COMMA, K_LEFT, ARROW | kCGEventFlagMaskAlternate},
    {K_PERIOD, K_RIGHT, ARROW | kCGEventFlagMaskAlternate},
};
#define NLAYER ((int)(sizeof layer / sizeof *layer))

// PENDING: f is down and withheld. UNDECIDED: so is a layer key pressed right after it.
static enum { IDLE, PENDING, UNDECIDED, ACTIVE } state;
static CGEventRef pending_f;   // the withheld f key-down
static CGEventRef pending_key; // the withheld layer key-down
static int pending_i;          // its index in layer[]
static uint64_t f_ts;          // when f went down
static unsigned held;                        // layer keys currently down as arrows
static bool esc_armed;                       // Caps Lock down, nothing else since
static uint64_t esc_ts;
static CFMachPortRef tap;

#ifndef TEST
static uint64_t now_ms(void) { return clock_gettime_nsec_np(CLOCK_UPTIME_RAW) / 1000000; }

// Posted events reach apps before the event the callback is currently handling.
static void post(CGEventTapProxy proxy, CGEventRef ev) {
    CGEventSetIntegerValueField(ev, kCGEventSourceUserData, TAG);
    CGEventTapPostEvent(proxy, ev);
}
#endif

static void drop_pending(void) {
    if (pending_f) CFRelease(pending_f);
    if (pending_key) CFRelease(pending_key);
    pending_f = pending_key = NULL;
}

static void to_arrow(CGEventRef ev, int i) {
    CGEventSetIntegerValueField(ev, kCGKeyboardEventKeycode, layer[i].to);
    CGEventSetFlags(ev, CGEventGetFlags(ev) | layer[i].add);
}

// The withheld keys were ordinary typing: send them unchanged.
static void resolve_typing(CGEventTapProxy proxy) {
    post(proxy, pending_f);
    if (pending_key) post(proxy, pending_key);
    drop_pending();
    state = IDLE;
}

// The withheld second key was meant for the layer: send it as its arrow.
static void resolve_layer(CGEventTapProxy proxy) {
    to_arrow(pending_key, pending_i);
    post(proxy, pending_key);
    held |= 1u << pending_i;
    drop_pending();
    state = ACTIVE;
}

static void post_key(CGEventTapProxy proxy, int key, CGEventFlags flags) {
    for (int down = 1; down >= 0; down--) {
        CGEventRef e = CGEventCreateKeyboardEvent(NULL, (CGKeyCode)key, down);
        CGEventSetFlags(e, flags);
        post(proxy, e);
        CFRelease(e);
    }
}

static CGEventRef on_event(CGEventTapProxy proxy, CGEventType type, CGEventRef ev, void *ctx) {
    (void)ctx;
    if (type == kCGEventTapDisabledByTimeout || type == kCGEventTapDisabledByUserInput) {
        drop_pending();
        state = IDLE;
        held = 0;
        esc_armed = false;
        if (tap) CGEventTapEnable(tap, true);
        return ev;
    }
    if (CGEventGetIntegerValueField(ev, kCGEventSourceUserData) == TAG) return ev;

    if (type != kCGEventKeyDown && type != kCGEventKeyUp && type != kCGEventFlagsChanged) {
        esc_armed = false; // mouse click: Caps Lock was used as Control
        return ev;
    }

    int key = (int)CGEventGetIntegerValueField(ev, kCGKeyboardEventKeycode);
    CGEventFlags flags = CGEventGetFlags(ev);
    uint64_t now = now_ms();

    if (type == kCGEventFlagsChanged) {
        if (key != K_RCTRL) {
            esc_armed = false;
        } else if (flags & RCTRL_BIT) {
            esc_armed = true;
            esc_ts = now;
        } else if (esc_armed) {
            esc_armed = false;
            if (now - esc_ts < ESC_TAP_MS) post_key(proxy, K_ESC, flags);
        }
        return ev;
    }

    bool down = type == kCGEventKeyDown;
    bool repeat = down && CGEventGetIntegerValueField(ev, kCGKeyboardEventAutorepeat);
    if (down) esc_armed = false;

    if (key == K_F) {
        if (repeat) return state == IDLE ? ev : NULL;
        if (down) {
            drop_pending(); // only set here if an f key-up was missed
            state = IDLE;
            if (flags & CHORD) return ev; // Cmd+F, Ctrl+F etc. are never the layer
            pending_f = CGEventCreateCopy(ev);
            f_ts = now;
            state = PENDING;
            return NULL;
        }
        if (state == PENDING || state == UNDECIDED) { // f released first: typing
            resolve_typing(proxy);
            return ev;
        }
        if (state == ACTIVE) {
            state = IDLE;
            return NULL;
        }
        return ev;
    }

    for (int i = 0; i < NLAYER; i++) {
        if (key != layer[i].from) continue;
        // The withheld key was released or started repeating while f is still down.
        if (state == UNDECIDED && i == pending_i && (repeat || !down)) resolve_layer(proxy);
        bool start = down && !repeat &&
                     (state == ACTIVE || (state == PENDING && now - f_ts >= LAYER_HOLD_MS));
        // Keep mapping a key that went down as an arrow until it comes up,
        // even if f is released first.
        if (!start && !(held & (1u << i))) {
            if (state == PENDING && down && !repeat) { // too soon to tell
                pending_key = CGEventCreateCopy(ev);
                pending_i = i;
                state = UNDECIDED;
                return NULL;
            }
            break;
        }
        if (state == PENDING) {
            drop_pending();
            state = ACTIVE;
        }
        if (down) held |= 1u << i;
        else held &= ~(1u << i);
        to_arrow(ev, i);
        return ev;
    }

    // Any other fresh key press while keys are withheld: it was ordinary typing.
    if ((state == PENDING || state == UNDECIDED) && down && !repeat) resolve_typing(proxy);
    return ev;
}

#ifndef TEST
extern char **environ;

// Caps Lock (0x700000039) -> Right Control (0x7000000E4), done by the HID system.
static void remap_caps_lock(void) {
    char *argv[] = {"hidutil", "property", "--set",
                    "{\"UserKeyMapping\":[{\"HIDKeyboardModifierMappingSrc\":30064771129,"
                    "\"HIDKeyboardModifierMappingDst\":30064771300}]}",
                    NULL};
    posix_spawn_file_actions_t fa;
    posix_spawn_file_actions_init(&fa);
    posix_spawn_file_actions_addopen(&fa, STDOUT_FILENO, "/dev/null", O_WRONLY, 0);
    pid_t pid;
    int status = 0;
    if (posix_spawn(&pid, "/usr/bin/hidutil", &fa, NULL, argv, environ) != 0 ||
        waitpid(pid, &status, 0) < 0 || status != 0)
        fprintf(stderr, "control-lite: hidutil failed; Caps Lock is not remapped\n");
    posix_spawn_file_actions_destroy(&fa);
}

int main(void) {
    remap_caps_lock();

    const void *k[] = {kAXTrustedCheckOptionPrompt}, *v[] = {kCFBooleanTrue};
    CFDictionaryRef opts = CFDictionaryCreate(NULL, k, v, 1, &kCFTypeDictionaryKeyCallBacks,
                                              &kCFTypeDictionaryValueCallBacks);
    if (!AXIsProcessTrustedWithOptions(opts)) {
        fprintf(stderr, "control-lite: waiting for the Accessibility permission "
                        "(System Settings > Privacy & Security > Accessibility)\n");
        while (!AXIsProcessTrusted()) sleep(2);
    }
    CFRelease(opts);

    CGEventMask mask = CGEventMaskBit(kCGEventKeyDown) | CGEventMaskBit(kCGEventKeyUp) |
                       CGEventMaskBit(kCGEventFlagsChanged) |
                       CGEventMaskBit(kCGEventLeftMouseDown) |
                       CGEventMaskBit(kCGEventRightMouseDown) |
                       CGEventMaskBit(kCGEventOtherMouseDown);
    tap = CGEventTapCreate(kCGSessionEventTap, kCGHeadInsertEventTap, kCGEventTapOptionDefault,
                           mask, on_event, NULL);
    if (!tap) {
        fprintf(stderr, "control-lite: could not create the event tap\n");
        return 1;
    }
    CFRunLoopSourceRef src = CFMachPortCreateRunLoopSource(NULL, tap, 0);
    CFRunLoopAddSource(CFRunLoopGetCurrent(), src, kCFRunLoopCommonModes);
    CGEventTapEnable(tap, true);
    CFRunLoopRun();
    return 0;
}
#endif
