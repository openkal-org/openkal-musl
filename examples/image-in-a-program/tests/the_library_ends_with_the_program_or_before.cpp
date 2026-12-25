// The end of this C library in an image that is a library:
//
//   1. as the program ends, however it does, what the library registered runs, then its
//      destructor, and what it wrote is written out; the program's objects may use it before;
//   2. closed, it leaves nothing: opened, used and closed five hundred times, with threads that run
//      on after the close, the program holds what it held.
#include <chrono>
#include <thread>
#include "program.h"
import mcpplibs.mtest;
using namespace mcpplibs::mtest;

namespace {

void say(const char* s) { std::puts(s); std::fflush(stdout); }
struct object {
    ~object() { say(count("still here") == 2 ? "the program's object goes, and uses the library" : "THE LIBRARY HAD ENDED"); }
};
void use_it() {
    words();
    static object made_later;
    call<int>("words_tells");
    write_there("the first line goes out, and shows that this is no terminal\n");
    write_there("what was written is kept until then\n");
}
constexpr const char* kEnd =
    "the first line goes out, and shows that this is no terminal\n"
    "the program's object goes, and uses the library\n"
    "what was written is kept until then\n"
    "what the library registered runs\n"
    "the library ends\n";

bool held() {
    char why[256];
    oki_image* image = nullptr;
    if (oki_open("libwords.okso", OKI_HELD, &image, why, sizeof why) != 0) return false;
    oki_close(image);
    return true;
}

// Opened, used and closed again and again; the growth of what the program holds, in MiB, or 100 and
// more for an answer that was wrong.
int again(std::vector<std::string>) {
    long long before = 0;
    static int done[1000];
    for (int i = 0; i < 1000; ++i) {
        oki_image* const image = opened();
        if (const int n = call_in<int>(image, "words_keeps"); n != 4 + 4 * 2) { std::printf("%d words, opened %d times\n", n, i + 1); return 100; }
        if (call_in<int>(image, "words_linger", "it runs on", &done[i]) != 0) return 101;
        std::thread([&] { if (call_in<int>(image, "words_count", "a thread too") != 3) std::abort(); }).join();
        oki_close(image);
        // It is there until the thread that runs on has returned from it, and not after.
        for (int waited = 0; held(); ++waited) {
            if (waited == 5000) return 102;
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
        if (done[i] != 3) return 103;
        if (i == 499) before = resident();
    }
    const long long grew = resident() - before;
    std::printf("%lld bytes more after another five hundred\n", grew);
    return grew < (4ll << 20) ? 0 : static_cast<int>(grew >> 20);
}

}  // namespace

child returns{"returns", [](std::vector<std::string>) { use_it(); return 5; }};
child exits{"exits", [](std::vector<std::string>) -> int { use_it(); std::exit(6); }};
child library_exits{"library-exits", [](std::vector<std::string>) -> int {
    std::atexit([] { say("the program's own function runs last"); });
    use_it();
    call<void>("words_exit", 7);
    return 1;
}};
child replaced{"again", again};

UTest ends{"the_library_ends_after_the_objects_that_use_it", [] {
    const ended r = run(child_command("returns")), e = run(child_command("exits")), l = run(child_command("library-exits"));
    expect(eq(r.said, std::string(kEnd))) << "main returns";
    expect(eq(r.status, 5));
    expect(eq(e.said, std::string(kEnd))) << "the program calls exit";
    expect(eq(e.status, 6));
    expect(eq(l.said, kEnd + std::string("the program's own function runs last\n"))) << "the library calls its exit";
    expect(eq(l.status, 7));
}};

UTest leaves{"a_library_that_is_closed_leaves_nothing", [] {
    const ended e = run(child_command("again"));
    expect(eq(e.status, 0)) << e.said;
}};
