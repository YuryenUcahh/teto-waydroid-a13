// libberberis_arm64.so shim.
//
// Purpose: Android 13's ART cannot create trampolines for ARM64 function
// pointers registered through RegisterNatives (the
// NativeBridgeGetTrampolineForFunctionPointer API arrived in A14). This
// library loads the real Teto (libberberis_arm64_real.so), inherits its
// NativeBridgeItf and replaces the JNI RegisterNatives table entry in ART
// with our own function. Our function wraps guest pointers using Teto's
// getTrampolineForFunctionPointer before handing them to ART, so
// RegisterNatives works on A13 as well.
//
// Build: compiled with -nostdlib; malloc/memcpy/log symbols are resolved
// from bionic at runtime. The Android linker looks symbols up through a
// library's DT_NEEDED list, so the shim is still linked against
// liblog/libc/libdl (the installer generates empty stub libraries).
//
// This file is only for Android 13 (and similar ART versions using Teto's
// v8 Itf); Android 14+ supports RegisterNatives natively.

typedef unsigned char u8;
typedef unsigned short u16;
typedef unsigned int u32;
typedef unsigned long u64;
typedef unsigned long size_t;

extern void* dlopen(const char*, int);
extern void* dlsym(void*, const char*);
extern void* malloc(size_t);
extern void free(void*);
extern size_t strlen(const char*);
extern char* strchr(const char*, int);
extern void* memcpy(void*, const void*, size_t);
extern int mprotect(void*, size_t, int);
extern int dl_iterate_phdr(int (*)(void*, size_t, void*), void*);
extern int __android_log_print(int, const char*, const char*, ...);

#define LOGI(...) __android_log_print(4, "nbpoke", __VA_ARGS__)

/* ---- Vulkan 1.4 stubs ---- */
/* Android 13's libvulkan.so lacks the Vulkan 1.4 entry points that the
   generated proxy libraries reference. The proxies are loaded with
   RTLD_NOW, so a single missing symbol aborts the process. Export harmless
   stubs so the proxy loads; the A13 host loader cannot expose Vulkan 1.4
   anyway, so guests reaching these entry points get an error instead. */
#define VK_ERROR_FEATURE_NOT_PRESENT (-8)

static int g_vk_stub_warned;

static void vk_stub_hit(const char* name) {
    if (g_vk_stub_warned) return;
    g_vk_stub_warned = 1;
    LOGI("Vulkan 1.4 entry point %s is not available on this host", name);
}

#define VK_VOID_STUB(n) \
    __attribute__((visibility("default"))) void n(void) { vk_stub_hit(#n); }
#define VK_RESULT_STUB(n) \
    __attribute__((visibility("default"))) int n(void) { \
        vk_stub_hit(#n); \
        return VK_ERROR_FEATURE_NOT_PRESENT; \
    }

VK_VOID_STUB(vkCmdBindDescriptorSets2)
VK_VOID_STUB(vkCmdPushConstants2)
VK_VOID_STUB(vkCmdPushDescriptorSet)
VK_VOID_STUB(vkCmdPushDescriptorSet2)
VK_VOID_STUB(vkCmdPushDescriptorSetWithTemplate2)
VK_VOID_STUB(vkCmdSetRenderingAttachmentLocations)
VK_VOID_STUB(vkCmdSetRenderingInputAttachmentIndices)
VK_RESULT_STUB(vkCopyImageToImage)
VK_RESULT_STUB(vkCopyImageToMemory)
VK_RESULT_STUB(vkCopyMemoryToImage)
VK_VOID_STUB(vkGetDeviceImageSubresourceLayout)
VK_VOID_STUB(vkGetImageSubresourceLayout2)
VK_VOID_STUB(vkGetRenderingAreaGranularity)
VK_RESULT_STUB(vkMapMemory2)
VK_VOID_STUB(vkTransitionImageLayout)
VK_RESULT_STUB(vkUnmapMemory2)

#define RTLD_NOW 2
#define RTLD_GLOBAL 0x100
#define PROT_READ 1
#define PROT_WRITE 2

/* NativeBridgeItf v8 (168 bytes) */
struct Itf {
    u32 version;
    u32 pad;
    int (*initialize)(const void*, const char*, const char*);
    void* (*loadLibrary)(const char*, int);
    void* (*getTrampoline)(void*, const char*, const char*, u32);
    int (*isSupported)(const char*);
    const void* (*getAppEnv)(const char*);
    int (*isCompatibleWith)(u32);
    void* (*getSignalHandler)(int);
    int (*unloadLibrary)(void*);
    const char* (*getError)(void);
    int (*isPathSupported)(const char*);
    int (*initAnonymousNamespace)(const char*, const char*);
    void* (*createNamespace)(const char*, const char*);
    int (*linkNamespaces)(void*, void*, const char*, const char*);
    void* (*loadLibraryExt)(const char*, int, void*);
    void* (*getVendorNamespace)(void);
    void* (*getExportedNamespace)(const char*);
    void (*preZygoteFork)(void);
    void* (*getTrampolineWithJNICallType)(void*, const char*, const char*, u32, int);
    void* (*getTrampolineForFunctionPointer)(const void*, const char*, u32, int);
    int (*isNativeBridgeFunctionPointer)(const void*);
};

struct JNINativeMethod {
    const char* name;
    const char* signature;
    void* fnPtr;
};

typedef int (*register_natives_fn)(void*, void*, const struct JNINativeMethod*, int);

struct dl_phdr_info_min {
    u64 dlpi_addr;
    const char* dlpi_name;
    const void* dlpi_phdr;
    u16 dlpi_phnum;
};

struct phdr64 {
    u32 p_type;
    u32 p_flags;
    u64 p_offset;
    u64 p_vaddr;
    u64 p_paddr;
    u64 p_filesz;
    u64 p_memsz;
    u64 p_align;
};

__attribute__((visibility("default"))) struct Itf NativeBridgeItf;

static struct Itf real_itf;
static void* real_handle;

#define MAX_TABLES 8
static struct {
    void** table;
    register_natives_fn orig;
} g_tables[MAX_TABLES];
static int g_ntables;

/* ---- shorty signatures ---- */

/* Skips one Dalvik type and returns its shorty character. */
static char skip_type(const char** pp) {
    const char* p = *pp;
    char c = *p;
    if (c == '[') {
        while (*p == '[') p++;
        if (*p == 'L') {
            while (*p && *p != ';') p++;
            if (*p == ';') p++;
        } else {
            p++;
        }
        *pp = p;
        return 'L';
    }
    if (c == 'L') {
        while (*p && *p != ';') p++;
        if (*p == ';') p++;
        *pp = p;
        return 'L';
    }
    p++;
    *pp = p;
    return c;
}

/* "(ILjava/lang/String;)V" -> "VIL" */
static void sig_to_shorty(const char* sig, char* out) {
    const char* p = sig;
    char* o = out;
    const char* close;
    if (*p == '(') p++;
    close = strchr(sig, ')');
    if (close) {
        const char* r = close + 1;
        *o++ = skip_type(&r);
        p = sig + 1;
        while (*p && *p != ')') *o++ = skip_type(&p);
    } else {
        /* unexpected signature: empty shorty */
    }
    *o = 0;
}

/* ---- JNI table patching ---- */

static u64 g_base;
static u64 g_exec_lo, g_exec_hi;
static u8* g_img;
static int g_scan_done;

static int phdr_cb(void* info, size_t sz, void* data) {
    struct dl_phdr_info_min* d = (struct dl_phdr_info_min*)info;
    const char* n = d->dlpi_name;
    (void)sz; (void)data;
    if (!n || !*n) return 0;
    /* does the name end with "libart.so"? */
    size_t len = strlen(n);
    if (len < 9) return 0;
    const char* tail = n + len - 9;
    if (tail[0] == 'l' && tail[1] == 'i' && tail[2] == 'b' && tail[3] == 'a' &&
        tail[4] == 'r' && tail[5] == 't' && tail[6] == '.' && tail[7] == 's' &&
        tail[8] == 'o') {
        g_base = d->dlpi_addr;
        g_img = (u8*)d->dlpi_addr;
        return 1;
    }
    return 0;
}

static int in_exec(u64 a) { return a >= g_exec_lo && a < g_exec_hi; }

static void patch_tables(void) {
    u64 phoff;
    u16 phentsize, phnum, i;
    u8* eh = g_img;
    struct phdr64* ph;
    u64 exec_lo = ~0ULL, exec_hi = 0;

    if (g_scan_done) return;
    g_scan_done = 1;
    if (!g_img) { LOGI("libart not found"); return; }

    phoff = *(u64*)(eh + 0x20);
    phentsize = *(u16*)(eh + 0x36);
    phnum = *(u16*)(eh + 0x38);
    ph = (struct phdr64*)(eh + phoff);

    for (i = 0; i < phnum; i++) {
        if (ph[i].p_type != 1) continue;
        if (ph[i].p_flags & 1) {
            u64 lo = g_base + ph[i].p_vaddr;
            u64 hi = lo + ph[i].p_memsz;
            if (lo < exec_lo) exec_lo = lo;
            if (hi > exec_hi) exec_hi = hi;
        }
    }
    g_exec_lo = exec_lo;
    g_exec_hi = exec_hi;

    for (i = 0; i < phnum && g_ntables < MAX_TABLES; i++) {
        u64 vaddr, memsz, j;
        u8* seg;
        if (ph[i].p_type != 1) continue;
        if (!(ph[i].p_flags & 4)) continue; /* readable */
        vaddr = ph[i].p_vaddr;
        memsz = ph[i].p_memsz;
        seg = eh + vaddr;
        if (memsz < 8 * 234) continue;
        for (j = 0; j + 8 * 234 <= memsz; j += 8) {
            u64* q = (u64*)(seg + j);
            int ok = 1, k;
            if (q[0] || q[1] || q[2] || q[3]) continue;
            for (k = 4; k < 233; k++) {
                if (!in_exec(q[k])) { ok = 0; break; }
            }
            if (!ok) continue;
            {
                u64 taddr = g_base + vaddr + j;
                u64 pg = taddr & ~0xFFFULL;
                u64 end = (taddr + 8 * 234 + 0xFFF) & ~0xFFFULL;
                if (mprotect((void*)pg, (size_t)(end - pg), PROT_READ | PROT_WRITE) != 0) {
                    LOGI("mprotect failed %p", (void*)pg);
                    continue;
                }
                g_tables[g_ntables].table = (void**)taddr;
                g_tables[g_ntables].orig = (register_natives_fn)q[215];
                g_ntables++;
                LOGI("JNI table found %p (RegisterNatives %p)",
                     (void*)taddr, (void*)q[215]);
            }
        }
    }
    LOGI("patched table count: %d", g_ntables);
}

static int my_RegisterNatives(void* env, void* clazz, const struct JNINativeMethod* methods, int n) {
    void** funcs;
    register_natives_fn orig = 0;
    int i;

    if (!env) return -1;
    funcs = *(void***)env;
    for (i = 0; i < g_ntables; i++) {
        if (g_tables[i].table == funcs) { orig = g_tables[i].orig; break; }
    }
    if (!orig) {
        LOGI("unknown JNI table %p", (void*)funcs);
        return -1;
    }
    if (n <= 0 || !methods) return orig(env, clazz, methods, n);

    {
        struct JNINativeMethod* copy =
            (struct JNINativeMethod*)malloc((size_t)n * sizeof(struct JNINativeMethod));
        int wrapped = 0;
        if (!copy) return orig(env, clazz, methods, n);
        memcpy(copy, methods, (size_t)n * sizeof(struct JNINativeMethod));
        for (i = 0; i < n; i++) {
            void* fp = copy[i].fnPtr;
            const char* sig;
            char* shorty;
            void* tr;
            if (!fp || !copy[i].signature) continue;
            if (!real_itf.isNativeBridgeFunctionPointer || !real_itf.isNativeBridgeFunctionPointer(fp))
                continue;
            sig = copy[i].signature;
            shorty = (char*)malloc(strlen(sig) + 2);
            if (!shorty) continue;
            sig_to_shorty(sig, shorty);
            tr = real_itf.getTrampolineForFunctionPointer(fp, shorty, (u32)strlen(shorty), 0);
            free(shorty);
            if (tr) { copy[i].fnPtr = tr; wrapped++; }
        }
        if (wrapped) LOGI("RegisterNatives: %d/%d guest functions wrapped", wrapped, n);
        i = orig(env, clazz, copy, n);
        free(copy);
        return i;
    }
}

static int my_initialize(const void* cbs, const char* private_dir, const char* isa) {
    int ok;
    LOGI("initialize called");
    ok = real_itf.initialize ? real_itf.initialize(cbs, private_dir, isa) : 0;
    LOGI("real initialize result: %d", ok);
    if (ok) {
        g_base = 0; g_img = 0;
        dl_iterate_phdr(phdr_cb, 0);
        patch_tables();
        {
            int i;
            for (i = 0; i < g_ntables; i++)
                g_tables[i].table[215] = (void*)my_RegisterNatives;
        }
        LOGI("RegisterNatives hook installed");
    }
    return ok;
}

__attribute__((constructor)) static void nbpoke_init(void) {
    void* p;
    real_handle = dlopen("libberberis_arm64_real.so", RTLD_NOW | RTLD_GLOBAL);
    if (!real_handle)
        real_handle = dlopen("/system/lib64/libberberis_arm64_real.so", RTLD_NOW | RTLD_GLOBAL);
    if (!real_handle) { LOGI("failed to load real Teto"); return; }
    p = dlsym(real_handle, "NativeBridgeItf");
    if (!p) { LOGI("NativeBridgeItf not found"); return; }
    memcpy(&real_itf, p, sizeof(real_itf));
    memcpy(&NativeBridgeItf, p, sizeof(real_itf));
    NativeBridgeItf.initialize = my_initialize;
    LOGI("shim ready, Teto version %u", real_itf.version);
}
