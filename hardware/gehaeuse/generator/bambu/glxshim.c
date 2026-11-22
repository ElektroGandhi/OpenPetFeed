#define _GNU_SOURCE
/* Mini-GLX-Brücke für Offscreen-Rendering mit OSMesa: GLEW erwartet ein GLX-Display. */
typedef void (*fp)(void);
extern fp OSMesaGetProcAddress(const char *);
static char fake_display[65536];
void *glXGetCurrentDisplay(void) { return fake_display; }
int glXQueryVersion(void *d, int *maj, int *min) { if (maj) *maj = 1; if (min) *min = 4; return 1; }
const char *glXQueryExtensionsString(void *d, int s) { return ""; }
const char *glXGetClientString(void *d, int n) { return ""; }
const char *glXQueryServerString(void *d, int s, int n) { return ""; }
#include <dlfcn.h>
#include <string.h>
static fp lookup(const char *n) {
    if (strncmp(n, "glX", 3) == 0) {           /* glX-Funktionen: aus dieser Brücke */
        void *self = dlopen(NULL, RTLD_LAZY);
        fp f = (fp)dlsym(RTLD_DEFAULT, n);
        return f;
    }
    return OSMesaGetProcAddress(n);
}
fp glXGetProcAddressARB(const unsigned char *n) { return lookup((const char *)n); }
fp glXGetProcAddress(const unsigned char *n) { return lookup((const char *)n); }
extern void *OSMesaGetCurrentContext(void);
void *glXGetCurrentContext(void) { return OSMesaGetCurrentContext(); }
