// A thread of the program was started by its own library, and this C library sees it for the first
// time when it calls the image: its error value, its variables, its keys and its part of the
// allocator are there from then on, and go with the thread.
//
//   1. sixteen threads call at once, and each has its own state;
//   2. twenty thousand threads that end leave nothing, and what they kept was released;
//   3. two thousand threads are there at once;
//   4. the library's own threads and the program's are there together.
#include <atomic>
#include <latch>
#include <thread>
#include "program.h"
import mcpplibs.mtest;
using namespace mcpplibs::mtest;

namespace {
constexpr const char* kText = "one two three four five";

int right_answers(int threads, int at_once) {
    std::atomic<int> right = 0;
    for (int made = 0; made < threads; made += at_once) {
        std::vector<std::thread> some;
        for (int i = 0; i < at_once; ++i) some.emplace_back([&] { right += count(kText) == 5; });
        for (auto& t : some) t.join();
    }
    return right;
}
int ended_there() { return call<int>("words_ended"); }
}  // namespace

UTest at_once{"sixteen_threads_have_each_their_own", [] {
    std::latch ready(16);
    std::atomic<int> right = 0;
    std::vector<std::thread> all;
    for (int i = 0; i < 16; ++i)
        all.emplace_back([&, i] {
            ready.arrive_and_wait();
            bool holds = true;
            for (int n = 0; n < 2000; ++n) holds = holds && count(n % 2 ? "one two" : kText) == (n % 2 ? 2 : 5);
            right += holds && call<int>("words_calls") == 2000;
        });
    for (auto& t : all) t.join();
    expect(eq(right.load(), 16)) << "its error value, its variable and its memory";
}};

UTest many{"twenty_thousand_threads_leave_nothing", [] {
    right_answers(1000, 50);
    const int ended = ended_there();
    const long long before = resident();
    expect(eq(right_answers(20000, 50), 20000)) << "every answer";
    expect(eq(ended_there() - ended, 20000)) << "what each kept was released as it ended";
    const long long grew = resident() - before;
    expect(grew < (8ll << 20)) << "resident memory grew by" << grew << "bytes";
}};

UTest together{"two_thousand_threads_are_there_at_once", [] {
    const int ended = ended_there();
    std::latch called(2000), leave(1);
    std::atomic<int> right = 0;
    std::vector<std::thread> all;
    for (int i = 0; i < 2000; ++i)
        all.emplace_back([&] { right += count(kText) == 5; called.count_down(); leave.wait(); right += call<int>("words_calls") == 1; });
    called.wait();
    leave.count_down();
    for (auto& t : all) t.join();
    expect(eq(right.load(), 4000)) << "every answer, and each had its own variable still";
    expect(eq(ended_there() - ended, 2000)) << "and each was released";
}};

UTest of_both{"threads_of_the_library_and_of_the_program", [] {
    std::atomic<int> right = 0;
    std::vector<std::thread> all;
    for (int i = 0; i < 8; ++i)
        all.emplace_back([&] { for (int n = 0; n < 20; ++n) right += call<int>("words_on_threads", kText, 8) == 40 && count(kText) == 5; });
    for (auto& t : all) t.join();
    expect(eq(right.load(), 160)) << "each started eight of the library's and joined them";
}};
