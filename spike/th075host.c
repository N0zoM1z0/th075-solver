// Feasibility spike: run the retail TH075 v1.11 PE natively in a 32-bit Linux
// process. No Wine. The PE image is mapped at its fixed ImageBase, imports are
// bound to the stubs below, FS points at a fake TEB through an LDT entry.
//
// Build: gcc -m32 -O1 -g -mstackrealign -fno-pie -no-pie -o th075host th075host.c
// Run:   ./th075host <game-dir> [max-frames]
#define _GNU_SOURCE
#include <asm/ldt.h>
#include <ctype.h>
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <sys/syscall.h>
#include <sys/time.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>
#include <signal.h>
#include <ucontext.h>

#define WINAPI __attribute__((stdcall))
typedef uint32_t DWORD;
typedef int32_t LONG;
typedef uint16_t WORD;
typedef uint8_t BYTE;
typedef int BOOL;
typedef uint32_t UINT;
typedef void *HANDLE;
typedef uint16_t WCHAR;
typedef int32_t HRESULT;

static int g_trace;
#define TRACE(...) do { if (g_trace) { fprintf(stderr, __VA_ARGS__); fputc('\n', stderr); } } while (0)
#define DIE(...) do { fprintf(stderr, "FATAL: " __VA_ARGS__); fputc('\n', stderr); _exit(70); } while (0)

// ---------------------------------------------------------------- virtual clock
// Deterministic time: the host advances it by 1000/60 ms per main-loop frame.
static uint64_t g_frame;            // main-loop iterations observed by PeekMessageA
static DWORD g_time_base = 123456;  // fixed boot time in ms (seed source for srand)
static DWORD virtual_ms(void) { return g_time_base + (DWORD)(g_frame * 1000 / 60); }

// ---------------------------------------------------------------- handles
enum { H_FREE, H_FILE, H_EVENT, H_THREAD, H_HEAP, H_FIND, H_MAPPING, H_MODULE, H_GENERIC };
typedef struct {
    int kind;
    int fd;
    int signaled, manual;
    DIR *dir; char pattern[260]; char dirpath[512];
    void *map; size_t mapsize;
    char name[64];
} HObj;
#define MAX_HANDLES 4096
static HObj g_handles[MAX_HANDLES];
static HANDLE new_handle(int kind) {
    for (int i = 16; i < MAX_HANDLES; i++)
        if (g_handles[i].kind == H_FREE) {
            memset(&g_handles[i], 0, sizeof g_handles[i]);
            g_handles[i].kind = kind; g_handles[i].fd = -1;
            return (HANDLE)(uintptr_t)(i * 4);
        }
    DIE("handle table full");
}
static HObj *get_handle(HANDLE h) {
    uintptr_t i = (uintptr_t)h / 4;
    if ((uintptr_t)h % 4 || i >= MAX_HANDLES || g_handles[i].kind == H_FREE) return 0;
    return &g_handles[i];
}

static DWORD g_last_error;

// ---------------------------------------------------------------- paths
static char g_game_dir[512];
// Map a Windows path to a host path under the game directory (case-insensitive).
static void host_path(const char *win, char *out, size_t n) {
    char tmp[1024];
    const char *p = win;
    if (isalpha((unsigned char)p[0]) && p[1] == ':') p += 2;
    // The module directory is reported as C:\th075\ ; strip it.
    if (!strncasecmp(p, "\\th075\\", 7)) p += 7;
    snprintf(tmp, sizeof tmp, "%s/%s", g_game_dir, p);
    for (char *c = tmp; *c; c++) if (*c == '\\') *c = '/';
    // Resolve each component case-insensitively.
    char res[1024] = "";
    char *save, *comp = strtok_r(tmp, "/", &save);
    if (tmp[0] == '/') strcpy(res, "");
    while (comp) {
        char cand[1024];
        snprintf(cand, sizeof cand, "%s/%s", res, comp);
        struct stat st;
        if (stat(cand, &st) != 0) {
            DIR *d = opendir(res[0] ? res : "/");
            if (d) {
                struct dirent *e;
                while ((e = readdir(d)))
                    if (!strcasecmp(e->d_name, comp)) { snprintf(cand, sizeof cand, "%s/%s", res, e->d_name); break; }
                closedir(d);
            }
        }
        strcpy(res, cand);
        comp = strtok_r(0, "/", &save);
    }
    snprintf(out, n, "%s", res);
}

// ---------------------------------------------------------------- heap
// Windows heaps return 8-byte aligned blocks; HeapSize must return the
// requested size (the CRT relies on it), so keep the size in a header.
typedef struct { uint32_t size, magic; } HeapHdr;
#define HEAP_MAGIC 0x48454150u
static void *heap_alloc(DWORD flags, DWORD n) {
    HeapHdr *h = flags & 8 ? calloc(1, sizeof(HeapHdr) + n) : malloc(sizeof(HeapHdr) + n);
    if (!h) return 0;
    h->size = n; h->magic = HEAP_MAGIC;
    return h + 1;
}
static HeapHdr *heap_hdr(void *p) {
    HeapHdr *h = (HeapHdr *)p - 1;
    if (h->magic != HEAP_MAGIC) DIE("heap: bad block %p", p);
    return h;
}

WINAPI HANDLE k_HeapCreate(DWORD o, DWORD i, DWORD m) { (void)o; (void)i; (void)m; return new_handle(H_HEAP); }
WINAPI BOOL k_HeapDestroy(HANDLE h) { (void)h; return 1; }
static HANDLE g_process_heap;
WINAPI HANDLE k_GetProcessHeap(void) { return g_process_heap; }
WINAPI void *k_HeapAlloc(HANDLE h, DWORD f, DWORD n) { (void)h; return heap_alloc(f, n); }
WINAPI BOOL k_HeapFree(HANDLE h, DWORD f, void *p) { (void)h; (void)f; if (p) { heap_hdr(p)->magic = 0; free((HeapHdr *)p - 1); } return 1; }
WINAPI void *k_HeapReAlloc(HANDLE h, DWORD f, void *p, DWORD n) {
    (void)h;
    if (!p) return heap_alloc(f, n);
    HeapHdr *old = heap_hdr(p);
    uint32_t oldn = old->size;
    if (f & 0x10) { // HEAP_REALLOC_IN_PLACE_ONLY
        if (n <= oldn) { old->size = n; return p; }
        return 0;
    }
    HeapHdr *nh = realloc(old, sizeof(HeapHdr) + n);
    if (!nh) return 0;
    if ((f & 8) && n > oldn) memset((char *)(nh + 1) + oldn, 0, n - oldn);
    nh->size = n;
    return nh + 1;
}
WINAPI DWORD k_HeapSize(HANDLE h, DWORD f, void *p) { (void)h; (void)f; return heap_hdr(p)->size; }

// ---------------------------------------------------------------- virtual memory
static int prot_of(DWORD p) {
    switch (p & 0xff) {
    case 0x01: return PROT_NONE;
    case 0x02: return PROT_READ;
    case 0x04: return PROT_READ | PROT_WRITE;
    case 0x10: return PROT_EXEC;
    case 0x20: return PROT_READ | PROT_EXEC;
    case 0x40: return PROT_READ | PROT_WRITE | PROT_EXEC;
    default: return PROT_READ | PROT_WRITE;
    }
}
WINAPI void *k_VirtualAlloc(void *addr, DWORD size, DWORD type, DWORD prot) {
    TRACE("VirtualAlloc(%p, %#x, %#x, %#x)", addr, size, type, prot);
    if (addr && (type & 0x1000) && !(type & 0x2000)) { // commit inside a reservation
        uintptr_t a = (uintptr_t)addr & ~0xfffu;
        size_t n = (((uintptr_t)addr + size + 0xfff) & ~0xfffu) - a;
        if (mprotect((void *)a, n, prot_of(prot))) return 0;
        return addr;
    }
    size = (size + 0xffff) & ~0xffffu;
    void *p = mmap(addr, size, (type & 0x1000) ? prot_of(prot) : PROT_NONE,
                   MAP_PRIVATE | MAP_ANONYMOUS | (addr ? MAP_FIXED_NOREPLACE : 0), -1, 0);
    return p == MAP_FAILED ? 0 : p;
}
WINAPI BOOL k_VirtualFree(void *addr, DWORD size, DWORD type) {
    if (type & 0x8000) return 1; // MEM_RELEASE: leak the reservation (size unknown)
    if (type & 0x4000) mprotect(addr, size, PROT_NONE);
    return 1;
}
typedef struct { void *BaseAddress, *AllocationBase; DWORD AllocationProtect, RegionSize, State, Protect, Type; } MBI;
WINAPI DWORD k_VirtualQuery(void *addr, MBI *m, DWORD len) {
    memset(m, 0, len);
    m->BaseAddress = (void *)((uintptr_t)addr & ~0xfffu);
    m->AllocationBase = m->BaseAddress;
    m->RegionSize = 0x1000; m->State = 0x1000; m->Protect = 0x04; m->AllocationProtect = 0x04; m->Type = 0x20000;
    return sizeof(MBI);
}
WINAPI BOOL k_VirtualProtect(void *a, DWORD n, DWORD p, DWORD *old) {
    if (old) *old = 0x40;
    uintptr_t b = (uintptr_t)a & ~0xfffu;
    mprotect((void *)b, (((uintptr_t)a + n + 0xfff) & ~0xfffu) - b, prot_of(p));
    return 1;
}

// ---------------------------------------------------------------- TLS / threads / sync
static void *g_tls[64];
static int g_tls_used[64];
WINAPI DWORD k_TlsAlloc(void) { for (int i = 0; i < 64; i++) if (!g_tls_used[i]) { g_tls_used[i] = 1; g_tls[i] = 0; return i; } return 0xffffffff; }
WINAPI BOOL k_TlsFree(DWORD i) { g_tls_used[i] = 0; return 1; }
WINAPI void *k_TlsGetValue(DWORD i) { g_last_error = 0; return g_tls[i]; }
WINAPI BOOL k_TlsSetValue(DWORD i, void *v) { g_tls[i] = v; return 1; }
WINAPI void k_InitializeCriticalSection(void *c) { memset(c, 0, 24); }
WINAPI void k_EnterCriticalSection(void *c) { (void)c; }
WINAPI void k_LeaveCriticalSection(void *c) { (void)c; }
WINAPI void k_DeleteCriticalSection(void *c) { (void)c; }
WINAPI LONG k_InterlockedExchange(LONG *t, LONG v) { LONG o = *t; *t = v; return o; }
WINAPI DWORD k_GetLastError(void) { return g_last_error; }
WINAPI void k_SetLastError(DWORD e) { g_last_error = e; }
WINAPI DWORD k_GetCurrentThreadId(void) { return 0x104; }
WINAPI DWORD k_GetCurrentProcessId(void) { return 0x100; }
WINAPI HANDLE k_GetCurrentThread(void) { return (HANDLE)-2; }
WINAPI HANDLE k_GetCurrentProcess(void) { return (HANDLE)-1; }

typedef DWORD(WINAPI *ThreadProc)(void *);
WINAPI HANDLE k_CreateThread(void *attr, DWORD stack, ThreadProc start, void *param, DWORD flags, DWORD *tid) {
    (void)attr; (void)stack; (void)param; (void)flags;
    // Worker threads (frame-pacing event pump, audio streaming) are not run.
    // The host drives frames synchronously instead.
    fprintf(stderr, "[host] CreateThread(start=%p) suppressed\n", (void *)start);
    if (tid) *tid = 0x200;
    return new_handle(H_THREAD);
}
WINAPI BOOL k_SetThreadPriority(HANDLE h, int p) { (void)h; (void)p; return 1; }
WINAPI BOOL k_TerminateThread(HANDLE h, DWORD c) { (void)h; (void)c; return 1; }
WINAPI HANDLE k_CreateEventA(void *a, BOOL manual, BOOL initial, const char *name) {
    (void)a; (void)name;
    HANDLE h = new_handle(H_EVENT);
    get_handle(h)->manual = manual; get_handle(h)->signaled = initial;
    return h;
}
WINAPI BOOL k_SetEvent(HANDLE h) { HObj *o = get_handle(h); if (o) o->signaled = 1; return 1; }
static void frame_boundary(void);
void peek_trampoline(void);
WINAPI DWORD k_WaitForSingleObject(HANDLE h, DWORD ms) {
    (void)h; (void)ms;
    // The main loop waits on the frame-pacing event once per iteration; with the
    // pump thread suppressed, every wait succeeds immediately.
    return 0;
}
WINAPI void k_Sleep(DWORD ms) { (void)ms; }

// ---------------------------------------------------------------- process / module
typedef struct { DWORD size, major, minor, build, platform; char csd[128]; } OSVERA;
WINAPI BOOL k_GetVersionExA(OSVERA *v) {
    v->major = 5; v->minor = 1; v->build = 2600; v->platform = 2;
    strcpy(v->csd, "Service Pack 3");
    return 1;
}
static char g_cmdline[] = "C:\\th075\\th075.exe";
WINAPI char *k_GetCommandLineA(void) { return g_cmdline; }
WINAPI void k_GetStartupInfoA(void *si) { memset(si, 0, 68); *(DWORD *)si = 68; }
static WCHAR g_envw[] = { 'A', '=', 'B', 0, 0 };
static char g_enva[] = "A=B\0";
WINAPI void *k_GetEnvironmentStringsW(void) { return g_envw; }
WINAPI void *k_GetEnvironmentStrings(void) { return g_enva; }
WINAPI BOOL k_FreeEnvironmentStringsW(void *p) { (void)p; return 1; }
WINAPI BOOL k_FreeEnvironmentStringsA(void *p) { (void)p; return 1; }
WINAPI BOOL k_SetEnvironmentVariableA(const char *n, const char *v) { (void)n; (void)v; return 1; }
WINAPI DWORD k_GetModuleFileNameA(void *m, char *buf, DWORD n) {
    (void)m;
    snprintf(buf, n, "%s", g_cmdline);
    return strlen(buf);
}
#define MOD_KERNEL32 ((void *)0x7c800000)
#define MOD_USER32 ((void *)0x7e410000)
#define MOD_OTHER ((void *)0x7f000000)
WINAPI void *k_GetModuleHandleA(const char *n) {
    if (!n) return (void *)0x400000;
    TRACE("GetModuleHandleA(%s)", n);
    if (!strncasecmp(n, "kernel32", 8)) return MOD_KERNEL32;
    if (!strncasecmp(n, "user32", 6)) return MOD_USER32;
    return 0;
}
WINAPI void *k_LoadLibraryA(const char *n) {
    fprintf(stderr, "[host] LoadLibraryA(%s)\n", n);
    if (!strncasecmp(n, "user32", 6)) return MOD_USER32;
    return 0;
}
void *lookup_export(const char *name);
WINAPI void *k_GetProcAddress(void *m, const char *n) {
    void *p = ((uintptr_t)n >> 16) ? lookup_export(n) : 0;
    fprintf(stderr, "[host] GetProcAddress(%p, %s) -> %p\n", m, ((uintptr_t)n >> 16) ? n : "#ord", p);
    return p;
}
WINAPI void k_ExitProcess(DWORD c) { fprintf(stderr, "[host] ExitProcess(%u) at frame %llu\n", c, (unsigned long long)g_frame); exit(c); }
WINAPI BOOL k_TerminateProcess(HANDLE h, DWORD c) { (void)h; fprintf(stderr, "[host] TerminateProcess(%u)\n", c); exit(c); }
WINAPI void k_FatalAppExitA(UINT a, const char *m) { (void)a; DIE("FatalAppExit: %s", m); }
WINAPI void k_RaiseException(DWORD code, DWORD flags, DWORD n, const DWORD *args) {
    (void)flags;
    DIE("RaiseException(%#x, nargs=%u, arg0=%#x)", code, n, n && args ? args[0] : 0);
}
WINAPI void k_RtlUnwind(void *a, void *b, void *c, void *d) { (void)a; (void)b; (void)c; (void)d; DIE("RtlUnwind"); }
WINAPI void *k_SetUnhandledExceptionFilter(void *f) { (void)f; return 0; }
WINAPI LONG k_UnhandledExceptionFilter(void *p) { (void)p; DIE("UnhandledExceptionFilter"); }
WINAPI BOOL k_IsProcessorFeaturePresent(DWORD f) {
    // Modern x86: MMX, SSE, SSE2, SSE3, RDTSC all present.
    BOOL r = f == 3 || f == 6 || f == 7 || f == 8 || f == 10 || f == 13;
    TRACE("IsProcessorFeaturePresent(%u) -> %d", f, r);
    return r;
}
WINAPI void k_GetSystemInfo(void *si) {
    DWORD *d = si;
    memset(si, 0, 36);
    d[1] = 4096; d[2] = 0x10000; d[3] = 0x7ffeffff; d[4] = 1; d[5] = 1; d[6] = 586; d[7] = 0x10000;
}
WINAPI BOOL k_SetConsoleCtrlHandler(void *h, BOOL a) { (void)h; (void)a; return 1; }
WINAPI BOOL k_IsBadReadPtr(const void *p, UINT n) { (void)p; (void)n; return 0; }
WINAPI BOOL k_IsBadWritePtr(void *p, UINT n) { (void)p; (void)n; return 0; }
WINAPI BOOL k_IsBadCodePtr(void *p) { (void)p; return 0; }

// ---------------------------------------------------------------- time
WINAPI DWORD k_GetTickCount(void) { return virtual_ms(); }
WINAPI DWORD w_timeGetTime(void) { return virtual_ms(); }
WINAPI UINT w_timeBeginPeriod(UINT p) { (void)p; return 0; }
WINAPI BOOL k_QueryPerformanceCounter(int64_t *c) { *c = (int64_t)virtual_ms() * 3579; return 1; }
WINAPI void k_GetSystemTimeAsFileTime(uint64_t *ft) { *ft = 128000000000000000ull + (uint64_t)virtual_ms() * 10000; }
WINAPI DWORD k_GetTimeZoneInformation(void *tz) { memset(tz, 0, 172); return 0; }
WINAPI int k_GetDateFormatA(DWORD l, DWORD f, void *t, const char *fmt, char *out, int n) { (void)l; (void)f; (void)t; (void)fmt; if (n) snprintf(out, n, "2005/07/08"); return 11; }
WINAPI int k_GetTimeFormatA(DWORD l, DWORD f, void *t, const char *fmt, char *out, int n) { (void)l; (void)f; (void)t; (void)fmt; if (n) snprintf(out, n, "12:00:00"); return 9; }

// ---------------------------------------------------------------- locale / code pages
WINAPI UINT k_GetACP(void) { return 932; }
WINAPI UINT k_GetOEMCP(void) { return 932; }
WINAPI BOOL k_IsValidCodePage(UINT c) { return c == 932 || c == 1252 || c == 437; }
typedef struct { UINT MaxCharSize; BYTE DefaultChar[2]; BYTE LeadByte[12]; } CPINFO;
WINAPI BOOL k_GetCPInfo(UINT cp, CPINFO *ci) {
    memset(ci, 0, sizeof *ci);
    ci->DefaultChar[0] = '?';
    if (cp == 932) { ci->MaxCharSize = 2; ci->LeadByte[0] = 0x81; ci->LeadByte[1] = 0x9f; ci->LeadByte[2] = 0xe0; ci->LeadByte[3] = 0xfc; }
    else ci->MaxCharSize = 1;
    return 1;
}
WINAPI DWORD k_GetUserDefaultLCID(void) { return 0x411; }
WINAPI BOOL k_IsValidLocale(DWORD l, DWORD f) { (void)l; (void)f; return 1; }
WINAPI BOOL k_EnumSystemLocalesA(void *p, DWORD f) { (void)p; (void)f; return 1; }
WINAPI int k_GetLocaleInfoA(DWORD l, DWORD t, char *out, int n) {
    (void)l;
    const char *v = "0";
    if (t == 0x1004) v = "932"; // LOCALE_IDEFAULTANSICODEPAGE
    if (t == 0xb) v = "932";    // LOCALE_IDEFAULTCODEPAGE
    int len = strlen(v) + 1;
    if (n) { if (n < len) return 0; memcpy(out, v, len); }
    return len;
}
WINAPI int k_GetLocaleInfoW(DWORD l, DWORD t, WCHAR *out, int n) {
    char tmp[16]; int len = k_GetLocaleInfoA(l, t, tmp, sizeof tmp);
    if (n) { if (n < len) return 0; for (int i = 0; i < len; i++) out[i] = (BYTE)tmp[i]; }
    return len;
}
WINAPI int k_MultiByteToWideChar(UINT cp, DWORD f, const char *s, int n, WCHAR *d, int dn) {
    (void)cp; (void)f;
    if (n < 0) n = strlen(s) + 1;
    if (!dn) return n;
    int m = n < dn ? n : dn;
    for (int i = 0; i < m; i++) d[i] = (BYTE)s[i];
    return m;
}
WINAPI int k_WideCharToMultiByte(UINT cp, DWORD f, const WCHAR *s, int n, char *d, int dn, const char *def, BOOL *used) {
    (void)cp; (void)f; (void)def;
    if (used) *used = 0;
    if (n < 0) { n = 0; while (s[n]) n++; n++; }
    if (!dn) return n;
    int m = n < dn ? n : dn;
    for (int i = 0; i < m; i++) d[i] = s[i] < 0x100 ? (char)s[i] : '?';
    return m;
}
static WORD ctype1(unsigned c) {
    WORD t = 0;
    if (c < 0x80) {
        if (isupper(c)) t |= 0x001; if (islower(c)) t |= 0x002; if (isdigit(c)) t |= 0x004;
        if (isspace(c)) t |= 0x008; if (ispunct(c)) t |= 0x010; if (iscntrl(c)) t |= 0x020;
        if (c == ' ' || c == '\t') t |= 0x040; if (isxdigit(c)) t |= 0x080; if (isalpha(c)) t |= 0x100;
    }
    return t;
}
WINAPI BOOL k_GetStringTypeW(DWORD type, const WCHAR *s, int n, WORD *out) {
    (void)type;
    if (n < 0) { n = 0; while (s[n]) n++; n++; }
    for (int i = 0; i < n; i++) out[i] = ctype1(s[i]);
    return 1;
}
WINAPI BOOL k_GetStringTypeA(DWORD l, DWORD type, const char *s, int n, WORD *out) {
    (void)l; (void)type;
    if (n < 0) n = strlen(s) + 1;
    for (int i = 0; i < n; i++) out[i] = ctype1((BYTE)s[i]);
    return 1;
}
WINAPI int k_LCMapStringW(DWORD l, DWORD f, const WCHAR *s, int n, WCHAR *d, int dn) {
    (void)l;
    if (n < 0) { n = 0; while (s[n]) n++; n++; }
    if (!dn) return n;
    for (int i = 0; i < n && i < dn; i++) {
        WCHAR c = s[i];
        if ((f & 0x200) && c < 0x80) c = toupper(c);
        if ((f & 0x100) && c < 0x80) c = tolower(c);
        d[i] = c;
    }
    return n;
}
WINAPI int k_LCMapStringA(DWORD l, DWORD f, const char *s, int n, char *d, int dn) {
    (void)l;
    if (n < 0) n = strlen(s) + 1;
    if (!dn) return n;
    for (int i = 0; i < n && i < dn; i++) {
        BYTE c = s[i];
        if ((f & 0x200) && c < 0x80) c = toupper(c);
        if ((f & 0x100) && c < 0x80) c = tolower(c);
        d[i] = c;
    }
    return n;
}
WINAPI int k_CompareStringA(DWORD l, DWORD f, const char *a, int an, const char *b, int bn) {
    (void)l; (void)f;
    if (an < 0) an = strlen(a); if (bn < 0) bn = strlen(b);
    int r = memcmp(a, b, an < bn ? an : bn);
    if (!r) r = an - bn;
    return r < 0 ? 1 : r > 0 ? 3 : 2;
}
WINAPI int k_CompareStringW(DWORD l, DWORD f, const WCHAR *a, int an, const WCHAR *b, int bn) {
    (void)l; (void)f;
    if (an < 0) { an = 0; while (a[an]) an++; } if (bn < 0) { bn = 0; while (b[bn]) bn++; }
    for (int i = 0; i < an && i < bn; i++) if (a[i] != b[i]) return a[i] < b[i] ? 1 : 3;
    return an < bn ? 1 : an > bn ? 3 : 2;
}

// ---------------------------------------------------------------- files
#define STD_IN ((HANDLE)0x1000)
#define STD_OUT ((HANDLE)0x1004)
#define STD_ERR ((HANDLE)0x1008)
WINAPI HANDLE k_GetStdHandle(DWORD n) { return n == (DWORD)-10 ? STD_IN : n == (DWORD)-11 ? STD_OUT : STD_ERR; }
WINAPI BOOL k_SetStdHandle(DWORD n, HANDLE h) { (void)n; (void)h; return 1; }
WINAPI DWORD k_GetFileType(HANDLE h) { return (h == STD_IN || h == STD_OUT || h == STD_ERR) ? 2 : 1; }
WINAPI UINT k_SetHandleCount(UINT n) { return n; }
WINAPI BOOL k_SetCurrentDirectoryA(const char *p) { TRACE("SetCurrentDirectoryA(%s)", p); return 1; }
WINAPI HANDLE k_CreateFileA(const char *name, DWORD access, DWORD share, void *sa, DWORD disp, DWORD flags, HANDLE tmpl) {
    (void)share; (void)sa; (void)flags; (void)tmpl;
    char p[1024];
    host_path(name, p, sizeof p);
    int o = 0;
    if ((access & 0x80000000) && (access & 0x40000000)) o = O_RDWR;
    else if (access & 0x40000000) o = O_WRONLY;
    else o = O_RDONLY;
    switch (disp) {
    case 1: o |= O_CREAT | O_EXCL; break;  // CREATE_NEW
    case 2: o |= O_CREAT | O_TRUNC; break; // CREATE_ALWAYS
    case 3: break;                          // OPEN_EXISTING
    case 4: o |= O_CREAT; break;            // OPEN_ALWAYS
    case 5: o |= O_TRUNC; break;            // TRUNCATE_EXISTING
    }
    int fd = open(p, o, 0644);
    fprintf(stderr, "[host] CreateFileA(%s -> %s, acc=%#x, disp=%u) = %d\n", name, p, access, disp, fd);
    if (fd < 0) { g_last_error = 2; return (HANDLE)-1; }
    HANDLE h = new_handle(H_FILE);
    get_handle(h)->fd = fd;
    snprintf(get_handle(h)->name, sizeof get_handle(h)->name, "%s", name);
    return h;
}
WINAPI HANDLE k_CreateFileW(const WCHAR *name, DWORD a, DWORD s, void *sa, DWORD d, DWORD f, HANDLE t) {
    char n[520]; int i = 0;
    for (; name[i] && i < 519; i++) n[i] = (char)name[i];
    n[i] = 0;
    return k_CreateFileA(n, a, s, sa, d, f, t);
}
WINAPI BOOL k_ReadFile(HANDLE h, void *buf, DWORD n, DWORD *got, void *ov) {
    (void)ov;
    HObj *o = get_handle(h);
    if (!o || o->kind != H_FILE) { if (got) *got = 0; return 0; }
    ssize_t r = read(o->fd, buf, n);
    if (got) *got = r < 0 ? 0 : r;
    return r >= 0;
}
WINAPI BOOL k_WriteFile(HANDLE h, const void *buf, DWORD n, DWORD *put, void *ov) {
    (void)ov;
    if (h == STD_OUT || h == STD_ERR) { fwrite(buf, 1, n, stderr); if (put) *put = n; return 1; }
    HObj *o = get_handle(h);
    if (!o || o->kind != H_FILE) return 0;
    ssize_t r = write(o->fd, buf, n);
    if (put) *put = r < 0 ? 0 : r;
    return r >= 0;
}
WINAPI DWORD k_SetFilePointer(HANDLE h, LONG lo, LONG *hi, DWORD method) {
    HObj *o = get_handle(h);
    if (!o || o->kind != H_FILE) return 0xffffffff;
    off_t off = lo;
    if (hi) off |= (off_t)*hi << 32;
    off_t r = lseek(o->fd, off, method == 0 ? SEEK_SET : method == 1 ? SEEK_CUR : SEEK_END);
    if (hi) *hi = (LONG)(r >> 32);
    return (DWORD)r;
}
WINAPI DWORD k_GetFileSize(HANDLE h, DWORD *hi) {
    HObj *o = get_handle(h);
    struct stat st;
    if (!o || fstat(o->fd, &st)) return 0xffffffff;
    if (hi) *hi = (DWORD)((uint64_t)st.st_size >> 32);
    return (DWORD)st.st_size;
}
WINAPI BOOL k_FlushFileBuffers(HANDLE h) { (void)h; return 1; }
WINAPI BOOL k_CloseHandle(HANDLE h) {
    HObj *o = get_handle(h);
    if (!o) return 1;
    if (o->kind == H_FILE && o->fd >= 0) close(o->fd);
    o->kind = H_FREE;
    return 1;
}
WINAPI DWORD k_GetFileAttributesA(const char *n) {
    char p[1024]; struct stat st;
    host_path(n, p, sizeof p);
    if (stat(p, &st)) { g_last_error = 2; return 0xffffffff; }
    return S_ISDIR(st.st_mode) ? 0x10 : 0x80;
}
typedef struct {
    DWORD attr; uint64_t ctime, atime, wtime; DWORD sizehi, sizelo, r0, r1; char name[260]; char alt[14];
} __attribute__((packed)) FINDA;
int fnmatch_ci(const char *pat, const char *s);
static int find_next(HObj *o, FINDA *fd) {
    struct dirent *e;
    while ((e = readdir(o->dir))) {
        if (!fnmatch_ci(o->pattern, e->d_name)) continue;
        memset(fd, 0, sizeof *fd);
        snprintf(fd->name, sizeof fd->name, "%s", e->d_name);
        char full[1024]; struct stat st;
        snprintf(full, sizeof full, "%s/%s", o->dirpath, e->d_name);
        if (!stat(full, &st)) { fd->attr = S_ISDIR(st.st_mode) ? 0x10 : 0x80; fd->sizelo = st.st_size; }
        return 1;
    }
    return 0;
}
int fnmatch_ci(const char *pat, const char *s) {
    if (!*pat) return !*s;
    if (*pat == '*') { for (;; s++) { if (fnmatch_ci(pat + 1, s)) return 1; if (!*s) return 0; } }
    if (!*s) return 0;
    if (*pat == '?' || tolower((BYTE)*pat) == tolower((BYTE)*s)) return fnmatch_ci(pat + 1, s + 1);
    return 0;
}
WINAPI HANDLE k_FindFirstFileA(const char *pattern, FINDA *fd) {
    char p[1024];
    host_path(pattern, p, sizeof p);
    char *slash = strrchr(p, '/');
    HANDLE h = new_handle(H_FIND);
    HObj *o = get_handle(h);
    *slash = 0;
    snprintf(o->dirpath, sizeof o->dirpath, "%s", p);
    snprintf(o->pattern, sizeof o->pattern, "%s", slash + 1);
    o->dir = opendir(o->dirpath);
    fprintf(stderr, "[host] FindFirstFileA(%s)\n", pattern);
    if (!o->dir || !find_next(o, fd)) { if (o->dir) closedir(o->dir); o->kind = H_FREE; g_last_error = 2; return (HANDLE)-1; }
    return h;
}
WINAPI BOOL k_FindNextFileA(HANDLE h, FINDA *fd) { HObj *o = get_handle(h); if (!o || !find_next(o, fd)) { g_last_error = 18; return 0; } return 1; }
WINAPI BOOL k_FindClose(HANDLE h) { HObj *o = get_handle(h); if (o) { if (o->dir) closedir(o->dir); o->kind = H_FREE; } return 1; }
WINAPI HANDLE k_CreateFileMappingA(HANDLE f, void *sa, DWORD prot, DWORD hi, DWORD lo, const char *name) {
    (void)sa; (void)prot; (void)hi; (void)name;
    HObj *o = get_handle(f);
    if (!o) return 0;
    struct stat st; fstat(o->fd, &st);
    HANDLE h = new_handle(H_MAPPING);
    get_handle(h)->fd = dup(o->fd);
    get_handle(h)->mapsize = lo ? lo : st.st_size;
    fprintf(stderr, "[host] CreateFileMappingA(%s, %zu bytes)\n", o->name, get_handle(h)->mapsize);
    return h;
}
WINAPI void *k_MapViewOfFile(HANDLE m, DWORD acc, DWORD hi, DWORD lo, DWORD n) {
    (void)acc; (void)hi;
    HObj *o = get_handle(m);
    if (!o) return 0;
    size_t len = n ? n : o->mapsize - lo;
    void *p = mmap(0, len, PROT_READ, MAP_PRIVATE, o->fd, lo);
    return p == MAP_FAILED ? 0 : p;
}
WINAPI BOOL k_UnmapViewOfFile(void *p) { (void)p; return 1; }

// ---------------------------------------------------------------- resources (only the icon is used)
WINAPI void *k_FindResourceA(void *m, const char *n, const char *t) { (void)m; (void)n; (void)t; fprintf(stderr, "[host] FindResourceA\n"); return 0; }
WINAPI void *k_FindResourceW(void *m, const WCHAR *n, const WCHAR *t) { (void)m; (void)n; (void)t; fprintf(stderr, "[host] FindResourceW\n"); return 0; }
WINAPI void *k_LoadResource(void *m, void *r) { (void)m; (void)r; return 0; }
WINAPI void *k_LockResource(void *r) { (void)r; return 0; }
WINAPI DWORD k_SizeofResource(void *m, void *r) { (void)m; (void)r; return 0; }

// ---------------------------------------------------------------- generic COM objects
// Every COM object starts as an all-trapping vtable so that the first
// unimplemented method reports its interface and slot. Implemented methods are
// patched into the table.
typedef struct { void **vtbl; const char *iface; } ComObj;
static uint8_t *g_thunks; static size_t g_thunk_used;
static const char *g_trap_names[8192];
static int g_trap_slots[8192];
static int g_ntraps;
__attribute__((used)) static void trap_dispatch(int idx) {
    DIE("unimplemented: %s slot %d", g_trap_names[idx], g_trap_slots[idx]);
}
__attribute__((naked)) static void trap_entry(void) {
    __asm__ volatile("and $-16, %esp\n push %eax\n push %eax\n push %eax\n push %eax\n call trap_dispatch\n");
}
static void *make_trap(const char *name, int slot) {
    int idx = g_ntraps++;
    g_trap_names[idx] = name; g_trap_slots[idx] = slot;
    uint8_t *t = g_thunks + g_thunk_used;
    g_thunk_used += 16;
    t[0] = 0xb8; memcpy(t + 1, &idx, 4);              // mov eax, idx
    t[5] = 0xe9; int32_t rel = (int32_t)((uintptr_t)trap_entry - (uintptr_t)(t + 10));
    memcpy(t + 6, &rel, 4);                           // jmp trap_entry
    return t;
}
// One vtable per interface, shared by all of its objects; setup code patches
// the implemented slots idempotently.
static struct { const char *iface; void **vtbl; } g_vtbls[64];
static ComObj *com_new(const char *iface, int nslots, size_t extra) {
    ComObj *o = calloc(1, sizeof(ComObj) + extra);
    o->iface = iface;
    for (int k = 0; k < 64; k++) {
        if (g_vtbls[k].iface == iface) { o->vtbl = g_vtbls[k].vtbl; return o; }
        if (!g_vtbls[k].iface) {
            g_vtbls[k].iface = iface;
            g_vtbls[k].vtbl = calloc(nslots, sizeof(void *));
            for (int i = 0; i < nslots; i++) g_vtbls[k].vtbl[i] = make_trap(iface, i);
            o->vtbl = g_vtbls[k].vtbl;
            return o;
        }
    }
    DIE("too many interfaces");
}
WINAPI DWORD com_addref(ComObj *o) { (void)o; return 1; }
WINAPI DWORD com_release(ComObj *o) { (void)o; return 0; }
static void com_iunknown(ComObj *o) { o->vtbl[1] = (void *)com_addref; o->vtbl[2] = (void *)com_release; }

#define HWND_MAIN ((HANDLE)0x10010)
// ---------------------------------------------------------------- null Direct3D 8
// Rendering is discarded. Objects keep only what the game or the statically
// linked D3DX reads back: descriptions, levels, and lockable memory. Every lock
// returns one shared scratch buffer because pixel contents never feed gameplay.
static uint8_t *g_scratch;
#define SCRATCH_BYTES (4096u * 4096u * 4u)
typedef struct { void **vtbl; const char *iface; DWORD w, h, fmt, usage, pool, levels, type; void *parent; void *surf[16]; } D3DRes;
static ComObj *g_d3d, *g_dev;
static DWORD g_present_count;
static uint64_t g_presented_frames;
static void *res_new(const char *iface, int nslots) { return com_new(iface, nslots, sizeof(D3DRes) - sizeof(ComObj)); }
#define OK 0
WINAPI HRESULT r_ok0(void *t) { (void)t; return OK; }
WINAPI HRESULT r_ok1(void *t, DWORD a) { (void)t; (void)a; return OK; }
WINAPI HRESULT r_ok2(void *t, DWORD a, DWORD b) { (void)t; (void)a; (void)b; return OK; }
WINAPI HRESULT r_ok3(void *t, DWORD a, DWORD b, DWORD c) { (void)t; (void)a; (void)b; (void)c; return OK; }
WINAPI HRESULT r_ok4(void *t, DWORD a, DWORD b, DWORD c, DWORD d) { (void)t; (void)a; (void)b; (void)c; (void)d; return OK; }
WINAPI HRESULT r_ok5(void *t, DWORD a, DWORD b, DWORD c, DWORD d, DWORD e) { (void)t; (void)a; (void)b; (void)c; (void)d; (void)e; return OK; }
WINAPI HRESULT r_ok6(void *t, DWORD a, DWORD b, DWORD c, DWORD d, DWORD e, DWORD f) { (void)t; (void)a; (void)b; (void)c; (void)d; (void)e; (void)f; return OK; }

static uint8_t g_caps[212];
static void init_caps(void) {
    DWORD *c = (DWORD *)g_caps;
    memset(g_caps, 0, sizeof g_caps);
    c[0] = 1;                    // DeviceType HAL
    c[2] = 0x20000;              // Caps: D3DCAPS_READ_SCANLINE
    c[3] = 0xe0000000;           // Caps2
    c[5] = 0x8000000f;           // PresentationIntervals
    c[7] = 0x001bbef0;           // DevCaps (HWTRANSFORMANDLIGHT, ...)
    c[8] = 0x000e2ff2; c[9] = 0x07f7f1d1; c[10] = 0xff; c[11] = 0x1fff; c[12] = 0x1fff; c[13] = 0xff; c[14] = 0x000f4a08;
    c[15] = 0x0000ecc5;          // TextureCaps: no POW2 restriction
    c[16] = 0x03030700; c[17] = 0x03030300; c[18] = 0x03030300; c[19] = 0x3f; c[20] = 0x3f; c[21] = 0x1f;
    c[22] = 4096; c[23] = 4096; c[24] = 512; c[25] = 8192; c[26] = 4096; c[27] = 16;
    float f = 1e10f; memcpy(&c[28], &f, 4);
    f = -1e8f; memcpy(&c[29], &f, 4); memcpy(&c[30], &f, 4); f = 1e8f; memcpy(&c[31], &f, 4); memcpy(&c[32], &f, 4);
    c[34] = 0xff; c[35] = 0x00180008; c[36] = 0x03ffffff; c[37] = 8; c[38] = 8; c[39] = 0x13b; c[40] = 8; c[41] = 6;
    c[42] = 4; c[43] = 255; f = 256.0f; memcpy(&c[44], &f, 4); c[45] = 0xfffff; c[46] = 0xffffff; c[47] = 16; c[48] = 255;
    c[49] = 0xfffe0101;          // VertexShaderVersion 1.1
    c[50] = 256;
    c[51] = 0xffff0104;          // PixelShaderVersion 1.4
    f = 8.0f; memcpy(&c[52], &f, 4);
}

// IDirect3DSurface8
WINAPI HRESULT s_GetDesc(D3DRes *s, DWORD *d) { d[0] = s->fmt; d[1] = 1; d[2] = s->usage; d[3] = s->pool; d[4] = s->w * s->h * 4; d[5] = 0; d[6] = s->w; d[7] = s->h; return OK; }
WINAPI HRESULT s_LockRect(D3DRes *s, int *lr, const void *rect, DWORD f) { (void)rect; (void)f; lr[0] = (int)(s->w * 4); *(void **)(lr + 1) = g_scratch; return OK; }
WINAPI HRESULT s_GetDevice(D3DRes *s, void **out) { (void)s; *out = g_dev; return OK; }
WINAPI HRESULT s_GetContainer(D3DRes *s, const void *iid, void **out) { (void)iid; *out = s->parent; return s->parent ? OK : 0x8876086c; }
static D3DRes *surface_new(DWORD w, DWORD h, DWORD fmt, DWORD usage, DWORD pool, void *parent) {
    D3DRes *s = res_new("IDirect3DSurface8", 11);
    com_iunknown((ComObj *)s);
    s->w = w; s->h = h; s->fmt = fmt; s->usage = usage; s->pool = pool; s->parent = parent;
    s->vtbl[3] = (void *)s_GetDevice; s->vtbl[4] = (void *)r_ok4; s->vtbl[7] = (void *)s_GetContainer;
    s->vtbl[8] = (void *)s_GetDesc; s->vtbl[9] = (void *)s_LockRect; s->vtbl[10] = (void *)r_ok0;
    return s;
}
// IDirect3DTexture8
WINAPI DWORD t_GetLevelCount(D3DRes *t) { return t->levels; }
WINAPI DWORD t_GetType(D3DRes *t) { (void)t; return 3; }
WINAPI HRESULT t_GetLevelDesc(D3DRes *t, UINT l, DWORD *d) { if (l >= t->levels) return 0x8876086c; return s_GetDesc(t->surf[l], d); }
WINAPI HRESULT t_GetSurfaceLevel(D3DRes *t, UINT l, void **out) { if (l >= t->levels) return 0x8876086c; *out = t->surf[l]; return OK; }
WINAPI HRESULT t_LockRect(D3DRes *t, UINT l, int *lr, const void *r, DWORD f) { if (l >= t->levels) return 0x8876086c; return s_LockRect(t->surf[l], lr, r, f); }
WINAPI DWORD t_SetLOD(D3DRes *t, DWORD l) { (void)t; (void)l; return 0; }
static DWORD g_textures_created;
WINAPI HRESULT dv_CreateTexture(ComObj *d, UINT w, UINT h, UINT levels, DWORD usage, DWORD fmt, DWORD pool, void **out) {
    (void)d;
    D3DRes *t = res_new("IDirect3DTexture8", 19);
    com_iunknown((ComObj *)t);
    if (!levels) { levels = 1; for (UINT a = w, b = h; a > 1 || b > 1; a >>= 1, b >>= 1) levels++; }
    if (levels > 16) levels = 16;
    t->w = w; t->h = h; t->fmt = fmt; t->usage = usage; t->pool = pool; t->levels = levels;
    for (UINT i = 0; i < levels; i++) t->surf[i] = surface_new(w >> i ? w >> i : 1, h >> i ? h >> i : 1, fmt, usage, pool, t);
    t->vtbl[3] = (void *)s_GetDevice; t->vtbl[4] = (void *)r_ok4; t->vtbl[7] = (void *)r_ok1; t->vtbl[8] = (void *)r_ok0;
    t->vtbl[9] = (void *)r_ok0; t->vtbl[10] = (void *)t_GetType; t->vtbl[11] = (void *)t_SetLOD; t->vtbl[12] = (void *)r_ok0;
    t->vtbl[13] = (void *)t_GetLevelCount; t->vtbl[14] = (void *)t_GetLevelDesc; t->vtbl[15] = (void *)t_GetSurfaceLevel;
    t->vtbl[16] = (void *)t_LockRect; t->vtbl[17] = (void *)r_ok1; t->vtbl[18] = (void *)r_ok1;
    g_textures_created++;
    *out = t;
    return OK;
}
// IDirect3DVertexBuffer8 / IndexBuffer8
WINAPI HRESULT vb_Lock(D3DRes *b, UINT off, UINT n, void **out, DWORD f) { (void)b; (void)off; (void)n; (void)f; *out = g_scratch; return OK; }
WINAPI HRESULT vb_GetDesc(D3DRes *b, DWORD *d) { d[0] = b->fmt; d[1] = 6; d[2] = b->usage; d[3] = b->pool; d[4] = b->w; d[5] = b->h; return OK; }
static HRESULT buffer_new(const char *iface, UINT len, DWORD usage, DWORD fvf, DWORD pool, void **out) {
    D3DRes *b = res_new(iface, 14);
    com_iunknown((ComObj *)b);
    b->w = len; b->usage = usage; b->h = fvf; b->pool = pool; b->fmt = 100;
    b->vtbl[3] = (void *)s_GetDevice; b->vtbl[11] = (void *)vb_Lock; b->vtbl[12] = (void *)r_ok0; b->vtbl[13] = (void *)vb_GetDesc;
    *out = b;
    return OK;
}
WINAPI HRESULT dv_CreateVertexBuffer(ComObj *d, UINT len, DWORD usage, DWORD fvf, DWORD pool, void **out) { (void)d; return buffer_new("IDirect3DVertexBuffer8", len, usage, fvf, pool, out); }
WINAPI HRESULT dv_CreateIndexBuffer(ComObj *d, UINT len, DWORD usage, DWORD fmt, DWORD pool, void **out) { (void)d; return buffer_new("IDirect3DIndexBuffer8", len, usage, fmt, pool, out); }
// IDirect3DDevice8
static D3DRes *g_backbuffer, *g_depth, *g_rt;
WINAPI HRESULT dv_GetDirect3D(ComObj *d, void **out) { (void)d; *out = g_d3d; return OK; }
WINAPI HRESULT dv_GetDeviceCaps(ComObj *d, void *c) { (void)d; memcpy(c, g_caps, sizeof g_caps); return OK; }
WINAPI HRESULT dv_GetDisplayMode(ComObj *d, DWORD *m) { (void)d; m[0] = 1024; m[1] = 768; m[2] = 60; m[3] = 22; return OK; }
WINAPI HRESULT dv_GetCreationParameters(ComObj *d, DWORD *p) { (void)d; p[0] = 0; p[1] = 1; p[2] = (DWORD)(uintptr_t)HWND_MAIN; p[3] = 0x40; return OK; }
WINAPI DWORD dv_GetAvailableTextureMem(ComObj *d) { (void)d; return 512u << 20; }
WINAPI HRESULT dv_Present(ComObj *d, const void *a, const void *b, void *w, const void *r) { (void)d; (void)a; (void)b; (void)w; (void)r; g_present_count++; g_presented_frames = g_frame; return OK; }
WINAPI HRESULT dv_GetBackBuffer(ComObj *d, UINT i, DWORD t, void **out) { (void)d; (void)i; (void)t; *out = g_backbuffer; return OK; }
WINAPI HRESULT dv_CreateSurface4(ComObj *d, UINT w, UINT h, DWORD fmt, DWORD x, void **out) {
    (void)d; (void)x;
    *out = surface_new(w, h, fmt, 0, 0, 0);
    return OK;
}
WINAPI HRESULT dv_CreateRenderTarget(ComObj *d, UINT w, UINT h, DWORD fmt, DWORD ms, BOOL lockable, void **out) { (void)lockable; return dv_CreateSurface4(d, w, h, fmt, ms, out); }
WINAPI HRESULT dv_CreateImageSurface(ComObj *d, UINT w, UINT h, DWORD fmt, void **out) { (void)d; *out = surface_new(w, h, fmt, 0, 2, 0); return OK; }
WINAPI HRESULT dv_SetRenderTarget(ComObj *d, void *rt, void *ds) { (void)d; if (rt) g_rt = rt; (void)ds; return OK; }
WINAPI HRESULT dv_GetRenderTarget(ComObj *d, void **out) { (void)d; *out = g_rt; return OK; }
WINAPI HRESULT dv_GetDepthStencilSurface(ComObj *d, void **out) { (void)d; *out = g_depth; return OK; }
static uint8_t g_viewport[24], g_transforms[512][64];
static DWORD g_render_state[256], g_tss[8][32], g_vshader, g_pshader, g_next_shader = 1;
static void *g_textures[8];
WINAPI HRESULT dv_SetViewport(ComObj *d, const void *v) { (void)d; memcpy(g_viewport, v, 24); return OK; }
WINAPI HRESULT dv_GetViewport(ComObj *d, void *v) { (void)d; memcpy(v, g_viewport, 24); return OK; }
WINAPI HRESULT dv_SetTransform(ComObj *d, DWORD s, const void *m) { (void)d; memcpy(g_transforms[s & 511], m, 64); return OK; }
WINAPI HRESULT dv_GetTransform(ComObj *d, DWORD s, void *m) { (void)d; memcpy(m, g_transforms[s & 511], 64); return OK; }
WINAPI HRESULT dv_SetRenderState(ComObj *d, DWORD s, DWORD v) { (void)d; g_render_state[s & 255] = v; return OK; }
WINAPI HRESULT dv_GetRenderState(ComObj *d, DWORD s, DWORD *v) { (void)d; *v = g_render_state[s & 255]; return OK; }
WINAPI HRESULT dv_GetTexture(ComObj *d, DWORD st, void **out) { (void)d; *out = g_textures[st & 7]; return OK; }
WINAPI HRESULT dv_SetTexture(ComObj *d, DWORD st, void *t) { (void)d; g_textures[st & 7] = t; return OK; }
WINAPI HRESULT dv_GetTSS(ComObj *d, DWORD st, DWORD ty, DWORD *v) { (void)d; *v = g_tss[st & 7][ty & 31]; return OK; }
WINAPI HRESULT dv_SetTSS(ComObj *d, DWORD st, DWORD ty, DWORD v) { (void)d; g_tss[st & 7][ty & 31] = v; return OK; }
WINAPI HRESULT dv_ValidateDevice(ComObj *d, DWORD *n) { (void)d; *n = 1; return OK; }
WINAPI HRESULT dv_CreateShader4(ComObj *d, const void *a, const void *b, DWORD *h, DWORD u) { (void)d; (void)a; (void)b; (void)u; *h = 0x1000 + g_next_shader++; return OK; }
WINAPI HRESULT dv_CreatePixelShader(ComObj *d, const void *f, DWORD *h) { (void)d; (void)f; *h = 0x2000 + g_next_shader++; return OK; }
WINAPI HRESULT dv_SetVertexShader(ComObj *d, DWORD h) { (void)d; g_vshader = h; return OK; }
WINAPI HRESULT dv_GetVertexShader(ComObj *d, DWORD *h) { (void)d; *h = g_vshader; return OK; }
WINAPI HRESULT dv_SetPixelShader(ComObj *d, DWORD h) { (void)d; g_pshader = h; return OK; }
WINAPI HRESULT dv_GetPixelShader(ComObj *d, DWORD *h) { (void)d; *h = g_pshader; return OK; }
WINAPI HRESULT dv_GetStreamSource(ComObj *d, UINT n, void **vb, UINT *stride) { (void)d; (void)n; *vb = 0; *stride = 0; return OK; }
WINAPI HRESULT dv_GetIndices(ComObj *d, void **ib, UINT *base) { (void)d; *ib = 0; *base = 0; return OK; }
WINAPI HRESULT dv_CreateStateBlock(ComObj *d, DWORD t, DWORD *tok) { (void)d; (void)t; *tok = 0x3000 + g_next_shader++; return OK; }
WINAPI HRESULT dv_EndStateBlock(ComObj *d, DWORD *tok) { (void)d; *tok = 0x3000 + g_next_shader++; return OK; }
WINAPI HRESULT dv_GetGammaRamp(ComObj *d, void *r) { (void)d; memset(r, 0, 1536); return OK; }
WINAPI void dv_SetGammaRamp(ComObj *d, DWORD f, const void *r) { (void)d; (void)f; (void)r; }

static ComObj *device_new(void) {
    ComObj *d = com_new("IDirect3DDevice8", 97, 0);
    com_iunknown(d);
    void **v = d->vtbl;
    v[3] = (void *)r_ok0; v[4] = (void *)dv_GetAvailableTextureMem; v[5] = (void *)r_ok1; v[6] = (void *)dv_GetDirect3D;
    v[7] = (void *)dv_GetDeviceCaps; v[8] = (void *)dv_GetDisplayMode; v[9] = (void *)dv_GetCreationParameters;
    v[10] = (void *)r_ok3; v[11] = (void *)r_ok3; v[12] = (void *)r_ok1; v[14] = (void *)r_ok1; v[15] = (void *)dv_Present;
    v[16] = (void *)dv_GetBackBuffer; v[18] = (void *)dv_SetGammaRamp; v[19] = (void *)dv_GetGammaRamp; v[20] = (void *)dv_CreateTexture;
    v[23] = (void *)dv_CreateVertexBuffer; v[24] = (void *)dv_CreateIndexBuffer;
    v[25] = (void *)dv_CreateRenderTarget; v[26] = (void *)dv_CreateSurface4; v[27] = (void *)dv_CreateImageSurface;
    v[28] = (void *)r_ok5; v[29] = (void *)r_ok2; v[30] = (void *)r_ok1; v[31] = (void *)dv_SetRenderTarget;
    v[32] = (void *)dv_GetRenderTarget; v[33] = (void *)dv_GetDepthStencilSurface; v[34] = (void *)r_ok0; v[35] = (void *)r_ok0;
    v[36] = (void *)r_ok6; v[37] = (void *)dv_SetTransform; v[38] = (void *)dv_GetTransform; v[39] = (void *)r_ok2;
    v[40] = (void *)dv_SetViewport; v[41] = (void *)dv_GetViewport; v[42] = (void *)r_ok1; v[43] = (void *)r_ok1;
    v[44] = (void *)r_ok2; v[45] = (void *)r_ok2; v[46] = (void *)r_ok2; v[47] = (void *)r_ok2; v[48] = (void *)r_ok2; v[49] = (void *)r_ok2;
    v[50] = (void *)dv_SetRenderState; v[51] = (void *)dv_GetRenderState; v[52] = (void *)r_ok0; v[53] = (void *)dv_EndStateBlock;
    v[54] = (void *)r_ok1; v[55] = (void *)r_ok1; v[56] = (void *)r_ok1; v[57] = (void *)dv_CreateStateBlock; v[58] = (void *)r_ok1; v[59] = (void *)r_ok1;
    v[60] = (void *)dv_GetTexture; v[61] = (void *)dv_SetTexture; v[62] = (void *)dv_GetTSS; v[63] = (void *)dv_SetTSS;
    v[64] = (void *)dv_ValidateDevice; v[66] = (void *)r_ok2; v[67] = (void *)r_ok2; v[68] = (void *)r_ok1;
    v[70] = (void *)r_ok3; v[71] = (void *)r_ok4; v[72] = (void *)r_ok4; v[73] = (void *)r_ok6 /* 8 args, see below */;
    v[75] = (void *)dv_CreateShader4; v[76] = (void *)dv_SetVertexShader; v[77] = (void *)dv_GetVertexShader; v[78] = (void *)r_ok1;
    v[79] = (void *)r_ok3; v[80] = (void *)r_ok3; v[83] = (void *)r_ok3; v[84] = (void *)dv_GetStreamSource; v[85] = (void *)r_ok2;
    v[86] = (void *)dv_GetIndices; v[87] = (void *)dv_CreatePixelShader; v[88] = (void *)dv_SetPixelShader;
    v[89] = (void *)dv_GetPixelShader; v[90] = (void *)r_ok1; v[91] = (void *)r_ok3; v[92] = (void *)r_ok3;
    v[73] = make_trap("IDirect3DDevice8::DrawIndexedPrimitiveUP", 73);
    return d;
}
// IDirect3D8
WINAPI UINT d3_GetAdapterCount(ComObj *o) { (void)o; return 1; }
WINAPI HRESULT d3_GetAdapterIdentifier(ComObj *o, UINT a, DWORD f, void *id) { (void)o; (void)a; (void)f; memset(id, 0, 1112); strcpy(id, "null"); return OK; }
WINAPI UINT d3_GetAdapterModeCount(ComObj *o, UINT a) { (void)o; (void)a; return 1; }
WINAPI HRESULT d3_EnumAdapterModes(ComObj *o, UINT a, UINT m, DWORD *mode) { (void)o; (void)a; (void)m; return dv_GetDisplayMode(0, mode); }
WINAPI HRESULT d3_GetAdapterDisplayMode(ComObj *o, UINT a, DWORD *mode) { (void)o; (void)a; return dv_GetDisplayMode(0, mode); }
WINAPI HRESULT d3_GetDeviceCaps(ComObj *o, UINT a, DWORD t, void *c) { (void)o; (void)a; (void)t; memcpy(c, g_caps, sizeof g_caps); return OK; }
WINAPI HRESULT d3_CreateDevice(ComObj *o, UINT a, DWORD t, HANDLE w, DWORD flags, DWORD *pp, void **out) {
    (void)o; (void)a; (void)t; (void)w;
    fprintf(stderr, "[host] CreateDevice(flags=%#x, %ux%u fmt %u)\n", flags, pp[0], pp[1], pp[2]);
    if (!(flags & 0x2)) { // !D3DCREATE_FPU_PRESERVE: Direct3D drops x87 precision to 24 bits
        uint16_t cw;
        __asm__ volatile("fnstcw %0" : "=m"(cw));
        cw = (cw & ~0x0f3f) | 0x003f;
        __asm__ volatile("fldcw %0" ::"m"(cw));
        fprintf(stderr, "[host] x87 control word set to %#x\n", cw);
    }
    g_dev = device_new();
    g_backbuffer = surface_new(pp[0], pp[1], pp[2], 1, 0, 0);
    g_depth = surface_new(pp[0], pp[1], 80, 2, 0, 0);
    g_rt = g_backbuffer;
    *out = g_dev;
    return OK;
}
WINAPI void *d_Direct3DCreate8(UINT sdk) {
    fprintf(stderr, "[host] Direct3DCreate8(%u)\n", sdk);
    init_caps();
    g_scratch = mmap(0, SCRATCH_BYTES, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS | MAP_NORESERVE, -1, 0);
    ComObj *o = com_new("IDirect3D8", 16, 0);
    com_iunknown(o);
    void **v = o->vtbl;
    v[3] = (void *)r_ok1; v[4] = (void *)d3_GetAdapterCount; v[5] = (void *)d3_GetAdapterIdentifier;
    v[6] = (void *)d3_GetAdapterModeCount; v[7] = (void *)d3_EnumAdapterModes; v[8] = (void *)d3_GetAdapterDisplayMode;
    v[9] = (void *)r_ok5; v[10] = (void *)r_ok6; v[11] = (void *)r_ok4; v[12] = (void *)r_ok5; v[13] = (void *)d3_GetDeviceCaps;
    v[15] = (void *)d3_CreateDevice;
    g_d3d = o;
    return o;
}

// ---------------------------------------------------------------- DirectInput 8 keyboard
// The keyboard state is supplied by the host controller each frame (DIK codes).
static uint8_t g_keys[256];
WINAPI HRESULT di_GetDeviceState(ComObj *d, DWORD n, void *buf) { (void)d; memcpy(buf, g_keys, n < 256 ? n : 256); return OK; }
WINAPI HRESULT di_CreateDevice(ComObj *o, const void *guid, void **out, void *outer) {
    (void)o; (void)guid; (void)outer;
    ComObj *d = com_new("IDirectInputDevice8A", 32, 0);
    com_iunknown(d);
    void **v = d->vtbl;
    v[3] = (void *)r_ok1; v[5] = (void *)r_ok2; v[6] = (void *)r_ok2; v[7] = (void *)r_ok0; v[8] = (void *)r_ok0;
    v[9] = (void *)di_GetDeviceState; v[11] = (void *)r_ok1; v[12] = (void *)r_ok1; v[13] = (void *)r_ok2; v[25] = (void *)r_ok0;
    *out = d;
    return OK;
}
WINAPI HRESULT di_EnumDevices(ComObj *o, DWORD type, void *cb, void *ref, DWORD flags) { (void)o; (void)type; (void)cb; (void)ref; (void)flags; return OK; }
WINAPI HRESULT i_DirectInput8Create(void *inst, DWORD ver, const void *iid, void **out, void *outer) {
    (void)inst; (void)iid; (void)outer;
    fprintf(stderr, "[host] DirectInput8Create(%#x)\n", ver);
    ComObj *o = com_new("IDirectInput8A", 11, 0);
    com_iunknown(o);
    o->vtbl[3] = (void *)di_CreateDevice; o->vtbl[4] = (void *)di_EnumDevices;
    *out = o;
    return 0;
}
// ---------------------------------------------------------------- null DirectSound 8
// Audio is discarded; buffers lock into the shared scratch memory.
WINAPI HRESULT ds_GetStatus(ComObj *b, DWORD *s) { (void)b; *s = 0; return OK; }
WINAPI HRESULT ds_GetCurrentPosition(ComObj *b, DWORD *p, DWORD *w) { (void)b; if (p) *p = 0; if (w) *w = 0; return OK; }
WINAPI HRESULT ds_Lock(ComObj *b, DWORD off, DWORD n, void **p1, DWORD *n1, void **p2, DWORD *n2, DWORD f) {
    (void)b; (void)off; (void)f;
    if (n > SCRATCH_BYTES) n = SCRATCH_BYTES;
    *p1 = g_scratch; *n1 = n;
    if (p2) *p2 = 0;
    if (n2) *n2 = 0;
    return OK;
}
WINAPI HRESULT ds_GetVolume(ComObj *b, LONG *v) { (void)b; *v = 0; return OK; }
WINAPI HRESULT ds_GetFrequency(ComObj *b, DWORD *v) { (void)b; *v = 44100; return OK; }
WINAPI HRESULT ds_GetCaps(ComObj *b, DWORD *c) { (void)b; DWORD n = c[0]; memset(c, 0, n); c[0] = n; return OK; }
static ComObj *dsbuffer_new(void) {
    ComObj *b = com_new("IDirectSoundBuffer8", 24, 0);
    com_iunknown(b);
    void **v = b->vtbl;
    v[0] = (void *)r_ok2; // QueryInterface handled below
    v[3] = (void *)ds_GetCaps; v[4] = (void *)ds_GetCurrentPosition; v[5] = (void *)r_ok3; v[6] = (void *)ds_GetVolume;
    v[7] = (void *)ds_GetVolume; v[8] = (void *)ds_GetFrequency; v[9] = (void *)ds_GetStatus; v[10] = (void *)r_ok2;
    v[11] = (void *)ds_Lock; v[12] = (void *)r_ok3; v[13] = (void *)r_ok1; v[14] = (void *)r_ok1; v[15] = (void *)r_ok1;
    v[16] = (void *)r_ok1; v[17] = (void *)r_ok1; v[18] = (void *)r_ok0; v[19] = (void *)r_ok4; v[20] = (void *)r_ok0;
    return b;
}
WINAPI HRESULT dsb_QueryInterface(ComObj *b, const void *iid, void **out) { (void)iid; *out = b; return OK; }
WINAPI HRESULT ds_CreateSoundBuffer(ComObj *d, const void *desc, void **out, void *outer) {
    (void)d; (void)desc; (void)outer;
    ComObj *b = dsbuffer_new();
    b->vtbl[0] = (void *)dsb_QueryInterface;
    *out = b;
    return OK;
}
WINAPI HRESULT ds_Duplicate(ComObj *d, void *src, void **out) { return ds_CreateSoundBuffer(d, src, out, 0); }
WINAPI HRESULT ds_GetSpeakerConfig(ComObj *d, DWORD *c) { (void)d; *c = 4; return OK; }
static ComObj *dsound_new(void) {
    ComObj *d = com_new("IDirectSound8", 12, 0);
    com_iunknown(d);
    void **v = d->vtbl;
    v[3] = (void *)ds_CreateSoundBuffer; v[4] = (void *)ds_GetCaps; v[5] = (void *)ds_Duplicate; v[6] = (void *)r_ok2;
    v[7] = (void *)r_ok0; v[8] = (void *)ds_GetSpeakerConfig; v[9] = (void *)r_ok1; v[10] = (void *)r_ok1; v[11] = (void *)r_ok1;
    return d;
}
// ---------------------------------------------------------------- ole32
WINAPI HRESULT o_CoInitialize(void *r) { (void)r; return 0; }
WINAPI void o_CoUninitialize(void) {}
WINAPI HRESULT o_CoCreateInstance(const BYTE *clsid, void *outer, DWORD ctx, const BYTE *iid, void **out) {
    (void)outer; (void)ctx; (void)iid;
    fprintf(stderr, "[host] CoCreateInstance(clsid %02x%02x%02x%02x...)\n", clsid[3], clsid[2], clsid[1], clsid[0]);
    static const BYTE dsound8[4] = {0x3f, 0xcc, 0x01, 0x39};
    if (!memcmp(clsid, dsound8, 4)) { *out = dsound_new(); return 0; }
    *out = 0;
    return 0x80040154; // REGDB_E_CLASSNOTREG
}

// ---------------------------------------------------------------- user32 / message loop
typedef LONG(WINAPI *WNDPROC)(HANDLE, UINT, DWORD, LONG);
static WNDPROC g_wndproc;
typedef struct { UINT cbSize, style; WNDPROC proc; int cls, wnd; HANDLE inst, icon, cursor, brush; const char *menu, *cls_name; HANDLE iconsm; } WNDCLASSEXA;
WINAPI WORD u_RegisterClassExA(const WNDCLASSEXA *wc) { g_wndproc = wc->proc; return 0xc001; }
WINAPI HANDLE u_CreateWindowExA(DWORD ex, const char *cls, const char *title, DWORD style, int x, int y, int w, int h,
                                HANDLE parent, HANDLE menu, HANDLE inst, void *param) {
    (void)ex; (void)cls; (void)title; (void)style; (void)x; (void)y; (void)w; (void)h; (void)parent; (void)menu; (void)inst; (void)param;
    // Windows sends WM_CREATE synchronously; the game's WndProc sets its
    // initialization flag there and WinMain busy-waits on it.
    g_wndproc(HWND_MAIN, 0x0001, 0, 0);
    return HWND_MAIN;
}
WINAPI BOOL u_ShowWindow(HANDLE h, int c) { (void)h; (void)c; return 1; }
WINAPI BOOL u_UpdateWindow(HANDLE h) { (void)h; return 1; }
WINAPI BOOL u_DestroyWindow(HANDLE h) { (void)h; return 1; }
WINAPI LONG u_DefWindowProcA(HANDLE h, UINT m, DWORD w, LONG l) { (void)h; (void)m; (void)w; (void)l; return 0; }
WINAPI void u_PostQuitMessage(int c) { fprintf(stderr, "[host] PostQuitMessage(%d)\n", c); exit(c); }
static uint64_t g_max_frames = 600;
__attribute__((used)) WINAPI BOOL u_PeekMessageA(void *msg, HANDLE h, UINT a, UINT b, UINT r) {
    (void)msg; (void)h; (void)a; (void)b; (void)r;
    frame_boundary();
    return 0;
}
WINAPI BOOL u_GetMessageA(void *msg, HANDLE h, UINT a, UINT b) { (void)msg; (void)h; (void)a; (void)b; return 0; }
WINAPI BOOL u_TranslateMessage(const void *m) { (void)m; return 0; }
WINAPI LONG u_DispatchMessageA(const void *m) { (void)m; return 0; }
WINAPI int u_GetSystemMetrics(int i) { return i == 0 ? 1024 : i == 1 ? 768 : 4; }
WINAPI HANDLE u_LoadIconA(HANDLE i, const char *n) { (void)i; (void)n; return (HANDLE)0x20001; }
WINAPI HANDLE u_LoadCursorA(HANDLE i, const char *n) { (void)i; (void)n; return (HANDLE)0x20002; }
WINAPI BOOL u_SetWindowPos(HANDLE h, HANDLE a, int x, int y, int cx, int cy, UINT f) { (void)h; (void)a; (void)x; (void)y; (void)cx; (void)cy; (void)f; return 1; }
WINAPI int u_ShowCursor(BOOL s) { (void)s; return 0; }
WINAPI int u_MessageBoxA(HANDLE h, const char *text, const char *cap, UINT t) { (void)h; (void)t; fprintf(stderr, "[host] MessageBoxA(%s: %s)\n", cap ? cap : "", text ? text : ""); return 1; }
WINAPI BOOL u_SetRect(LONG *r, int a, int b, int c, int d) { r[0] = a; r[1] = b; r[2] = c; r[3] = d; return 1; }
WINAPI HANDLE u_GetDC(HANDLE h) { (void)h; return (HANDLE)0x30001; }
WINAPI int u_ReleaseDC(HANDLE h, HANDLE dc) { (void)h; (void)dc; return 1; }
WINAPI int u_DrawTextA(HANDLE dc, const char *s, int n, void *r, UINT f) { (void)dc; (void)s; (void)n; (void)r; (void)f; return 16; }
WINAPI int u_DrawTextW(HANDLE dc, const WCHAR *s, int n, void *r, UINT f) { (void)dc; (void)s; (void)n; (void)r; (void)f; return 16; }

// ---------------------------------------------------------------- gdi32 (text rasterization only)
WINAPI HANDLE g_CreateCompatibleDC(HANDLE dc) { (void)dc; return (HANDLE)0x30002; }
WINAPI BOOL g_DeleteDC(HANDLE dc) { (void)dc; return 1; }
WINAPI HANDLE g_CreateDIBSection(HANDLE dc, const void *bmi, UINT u, void **bits, HANDLE s, DWORD o) {
    (void)dc; (void)u; (void)s; (void)o;
    const LONG *h = bmi;
    size_t n = (size_t)labs(h[1]) * labs(h[2]) * 4 + 4096;
    *bits = calloc(1, n);
    return (HANDLE)0x40001;
}
WINAPI int g_SetBkMode(HANDLE dc, int m) { (void)dc; (void)m; return 1; }
WINAPI DWORD g_SetBkColor(HANDLE dc, DWORD c) { (void)dc; (void)c; return 0; }
WINAPI DWORD g_SetTextColor(HANDLE dc, DWORD c) { (void)dc; (void)c; return 0; }
WINAPI HANDLE g_CreateFontIndirectA(const void *lf) { (void)lf; return (HANDLE)0x50001; }
WINAPI HANDLE g_CreateFontA(int h, int w, int e, int o, int wt, DWORD i, DWORD u, DWORD s, DWORD cs, DWORD op, DWORD cp, DWORD q, DWORD pf, const char *face) {
    (void)h; (void)w; (void)e; (void)o; (void)wt; (void)i; (void)u; (void)s; (void)cs; (void)op; (void)cp; (void)q; (void)pf; (void)face;
    return (HANDLE)0x50002;
}
WINAPI int g_GetObjectA(HANDLE h, int n, void *out) { (void)h; memset(out, 0, n); return n; }
WINAPI HANDLE g_GetStockObject(int i) { (void)i; return (HANDLE)0x60001; }
WINAPI HANDLE g_SelectObject(HANDLE dc, HANDLE o) { (void)dc; (void)o; return (HANDLE)0x60002; }
WINAPI BOOL g_DeleteObject(HANDLE o) { (void)o; return 1; }
WINAPI DWORD g_GetGlyphOutlineA(HANDLE dc, UINT ch, UINT fmt, void *gm, DWORD n, void *buf, const void *mat) {
    (void)dc; (void)ch; (void)fmt; (void)mat;
    // Empty 1x1 glyph: rendering only.
    if (gm) { memset(gm, 0, 20); ((DWORD *)gm)[0] = 1; ((DWORD *)gm)[1] = 1; ((short *)gm)[8] = 8; }
    if (n && buf) memset(buf, 0, n);
    return 4;
}
WINAPI BOOL g_GetTextMetricsA(HANDLE dc, void *tm) { (void)dc; memset(tm, 0, 53); ((LONG *)tm)[0] = 16; ((LONG *)tm)[1] = 14; ((LONG *)tm)[5] = 8; return 1; }

// ---------------------------------------------------------------- winmm mmio / advapi32
WINAPI HANDLE w_mmioOpenA(char *f, void *info, DWORD flags) { fprintf(stderr, "[host] mmioOpenA(%s, %#x)\n", f ? f : "(mem)", flags); (void)info; return 0; }
WINAPI UINT w_mmioClose(HANDLE h, UINT f) { (void)h; (void)f; return 0; }
WINAPI LONG w_mmioRead(HANDLE h, char *b, LONG n) { (void)h; (void)b; (void)n; return -1; }
WINAPI UINT w_mmioDescend(HANDLE h, void *a, const void *b, UINT f) { (void)h; (void)a; (void)b; (void)f; return 1; }
WINAPI UINT w_mmioAscend(HANDLE h, void *a, UINT f) { (void)h; (void)a; (void)f; return 0; }
WINAPI LONG a_RegOpenKeyA(HANDLE k, const char *s, HANDLE *out) { (void)k; fprintf(stderr, "[host] RegOpenKeyA(%s)\n", s); *out = 0; return 2; }
WINAPI LONG a_RegQueryValueExA(HANDLE k, const char *n, DWORD *r, DWORD *t, BYTE *d, DWORD *c) { (void)k; (void)n; (void)r; (void)t; (void)d; (void)c; return 2; }
WINAPI LONG a_RegCloseKey(HANDLE k) { (void)k; return 0; }

// ---------------------------------------------------------------- export table
typedef struct { const char *name; void *fn; } Export;
#define E(n, f) { n, (void *)f }
static const Export g_exports[] = {
    E("HeapCreate", k_HeapCreate), E("HeapDestroy", k_HeapDestroy), E("GetProcessHeap", k_GetProcessHeap),
    E("HeapAlloc", k_HeapAlloc), E("HeapFree", k_HeapFree), E("HeapReAlloc", k_HeapReAlloc), E("HeapSize", k_HeapSize),
    E("VirtualAlloc", k_VirtualAlloc), E("VirtualFree", k_VirtualFree), E("VirtualQuery", k_VirtualQuery), E("VirtualProtect", k_VirtualProtect),
    E("TlsAlloc", k_TlsAlloc), E("TlsFree", k_TlsFree), E("TlsGetValue", k_TlsGetValue), E("TlsSetValue", k_TlsSetValue),
    E("InitializeCriticalSection", k_InitializeCriticalSection), E("EnterCriticalSection", k_EnterCriticalSection),
    E("LeaveCriticalSection", k_LeaveCriticalSection), E("DeleteCriticalSection", k_DeleteCriticalSection),
    E("InterlockedExchange", k_InterlockedExchange), E("GetLastError", k_GetLastError), E("SetLastError", k_SetLastError),
    E("GetCurrentThreadId", k_GetCurrentThreadId), E("GetCurrentProcessId", k_GetCurrentProcessId),
    E("GetCurrentThread", k_GetCurrentThread), E("GetCurrentProcess", k_GetCurrentProcess),
    E("CreateThread", k_CreateThread), E("SetThreadPriority", k_SetThreadPriority), E("TerminateThread", k_TerminateThread),
    E("CreateEventA", k_CreateEventA), E("SetEvent", k_SetEvent), E("WaitForSingleObject", k_WaitForSingleObject), E("Sleep", k_Sleep),
    E("GetVersionExA", k_GetVersionExA), E("GetCommandLineA", k_GetCommandLineA), E("GetStartupInfoA", k_GetStartupInfoA),
    E("GetEnvironmentStringsW", k_GetEnvironmentStringsW), E("GetEnvironmentStrings", k_GetEnvironmentStrings),
    E("FreeEnvironmentStringsW", k_FreeEnvironmentStringsW), E("FreeEnvironmentStringsA", k_FreeEnvironmentStringsA),
    E("SetEnvironmentVariableA", k_SetEnvironmentVariableA), E("GetModuleFileNameA", k_GetModuleFileNameA),
    E("GetModuleHandleA", k_GetModuleHandleA), E("LoadLibraryA", k_LoadLibraryA), E("GetProcAddress", k_GetProcAddress),
    E("ExitProcess", k_ExitProcess), E("TerminateProcess", k_TerminateProcess), E("FatalAppExitA", k_FatalAppExitA),
    E("RaiseException", k_RaiseException), E("RtlUnwind", k_RtlUnwind), E("SetUnhandledExceptionFilter", k_SetUnhandledExceptionFilter),
    E("UnhandledExceptionFilter", k_UnhandledExceptionFilter), E("IsProcessorFeaturePresent", k_IsProcessorFeaturePresent),
    E("GetSystemInfo", k_GetSystemInfo), E("SetConsoleCtrlHandler", k_SetConsoleCtrlHandler),
    E("IsBadReadPtr", k_IsBadReadPtr), E("IsBadWritePtr", k_IsBadWritePtr), E("IsBadCodePtr", k_IsBadCodePtr),
    E("GetTickCount", k_GetTickCount), E("QueryPerformanceCounter", k_QueryPerformanceCounter),
    E("GetSystemTimeAsFileTime", k_GetSystemTimeAsFileTime), E("GetTimeZoneInformation", k_GetTimeZoneInformation),
    E("GetDateFormatA", k_GetDateFormatA), E("GetTimeFormatA", k_GetTimeFormatA),
    E("GetACP", k_GetACP), E("GetOEMCP", k_GetOEMCP), E("IsValidCodePage", k_IsValidCodePage), E("GetCPInfo", k_GetCPInfo),
    E("GetUserDefaultLCID", k_GetUserDefaultLCID), E("IsValidLocale", k_IsValidLocale), E("EnumSystemLocalesA", k_EnumSystemLocalesA),
    E("GetLocaleInfoA", k_GetLocaleInfoA), E("GetLocaleInfoW", k_GetLocaleInfoW),
    E("MultiByteToWideChar", k_MultiByteToWideChar), E("WideCharToMultiByte", k_WideCharToMultiByte),
    E("GetStringTypeW", k_GetStringTypeW), E("GetStringTypeA", k_GetStringTypeA), E("LCMapStringW", k_LCMapStringW),
    E("LCMapStringA", k_LCMapStringA), E("CompareStringA", k_CompareStringA), E("CompareStringW", k_CompareStringW),
    E("GetStdHandle", k_GetStdHandle), E("SetStdHandle", k_SetStdHandle), E("GetFileType", k_GetFileType), E("SetHandleCount", k_SetHandleCount),
    E("SetCurrentDirectoryA", k_SetCurrentDirectoryA), E("CreateFileA", k_CreateFileA), E("CreateFileW", k_CreateFileW),
    E("ReadFile", k_ReadFile), E("WriteFile", k_WriteFile), E("SetFilePointer", k_SetFilePointer), E("GetFileSize", k_GetFileSize),
    E("FlushFileBuffers", k_FlushFileBuffers), E("CloseHandle", k_CloseHandle), E("GetFileAttributesA", k_GetFileAttributesA),
    E("FindFirstFileA", k_FindFirstFileA), E("FindNextFileA", k_FindNextFileA), E("FindClose", k_FindClose),
    E("CreateFileMappingA", k_CreateFileMappingA), E("MapViewOfFile", k_MapViewOfFile), E("UnmapViewOfFile", k_UnmapViewOfFile),
    E("FindResourceA", k_FindResourceA), E("FindResourceW", k_FindResourceW), E("LoadResource", k_LoadResource),
    E("LockResource", k_LockResource), E("SizeofResource", k_SizeofResource),
    E("timeGetTime", w_timeGetTime), E("timeBeginPeriod", w_timeBeginPeriod),
    E("mmioOpenA", w_mmioOpenA), E("mmioClose", w_mmioClose), E("mmioRead", w_mmioRead), E("mmioDescend", w_mmioDescend), E("mmioAscend", w_mmioAscend),
    E("Direct3DCreate8", d_Direct3DCreate8), E("DirectInput8Create", i_DirectInput8Create),
    E("CoInitialize", o_CoInitialize), E("CoUninitialize", o_CoUninitialize), E("CoCreateInstance", o_CoCreateInstance),
    E("RegisterClassExA", u_RegisterClassExA), E("CreateWindowExA", u_CreateWindowExA), E("ShowWindow", u_ShowWindow),
    E("UpdateWindow", u_UpdateWindow), E("DestroyWindow", u_DestroyWindow), E("DefWindowProcA", u_DefWindowProcA),
    E("PostQuitMessage", u_PostQuitMessage), E("PeekMessageA", peek_trampoline), E("GetMessageA", u_GetMessageA),
    E("TranslateMessage", u_TranslateMessage), E("DispatchMessageA", u_DispatchMessageA), E("GetSystemMetrics", u_GetSystemMetrics),
    E("LoadIconA", u_LoadIconA), E("LoadCursorA", u_LoadCursorA), E("SetWindowPos", u_SetWindowPos), E("ShowCursor", u_ShowCursor),
    E("MessageBoxA", u_MessageBoxA), E("SetRect", u_SetRect), E("GetDC", u_GetDC), E("ReleaseDC", u_ReleaseDC),
    E("DrawTextA", u_DrawTextA), E("DrawTextW", u_DrawTextW),
    E("CreateCompatibleDC", g_CreateCompatibleDC), E("DeleteDC", g_DeleteDC), E("CreateDIBSection", g_CreateDIBSection),
    E("SetBkMode", g_SetBkMode), E("SetBkColor", g_SetBkColor), E("SetTextColor", g_SetTextColor),
    E("CreateFontIndirectA", g_CreateFontIndirectA), E("CreateFontA", g_CreateFontA), E("GetObjectA", g_GetObjectA),
    E("GetStockObject", g_GetStockObject), E("SelectObject", g_SelectObject), E("DeleteObject", g_DeleteObject),
    E("GetGlyphOutlineA", g_GetGlyphOutlineA), E("GetTextMetricsA", g_GetTextMetricsA),
    E("RegOpenKeyA", a_RegOpenKeyA), E("RegQueryValueExA", a_RegQueryValueExA), E("RegCloseKey", a_RegCloseKey),
};
void *lookup_export(const char *name) {
    for (size_t i = 0; i < sizeof g_exports / sizeof g_exports[0]; i++)
        if (!strcmp(g_exports[i].name, name)) return g_exports[i].fn;
    return 0;
}


// ---------------------------------------------------------------- sampling profiler (TH075_PROF=1)
// SIGPROF records the interrupted EIP; samples inside the PE image are dumped
// at exit as "address count" lines for offline symbolization.
static uint32_t *g_prof_hist;  // one counter per 16-byte bucket of the image
static uint32_t g_prof_host, g_prof_total;
static void prof_handler(int sig, siginfo_t *si, void *uc_) {
    (void)sig; (void)si;
    ucontext_t *uc = uc_;
    uint32_t eip = uc->uc_mcontext.gregs[REG_EIP];
    g_prof_total++;
    if (eip >= 0x400000 && eip < 0x693000) g_prof_hist[(eip - 0x400000) >> 4]++;
    else g_prof_host++;
}
static void prof_dump(void) {
    if (!g_prof_hist) return;
    FILE *f = fopen("prof.txt", "w");
    fprintf(f, "total %u host %u\n", g_prof_total, g_prof_host);
    for (uint32_t i = 0; i < (0x293000 >> 4); i++)
        if (g_prof_hist[i]) fprintf(f, "%#x %u\n", 0x400000 + (i << 4), g_prof_hist[i]);
    fclose(f);
}
static void prof_start(void) {
    g_prof_hist = calloc(0x293000 >> 4, 4);
    struct sigaction sa = {0};
    sa.sa_sigaction = prof_handler;
    sa.sa_flags = SA_SIGINFO | SA_RESTART;
    sigaction(SIGPROF, &sa, 0);
    struct itimerval it = {{0, 500}, {0, 500}};
    setitimer(ITIMER_PROF, &it, 0);
}
// ---------------------------------------------------------------- frame boundary / controller
// WinMain (unoptimized, EBP frame) keeps activeSceneState at [ebp-0x3c] and
// currentSceneOwner at [ebp-0x184]. A naked trampoline records WinMain's EBP
// on every PeekMessageA call, i.e. once per main-loop iteration.
uint32_t g_winmain_ebp;
#define RD8(a) (*(volatile int8_t *)(uintptr_t)(a))
#define RD16(a) (*(volatile int16_t *)(uintptr_t)(a))
#define RD32(a) (*(volatile uint32_t *)(uintptr_t)(a))
#define RDF(a) (*(volatile float *)(uintptr_t)(a))
enum { DIK_Q = 0x10, DIK_W = 0x11, DIK_E = 0x12, DIK_D = 0x20, DIK_G = 0x22, DIK_J = 0x24, DIK_Y = 0x15, DIK_N = 0x31 };
static const char *scene_name(int s) {
    static const char *n[] = {"Battle", "LoadBattle", "Title", "CharacterSelect", "Logo", "ReplayBrowser", "BattleResult",
                              "ReplayNameEntry", "BattleEnding", "Options", "ScoreNameEntry", "Credits", "MusicRoom", "Opening", "RecordBrowser"};
    return s >= 0 && s < 15 ? n[s] : "?";
}
static int g_last_scene = -1, g_last_phase = -100;
static uint64_t g_battle_frames;
static struct timespec g_t0;
static int g_mode_random;  // 1: random P1 inputs during Fighting
static uint32_t g_lcg = 1;
static uint32_t lcg(void) { g_lcg = g_lcg * 1103515245u + 12345u; return g_lcg >> 8; }
static uint32_t crt_holdrand(void) { return g_tls[0] ? *(uint32_t *)((uint8_t *)g_tls[0] + 0x14) : 0; }
// Rendering-independent battle digest: both fighters' core fields.
static uint64_t battle_digest(void) {
    uint64_t h = 1469598103934665603ull;
    for (int i = 0; i < 2; i++) {
        uint32_t f = RD32(0x671418 + 4 * i);
        if (!f) continue;
        const uint8_t *b = (const uint8_t *)(uintptr_t)f;
        static const int offs[][2] = {{0x44, 0x20}, {0x60, 8}, {0x324, 6}, {0x36c, 4}, {0x39d, 1}, {0x3a0, 2}, {0x3b0, 2}, {0x511, 3}};
        for (size_t k = 0; k < sizeof offs / sizeof offs[0]; k++)
            for (int j = 0; j < offs[k][1]; j++) h = (h ^ b[offs[k][0] + j]) * 1099511628211ull;
    }
    h = (h ^ crt_holdrand()) * 1099511628211ull;
    return h;
}
static void log_fighters(const char *tag) {
    for (int i = 0; i < 2; i++) {
        uint32_t f = RD32(0x671418 + 4 * i);
        if (!f) continue;
        fprintf(stderr, "  %s P%d hp=%d x=%.2f y=%.2f act=%d rounds=%d spell=%.0f timer=%d cpu=%d\n", tag, i + 1,
                RD16(f + 0x324), RDF(f + 0x44), RDF(f + 0x48), RD16(f + 0x60), RD8(f + 0x39d), RDF(f + 0x36c),
                RD16(f + 0x3a0), RD8(f + 0x2cd));
    }
}
static int g_forktest, g_forked, g_is_child;
static uint64_t g_child_stop, g_episode_frames_total;
static int g_arcade, g_baseline_n, g_child_seed;
static void tap(int dik, int period) { if (g_frame % period < 2) g_keys[dik] = 0x80; }
// Random-policy baseline: fork N episodes at the first Fighting frame. Each child
// re-seeds the CRT rand state (diversifies the CPU) and its own input stream, then
// plays until the match result phase and reports through its exit code.
static void baseline_fork(void) {
    int wins = 0, losses = 0, other = 0;
    struct timespec a, b;
    clock_gettime(CLOCK_MONOTONIC, &a);
    for (int i = 0; i < g_baseline_n; i++) {
        pid_t pid = fork();
        if (pid == 0) {
            g_is_child = 1; g_mode_random = 1; g_lcg = 1000 + i; g_child_seed = i;
            *(uint32_t *)((uint8_t *)g_tls[0] + 0x14) = 0x9e3779b9u * (i + 1);
            g_child_stop = g_frame + 60 * 60 * 12;  // safety cap
            return;
        }
        int st; waitpid(pid, &st, 0);
        int code = WIFEXITED(st) ? WEXITSTATUS(st) : 99;
        if (code == 10) wins++; else if (code == 11) losses++; else other++;
    }
    clock_gettime(CLOCK_MONOTONIC, &b);
    fprintf(stderr, "[baseline] P1 id %d (2 = Sakuya), difficulty %d, mode %d\n", RD8(0x6714c8), RD8(0x6714d0), RD8(0x6714b4));
    fprintf(stderr, "[baseline] opponent id %d: random P1 won %d / lost %d / other %d of %d matches, %.2f s total\n",
            RD8(0x6714c9), wins, losses, other, g_baseline_n, (b.tv_sec - a.tv_sec) + (b.tv_nsec - a.tv_nsec) * 1e-9);
    _exit(0);
}
static void fork_test(void) {
    static const uint32_t seeds[] = {11, 22, 11, 33, 22, 11};
    uint64_t f0 = g_frame;
    fprintf(stderr, "[fork] parent at frame %llu, holdrand=%#x, digest=%016llx\n", (unsigned long long)f0, crt_holdrand(),
            (unsigned long long)battle_digest());
    for (size_t i = 0; i < sizeof seeds / sizeof seeds[0]; i++) {
        struct timespec a, b;
        clock_gettime(CLOCK_MONOTONIC, &a);
        pid_t pid = fork();
        if (pid == 0) {
            g_is_child = 1; g_mode_random = 1; g_lcg = seeds[i]; g_child_stop = f0 + 1800;
            return;  // continue the game in the child
        }
        int st; waitpid(pid, &st, 0);
        clock_gettime(CLOCK_MONOTONIC, &b);
        fprintf(stderr, "[fork] child seed %u: exit %d, %.1f ms for 1800 frames incl. fork\n", seeds[i], WEXITSTATUS(st),
                (b.tv_sec - a.tv_sec) * 1e3 + (b.tv_nsec - a.tv_nsec) * 1e-6);
    }
    {
        struct timespec a, b;
        clock_gettime(CLOCK_MONOTONIC, &a);
        for (int i = 0; i < 200; i++) { pid_t pid = fork(); if (!pid) _exit(0); int st; waitpid(pid, &st, 0); }
        clock_gettime(CLOCK_MONOTONIC, &b);
        fprintf(stderr, "[fork] bare fork+exit+wait: %.3f ms each\n", ((b.tv_sec - a.tv_sec) * 1e3 + (b.tv_nsec - a.tv_nsec) * 1e-6) / 200);
    }
    fprintf(stderr, "[fork] parent resumes at frame %llu, holdrand=%#x, digest=%016llx\n", (unsigned long long)g_frame,
            crt_holdrand(), (unsigned long long)battle_digest());
}
static void frame_boundary(void) {
    g_frame++;
    if (g_is_child && g_frame >= g_child_stop) {
        fprintf(stderr, "[fork]   child seed %u -> frame %llu holdrand=%#x digest=%016llx\n", 0u, (unsigned long long)g_frame,
                crt_holdrand(), (unsigned long long)battle_digest());
        log_fighters("child");
        _exit(0);
    }
    memset(g_keys, 0, sizeof g_keys);
    uint32_t ebp = g_winmain_ebp;
    int state = (uint16_t)RD16(ebp - 0x3c);
    int scene = state & 0xff;
    uint32_t owner = RD32(ebp - 0x184);
    if (scene != g_last_scene) {
        fprintf(stderr, "[ctl] frame %llu: scene %s (state %#x) combat=%d diff=%d replay=%d presents=%u textures=%u\n",
                (unsigned long long)g_frame, scene_name(scene), state, RD8(0x6714b4), RD8(0x6714d0), RD8(0x66c238),
                g_present_count, g_textures_created);
        g_last_scene = scene;
        if (scene == 0) { g_battle_frames = 0; clock_gettime(CLOCK_MONOTONIC, &g_t0); }
    }
    int fighting = 0;
    if (scene == 0 && owner && RD32(0x671418)) {
        int phase = RD8(owner + 0x18);
        g_battle_frames++;
        if (phase != g_last_phase && !g_is_child) {
            fprintf(stderr, "[ctl] frame %llu: battle phase %d (stage %d)\n", (unsigned long long)g_frame, phase, RD8(0x67161e));
            log_fighters("  ");
            g_last_phase = phase;
        }
        fighting = phase == 1;
        if (g_is_child && g_baseline_n && (phase == 3 || phase == 5)) {
            uint32_t f0 = RD32(0x671418), f1 = RD32(0x671418 + 4);
            int p1lost = RD8(f0 + 0x3ce) != 0;
            if (g_child_seed < 4)
                fprintf(stderr, "[baseline]   ep %d: %s, P1 hp %d rounds %d | CPU hp %d rounds %d, %llu frames\n", g_child_seed,
                        p1lost ? "loss" : "win", RD16(f0 + 0x324), RD8(f0 + 0x39d), RD16(f1 + 0x324), RD8(f1 + 0x39d),
                        (unsigned long long)g_battle_frames);
            g_episode_frames_total = g_battle_frames;
            _exit(p1lost ? 11 : 10);
        }
        if (fighting && g_baseline_n && !g_forked && !g_is_child) { g_forked = 1; baseline_fork(); }
        if (fighting && g_forktest && !g_forked && !g_is_child) {
            g_forked = 1;
            fork_test();
        }
        if (g_battle_frames % 600 == 0 && !g_is_child) {
            struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t);
            double s = (t.tv_sec - g_t0.tv_sec) + (t.tv_nsec - g_t0.tv_nsec) * 1e-9;
            fprintf(stderr, "[ctl] battle frame %llu, %.0f frames/s\n", (unsigned long long)g_battle_frames, g_battle_frames / s);
            log_fighters("  ");
        }
    }
    if (fighting) {
        if (g_mode_random) {
            uint32_t r = lcg();
            if (r & 1) g_keys[DIK_G] = 0x80; else if (r & 2) g_keys[DIK_J] = 0x80;
            if (r & 4) g_keys[DIK_Y] = 0x80; else if (r & 8) g_keys[DIK_N] = 0x80;
            if ((r >> 4) % 6 == 0) g_keys[DIK_Q] = 0x80;
            if ((r >> 4) % 6 == 1) g_keys[DIK_W] = 0x80;
            if ((r >> 4) % 9 == 2) g_keys[DIK_E] = 0x80;
        }
    } else if (g_arcade && scene == 2 && owner) {          // Title: menuIndex at +0x38, Arcade = 1
        if (RD8(owner + 0x38) != 1) tap(DIK_N, 12); else tap(DIK_Q, 12);
    } else if (g_arcade && scene == 3 && owner) {          // CharacterSelect: chosenCharacter[0] at +0xE0
        if (RD8(owner + 0x96) == 0 && RD8(owner + 0xe0) != 2) tap(DIK_J, 12); else tap(DIK_Q, 12);
    } else if (g_frame % 12 < 2) {
        g_keys[DIK_Q] = 0x80; // confirm / advance dialogue
    }
    if (g_frame >= g_max_frames) {
        fprintf(stderr, "[host] reached %llu frames, stopping\n", (unsigned long long)g_frame);
        log_fighters("end");
        prof_dump();
        _exit(0);
    }
}
__attribute__((naked)) void peek_trampoline(void) {
    __asm__ volatile("mov %ebp, g_winmain_ebp\n jmp u_PeekMessageA\n");
}

// ---------------------------------------------------------------- PE loader
#define IMAGE_BASE 0x400000u
static void load_pe(const char *path) {
    int fd = open(path, O_RDONLY);
    if (fd < 0) DIE("open %s", path);
    struct stat st; fstat(fd, &st);
    uint8_t *f = malloc(st.st_size);
    if (read(fd, f, st.st_size) != st.st_size) DIE("read");
    close(fd);
    uint32_t pe = *(uint32_t *)(f + 0x3c);
    uint16_t nsec = *(uint16_t *)(f + pe + 6), optsz = *(uint16_t *)(f + pe + 20);
    uint8_t *opt = f + pe + 24;
    uint32_t base = *(uint32_t *)(opt + 28), imgsize = *(uint32_t *)(opt + 56), hdrsize = *(uint32_t *)(opt + 60);
    if (base != IMAGE_BASE) DIE("unexpected image base %#x", base);
    void *img = mmap((void *)base, imgsize, PROT_READ | PROT_WRITE | PROT_EXEC,
                     MAP_PRIVATE | MAP_ANONYMOUS | MAP_FIXED_NOREPLACE, -1, 0);
    if (img != (void *)base) DIE("cannot map image at %#x: %s", base, strerror(errno));
    memcpy(img, f, hdrsize);
    for (int i = 0; i < nsec; i++) {
        uint8_t *s = opt + optsz + i * 40;
        uint32_t vsz = *(uint32_t *)(s + 8), va = *(uint32_t *)(s + 12), rsz = *(uint32_t *)(s + 16), ro = *(uint32_t *)(s + 20);
        memcpy((uint8_t *)img + va, f + ro, rsz < vsz || !vsz ? rsz : vsz);
    }
    // Imports.
    uint32_t imp = *(uint32_t *)(opt + 96 + 8);
    int missing = 0;
    for (uint32_t *d = (uint32_t *)((uint8_t *)img + imp); d[3]; d += 5) {
        const char *dll = (char *)img + d[3];
        uint32_t *names = (uint32_t *)((uint8_t *)img + (d[0] ? d[0] : d[4]));
        uint32_t *iat = (uint32_t *)((uint8_t *)img + d[4]);
        for (int j = 0; names[j]; j++) {
            const char *n = (char *)img + names[j] + 2;
            void *fn = lookup_export(n);
            if (!fn) { fn = make_trap(n, -1); missing++; fprintf(stderr, "[host] unbound import %s!%s\n", dll, n); }
            iat[j] = (uint32_t)(uintptr_t)fn;
        }
    }
    fprintf(stderr, "[host] mapped %s: %u sections, %d unbound imports, entry %#x\n", path, nsec, missing,
            base + *(uint32_t *)(opt + 16));
    free(f);
}

// ---------------------------------------------------------------- TEB / FS
static uint8_t g_teb[0x1000] __attribute__((aligned(4096)));
static uint8_t g_peb[0x1000] __attribute__((aligned(4096)));
static void setup_fs(void) {
    uint32_t *t = (uint32_t *)g_teb;
    char probe;
    t[0] = 0xffffffff;                                        // ExceptionList
    t[1] = ((uintptr_t)&probe + 0xffff) & ~0xffffu;           // StackBase (approx)
    t[2] = t[1] - 0x800000;                                   // StackLimit
    t[0x18 / 4] = (uintptr_t)g_teb;                           // Self
    t[0x20 / 4] = 0x100; t[0x24 / 4] = 0x104;                 // ClientId
    t[0x2c / 4] = (uintptr_t)g_tls;                           // TLS array
    t[0x30 / 4] = (uintptr_t)g_peb;                           // PEB
    ((uint32_t *)g_peb)[0x8 / 4] = IMAGE_BASE;                // ImageBaseAddress
    ((uint32_t *)g_peb)[0x18 / 4] = (uintptr_t)g_process_heap;
    struct user_desc ud = {0};
    ud.entry_number = 0;
    ud.base_addr = (uintptr_t)g_teb;
    ud.limit = 0xfff;
    ud.seg_32bit = 1;
    ud.useable = 1;
    if (syscall(SYS_modify_ldt, 1, &ud, sizeof ud)) DIE("modify_ldt: %s", strerror(errno));
    uint16_t sel = (0 << 3) | 4 | 3;
    __asm__ volatile("movw %0, %%fs" ::"r"(sel));
}

int main(int argc, char **argv) {
    if (argc < 2) { fprintf(stderr, "usage: %s <game-dir> [max-frames]\n", argv[0]); return 2; }
    g_trace = getenv("TH075_TRACE") != 0;
    g_mode_random = getenv("TH075_RANDOM") != 0;
    g_forktest = getenv("TH075_FORKTEST") != 0;
    g_arcade = getenv("TH075_ARCADE") != 0;
    if (getenv("TH075_PROF")) prof_start();
    g_baseline_n = getenv("TH075_BASELINE") ? atoi(getenv("TH075_BASELINE")) : 0;
    snprintf(g_game_dir, sizeof g_game_dir, "%s", argv[1]);
    if (argc > 2) g_max_frames = strtoull(argv[2], 0, 10);
    g_thunks = mmap(0, 1 << 20, PROT_READ | PROT_WRITE | PROT_EXEC, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
    g_process_heap = new_handle(H_HEAP);
    char exe[600];
    snprintf(exe, sizeof exe, "%s/th075.exe", g_game_dir);
    load_pe(exe);
    setup_fs();
    // Windows starts processes with x87 precision control at 53 bits.
    uint16_t cw = 0x27f;
    __asm__ volatile("fldcw %0" ::"m"(cw));
    void (*entry)(void) = (void (*)(void))(uintptr_t)(IMAGE_BASE + 0x24232c);
    entry();
    fprintf(stderr, "[host] entry returned\n");
    return 0;
}
