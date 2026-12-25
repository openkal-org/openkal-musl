// A program of this system, composed as an engine composes one that uses images: the two facts of
// the link (openkal-run, okrun.h), the functions of the library as a binding of it defines them, and
// this program once more as a child, with what it wrote.
#pragma once
#include <okrun.h>
#include <oki.h>
#include <openkal/process.h>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>
#if defined(_WIN32)
#include <windows.h>
#include <psapi.h>
#else
#include <sys/resource.h>
#include <sys/wait.h>
#include <unistd.h>
#endif

// --- what whoever composes the program defines --------------------------------------------
inline constexpr unsigned char kWords[] = {
#embed "../images/libwords.okso"
};
inline constexpr okrun_image kImages[] = { { "libwords.okso", kWords, sizeof kWords } };
extern "C" const okrun_carried okrun_program_images = { kImages, 1 };
extern "C" const int openkal_process_lent = 1;

// --- what a binding of the library defines --------------------------------------------------
#if defined(_WIN32) && defined(__x86_64__)
#define IMAGE_ABI __attribute__((sysv_abi))
#else
#define IMAGE_ABI
#endif

inline oki_image* opened() {
    char why[512];
    oki_image* image = nullptr;
    if (oki_open("libwords.okso", 0, &image, why, sizeof why) != 0) { std::fprintf(stderr, "%s\n", why); std::abort(); }
    return image;
}
inline oki_image* words() { static oki_image* const image = opened(); return image; }

template <class R, class... A>
R call_in(oki_image* image, const char* name, A... a) {
    void* const at = oki_symbol(image, name);
    const struct entered { unsigned long long state = okrun_call_enter(); ~entered() { okrun_call_leave(state); } } in;
    return reinterpret_cast<R (IMAGE_ABI*)(A...)>(at)(a...);
}
template <class R, class... A> R call(const char* name, A... a) { return call_in<R>(words(), name, a...); }
inline int  count(const char* text) { return call<int>("words_count", text); }
inline void write_there(const char* s) { call<void>("words_say", s); }

// --- the memory this program holds now, in bytes -----------------------------------------------
inline long long resident() {
#if defined(_WIN32)
    PROCESS_MEMORY_COUNTERS m{};
    K32GetProcessMemoryInfo(GetCurrentProcess(), &m, sizeof m);
    return static_cast<long long>(m.WorkingSetSize);
#elif defined(__linux__)
    long long pages = 0, all = 0;
    if (std::FILE* f = std::fopen("/proc/self/statm", "r")) { if (std::fscanf(f, "%lld %lld", &all, &pages) != 2) pages = 0; std::fclose(f); }
    return pages * ::sysconf(_SC_PAGESIZE);
#else
    rusage u{};
    ::getrusage(RUSAGE_SELF, &u);
    return static_cast<long long>(u.ru_maxrss);            // the most it has held, on macOS in bytes
#endif
}

// --- this program as a child -----------------------------------------------------------------
struct ended { int status; std::string said; };
inline ended run(const std::vector<std::string>& command) {
    std::string line;
    for (auto const& word : command) line += (line.empty() ? "\"" : " \"") + word + "\"";
#if defined(_WIN32)
    std::FILE* p = _popen(("\"" + line + "\"").c_str(), "rb");     // the command processor takes the outer quotes off
#else
    std::FILE* p = popen(line.c_str(), "r");
#endif
    if (!p) return { -1, "not started" };
    ended e{ -1, {} };
    char b[512];
    for (std::size_t n; (n = std::fread(b, 1, sizeof b, p)) > 0; )
        for (std::size_t i = 0; i < n; ++i) if (b[i] != '\r') e.said += b[i];
#if defined(_WIN32)
    e.status = _pclose(p);
#else
    const int s = pclose(p);
    e.status = WIFEXITED(s) ? WEXITSTATUS(s) : 128 + WTERMSIG(s);
#endif
    return e;
}
