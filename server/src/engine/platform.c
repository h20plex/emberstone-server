/*
    Headless platform for Emberstone Server.

    Mojang's game code was written for phones: it asks an "AppPlatform"
    object for things like file paths, the date and network state. Here we
    answer those questions with no screen, no sound and no input. We also
    give the Android loader stand-ins for the graphics, sound and Android
    libraries the game file lists, so it loads on a machine with no display.
*/
#include "server.h"
#include <ninecraft/app_platform.h>
#include <ninecraft/android/android_vector.h>
#include <ancmp/abi_fix.h>
#include <ancmp/hooks.h>
#include <ancmp/linker.h>
#include <zlib.h>
#include "gl_names.h"

/* ---- stand-ins for libraries a server never uses ---- */

static int stub_zero(void) { return 0; }
static int sl_iid_dummy[4];

static void android_log(int prio, const char *tag, const char *fmt, ...) {
    va_list ap;
    (void)prio;
    va_start(ap, fmt);
    printf("[%s] ", tag ? tag : "game");
    vprintf(fmt, ap);
    printf("\n");
    va_end(ap);
}

static int my_srget(FILE *f) { (void)f; return EOF; }

/* every graphics (gl*, egl*), Android and sound (sl*) function the game
   imports: they do nothing and report 0 / success */
static const char *stubbed[] = {
    "AAsset_close", "AAsset_getBuffer", "AAsset_getLength",
    "AAssetManager_open", "AConfiguration_delete", "AConfiguration_fromAssetManager",
    "AConfiguration_getCountry", "AConfiguration_getLanguage", "AConfiguration_new",
    "AInputEvent_getDeviceId", "AInputEvent_getSource", "AInputEvent_getType",
    "AInputQueue_attachLooper", "AInputQueue_detachLooper", "AInputQueue_finishEvent",
    "AInputQueue_getEvent", "AInputQueue_preDispatchEvent", "AKeyEvent_getAction",
    "AKeyEvent_getKeyCode", "AKeyEvent_getMetaState", "AKeyEvent_getRepeatCount",
    "ALooper_addFd", "ALooper_pollAll", "ALooper_prepare",
    "AMotionEvent_getAction", "AMotionEvent_getPointerCount", "AMotionEvent_getPointerId",
    "AMotionEvent_getX", "AMotionEvent_getY", "ANativeActivity_finish",
    "ANativeWindow_setBuffersGeometry",
    "slCreateEngine", NULL
};

void platform_link_setup(void) {
    int i;
    for (i = 0; stubbed[i]; i++) add_custom_hook((char *)stubbed[i], (void *)stub_zero);
    for (i = 0; gl_names[i]; i++) add_custom_hook((char *)gl_names[i], (void *)stub_zero);
    add_custom_hook("SL_IID_VOLUME", &sl_iid_dummy[0]);
    add_custom_hook("SL_IID_ENGINE", &sl_iid_dummy[1]);
    add_custom_hook("SL_IID_BUFFERQUEUE", &sl_iid_dummy[2]);
    add_custom_hook("SL_IID_PLAY", &sl_iid_dummy[3]);
    add_custom_hook("__android_log_print", (void *)android_log);
    add_custom_hook("__srget", (void *)my_srget);
    add_custom_hook("nanosleep", (void *)game_nanosleep);
    add_custom_hook("recvfrom", (void *)remote_recvfrom);   /* query packets share the game port */
    /* zlib: the game's world files are compressed */
    add_custom_hook("deflateInit_", (void *)deflateInit_);
    add_custom_hook("deflateInit2_", (void *)deflateInit2_);
    add_custom_hook("deflate", (void *)deflate);
    add_custom_hook("deflateEnd", (void *)deflateEnd);
    add_custom_hook("inflateInit_", (void *)inflateInit_);
    add_custom_hook("inflateInit2_", (void *)inflateInit2_);
    add_custom_hook("inflate", (void *)inflate);
    add_custom_hook("inflateEnd", (void *)inflateEnd);
    add_custom_hook("uncompress", (void *)uncompress);
    add_custom_hook("compress", (void *)compress);
    add_custom_hook("compressBound", (void *)compressBound);
    android_library_create("liblog.so");
    android_library_create("libandroid.so");
    android_library_create("libEGL.so");
    android_library_create("libGLESv2.so");
    android_library_create("libGLESv1_CM.so");
    android_library_create("libOpenSLES.so");
    android_library_create("libz.so");
}



/* ---- AppPlatform ---- */

static app_platform_vtable_0_11_0_t vt;
static char plat_storage[0x200];

static void storage_dir(char *out, size_t size) {
    snprintf(out, size, "%s/.engine/", server_home());
}

SYSV_WRAPPER(p_readAssetFile, 3)
void p_readAssetFile(android_string_t *ret, void *self, android_string_t *path_str) {
    char path[1200];
    FILE *f;
    long size;
    char *data;
    (void)self;
    snprintf(path, sizeof(path), "%s/assets/%s", server_game_dir(), android_string_to_str(path_str));
    f = fopen(path, "rb");
    if (!f) { printf("asset missing: %s\n", path); android_string_cstr(ret, ""); return; }
    fseek(f, 0, SEEK_END);
    size = ftell(f);
    fseek(f, 0, SEEK_SET);
    data = (char *)malloc(size > 0 ? (size_t)size : 1);
    if (size > 0 && fread(data, 1, (size_t)size, f) != (size_t)size) size = 0;
    fclose(f);
    android_string_cstrl(ret, data, size > 0 ? (size_t)size : 0);
    free(data);
}

SYSV_WRAPPER(p_getDateString, 3)
void p_getDateString(android_string_t *ret, void *self, unsigned int seconds) {
    char buf[64];
    time_t t = (time_t)seconds;
    struct tm tmv;
    (void)self;
    localtime_r(&t, &tmv);
    strftime(buf, sizeof(buf), "%b %d, %Y %H:%M", &tmv);
    android_string_cstr(ret, buf);
}

SYSV_WRAPPER(p_string_server, 2)
void p_string_server(android_string_t *ret, void *self) { (void)self; android_string_cstr(ret, "Emberstone Server"); }

SYSV_WRAPPER(p_getApplicationId, 2)
void p_getApplicationId(android_string_t *ret, void *self) { (void)self; android_string_cstr(ret, "com.mojang.minecraftpe"); }

SYSV_WRAPPER(p_createUUID, 2)
void p_createUUID(android_string_t *ret, void *self) {
    char buf[40];
    unsigned int a = (unsigned int)rand(), b = (unsigned int)rand(), c = (unsigned int)rand(), d = (unsigned int)rand();
    (void)self;
    snprintf(buf, sizeof(buf), "%08x-%04x-4%03x-a%03x-%08x%04x", a, b & 0xffff, c & 0xfff, d & 0xfff, a ^ d, (b ^ c) & 0xffff);
    android_string_cstr(ret, buf);
}

SYSV_WRAPPER(p_getPlatformStringVar, 3)
void p_getPlatformStringVar(android_string_t *ret, void *self, int zero) { (void)self; (void)zero; android_string_cstr(ret, "Linux"); }

SYSV_WRAPPER(p_getBroadcastAddresses, 2)
void p_getBroadcastAddresses(android_vector_t *ret, void *self) {
    android_vector_t out = {0, 0, 0};
    android_string_t s;
    (void)self;
    android_string_cstr(&s, "255.255.255.255");
    android_vector_push_back(&out, &s, android_string_tsize());
    *ret = out;
}

SYSV_WRAPPER(p_getLoginInformation, 2)
void p_getLoginInformation(minecraft_login_info_t *ret, void *self) {
    (void)self;
    if (android_string_tsize() == sizeof(android_string_stlp_t)) {
        android_string_cstr((android_string_t *)&ret->stlp.unknown0, "");
        android_string_cstr((android_string_t *)&ret->stlp.unknown1, "");
        android_string_cstr((android_string_t *)&ret->stlp.unknown2, "");
        android_string_cstr((android_string_t *)&ret->stlp.unknown3, "");
    } else {
        android_string_cstr((android_string_t *)&ret->gnu.unknown0, "");
        android_string_cstr((android_string_t *)&ret->gnu.unknown1, "");
        android_string_cstr((android_string_t *)&ret->gnu.unknown2, "");
        android_string_cstr((android_string_t *)&ret->gnu.unknown3, "");
    }
}

static android_string_t *p_storage_path(void *self) {
    char buf[1100];
    android_string_t *s = (android_string_t *)malloc(sizeof(android_string_t));
    (void)self;
    storage_dir(buf, sizeof(buf));
    android_string_cstr(s, buf);
    return s;
}
static android_string_t *p_getSystemRegion(void *self) {
    android_string_t *s = (android_string_t *)malloc(sizeof(android_string_t));
    (void)self;
    android_string_cstr(s, "US");
    return s;
}
static uint64_t p_getAvailableMemory(void *self) { (void)self; return 512ull * 1024 * 1024; }
static int p_true(void *self) { (void)self; return 1; }
static int p_false(void *self) { (void)self; return 0; }
static void p_nothing(void *self) { (void)self; }
static int p_screen_w(void *self) { (void)self; return 720; }
static int p_screen_h(void *self) { (void)self; return 480; }
static float p_ppmm(void *self) { (void)self; return 10.0f; }

void *platform_create(void (*app_platform_ctor)(void *)) {
    void **self = (void **)plat_storage;
    memset(plat_storage, 0, sizeof(plat_storage));
    app_platform_ctor(self);   /* sets AppPlatform::_singleton */
    memcpy(&vt, *(void **)self, sizeof(vt));
    *(void **)self = &vt;
    vt.readAssetFile = (void *)GET_SYSV_WRAPPER(p_readAssetFile);
    vt.getDateString = (void *)GET_SYSV_WRAPPER(p_getDateString);
    vt.getExternalStoragePath = (void *)p_storage_path;
    vt.getInternalStoragePath = (void *)p_storage_path;
    vt.getSystemRegion = (void *)p_getSystemRegion;
    vt.getGraphicsVendor = (void *)GET_SYSV_WRAPPER(p_string_server);
    vt.getGraphicsRenderer = (void *)GET_SYSV_WRAPPER(p_string_server);
    vt.getGraphicsVersion = (void *)GET_SYSV_WRAPPER(p_string_server);
    vt.getGraphicsExtensions = (void *)GET_SYSV_WRAPPER(p_string_server);
    vt.getModelName = (void *)GET_SYSV_WRAPPER(p_string_server);
    vt.getDeviceId = (void *)GET_SYSV_WRAPPER(p_string_server);
    vt.getApplicationId = (void *)GET_SYSV_WRAPPER(p_getApplicationId);
    vt.createUUID = (void *)GET_SYSV_WRAPPER(p_createUUID);
    vt.getPlatformStringVar = (void *)GET_SYSV_WRAPPER(p_getPlatformStringVar);
    vt.getBroadcastAddresses = (void *)GET_SYSV_WRAPPER(p_getBroadcastAddresses);
    vt.getLoginInformation = (void *)GET_SYSV_WRAPPER(p_getLoginInformation);
    vt.getAvailableMemory = (void *)p_getAvailableMemory;
    vt.isNetworkEnabled = (void *)p_true;
    vt.supportsTouchscreen = (void *)p_false;
    vt.isTablet = (void *)p_false;
    vt.isFirstSnoopLaunch = (void *)p_false;
    vt.hasHardwareInformationChanged = (void *)p_false;
    vt.swapBuffers = (void *)p_nothing;
    vt.showKeyboard = (void *)p_nothing;
    vt.hideKeyboard = (void *)p_nothing;
    vt.pickImage = (void *)p_nothing;
    vt.getScreenWidth = (void *)p_screen_w;
    vt.getScreenHeight = (void *)p_screen_h;
    vt.getPixelsPerMillimeter = (void *)p_ppmm;
    return self;
}
