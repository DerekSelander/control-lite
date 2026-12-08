// Feeds fake key events to the callback and checks what apps would receive.
// Needs no permissions and posts nothing to the system.

#define TEST
#include <ApplicationServices/ApplicationServices.h>
#include <string.h>

static uint64_t clock_ms;
static uint64_t now_ms(void) { return clock_ms; }

static char out[512];

static void record(CGEventRef ev, bool down) {
    int key = (int)CGEventGetIntegerValueField(ev, kCGKeyboardEventKeycode);
    CGEventFlags f = CGEventGetFlags(ev);
    char buf[32];
    snprintf(buf, sizeof buf, "%s%s%d%s ", f & kCGEventFlagMaskAlternate ? "opt+" : "",
             f & kCGEventFlagMaskShift ? "shift+" : "", key, down ? "v" : "^");
    strlcat(out, buf, sizeof out);
}

static void post(CGEventTapProxy proxy, CGEventRef ev) {
    (void)proxy;
    record(ev, CGEventGetType(ev) == kCGEventKeyDown);
}

#include "control-lite.c"

static void send(CGEventType type, int key, CGEventFlags flags, bool repeat) {
    CGEventRef ev = CGEventCreateKeyboardEvent(NULL, (CGKeyCode)key, type == kCGEventKeyDown);
    CGEventSetType(ev, type);
    CGEventSetFlags(ev, flags);
    CGEventSetIntegerValueField(ev, kCGKeyboardEventAutorepeat, repeat);
    CGEventRef r = on_event(NULL, type, ev, NULL);
    if (r && type != kCGEventFlagsChanged) record(r, type == kCGEventKeyDown);
    CFRelease(ev);
}
static void dn(int key) { send(kCGEventKeyDown, key, 0, false); }
static void up(int key) { send(kCGEventKeyUp, key, 0, false); }
static void rep(int key) { send(kCGEventKeyDown, key, 0, true); }
static void caps(bool down) {
    send(kCGEventFlagsChanged, K_RCTRL, down ? kCGEventFlagMaskControl | RCTRL_BIT : 0, false);
}
static void tick(int ms) { clock_ms += ms; }

static int failed;
static void expect(const char *name, const char *want) {
    size_t n = strlen(out);
    if (n) out[n - 1] = 0; // trailing space
    bool ok = !strcmp(out, want);
    printf("%s  %s\n", ok ? "ok  " : "FAIL", name);
    if (!ok) printf("      want: %s\n      got:  %s\n", want, out), failed++;
    out[0] = 0;
    tick(1000);
}

int main(void) {
    clock_ms = 5000;

    dn(K_F); tick(60); up(K_F);
    expect("f alone types f on release", "3v 3^");

    dn(K_F); tick(40); dn(K_J); tick(40); up(K_F); up(K_J);
    expect("fast f then j, f released first, types fj", "3v 38v 3^ 38^");

    dn(K_F); tick(40); dn(K_J); tick(40); up(K_J); up(K_F);
    expect("fast f then j, j released first, is down", "125v 125^");

    dn(K_F); tick(40); dn(K_L); tick(400); rep(K_L); rep(K_L); up(K_L); up(K_F);
    expect("fast f then l held until it repeats is right", "124v 124v 124v 124^");

    dn(K_F); tick(40); dn(K_L); tick(20); dn(0); up(K_F); up(K_L); up(0);
    expect("fast f, l, a types fla", "3v 37v 0v 3^ 37^ 0^");

    dn(K_F); tick(40); dn(K_J); up(K_J); dn(K_K); up(K_K); up(K_F);
    expect("after the first fast arrow the layer stays on", "125v 125^ 126v 126^");

    dn(K_F); tick(200); dn(K_J); up(K_J); dn(K_K); up(K_K); dn(K_H); up(K_H); dn(K_L); up(K_L); up(K_F);
    expect("held f: j k h l are down up left right", "125v 125^ 126v 126^ 123v 123^ 124v 124^");

    dn(K_F); tick(200); dn(K_COMMA); up(K_COMMA); dn(K_PERIOD); up(K_PERIOD); up(K_F);
    expect("held f: , . are option+left option+right", "opt+123v opt+123^ opt+124v opt+124^");

    dn(K_F); tick(200); dn(K_L); rep(K_L); up(K_F); rep(K_L); up(K_L); dn(K_L); up(K_L);
    expect("arrow stays an arrow until released, then l is l again", "124v 124v 124v 124^ 37v 37^");

    dn(K_F); tick(200); send(kCGEventKeyDown, K_L, kCGEventFlagMaskShift, false);
    send(kCGEventKeyUp, K_L, kCGEventFlagMaskShift, false); up(K_F);
    expect("shift passes through the layer", "shift+124v shift+124^");

    dn(K_F); tick(200); dn(0); up(0); up(K_F);
    expect("held f then a non-layer key types f then that key", "3v 0v 0^ 3^");

    dn(K_F); tick(600); rep(K_F); rep(K_F); up(K_F);
    expect("long-held f alone types one f", "3v 3^");

    send(kCGEventKeyDown, K_F, kCGEventFlagMaskCommand, false); send(kCGEventKeyUp, K_F, kCGEventFlagMaskCommand, false);
    expect("cmd+f passes straight through", "3v 3^");

    dn(K_J); dn(K_F); tick(200); rep(K_J); up(K_J); up(K_F);
    expect("j held before f is not a layer key", "38v 38v 38^ 3v 3^");

    caps(true); tick(80); caps(false);
    expect("caps lock tapped alone sends escape", "53v 53^");

    caps(true); tick(80); send(kCGEventKeyDown, 8, kCGEventFlagMaskControl, false);
    send(kCGEventKeyUp, 8, kCGEventFlagMaskControl, false); caps(false);
    expect("caps lock + c sends no escape", "8v 8^");

    caps(true); tick(500); caps(false);
    expect("caps lock held too long sends no escape", "");

    caps(true); tick(80); send(kCGEventKeyDown, K_F, kCGEventFlagMaskControl, false);
    send(kCGEventKeyUp, K_F, kCGEventFlagMaskControl, false); caps(false);
    expect("caps lock + f is ctrl+f, not the layer", "3v 3^");

    printf(failed ? "\n%d failed\n" : "\nall passed\n", failed);
    return failed != 0;
}
