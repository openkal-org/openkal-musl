// What this C library is told of the process, where that is another's (openkal, clause 10.2):
//
//   1. a relative name is one beneath the directory the program works in now, and `getcwd' names
//      it; the library's own `chdir' is its own, and the program stays where it is;
//   2. the variables are those the program had when the image was opened;
//   3. what is written where nobody reads is an error, and no signal ends the program.
#include <filesystem>
#include <fstream>
#if !defined(_WIN32)
#include <csignal>
#endif
#include "program.h"
import mcpplibs.mtest;
using namespace mcpplibs::mtest;
namespace fs = std::filesystem;

namespace {

// The library's name for the directory, and the program's, are of one directory.
bool names(const fs::path& there) {
    char at[4096];
    std::error_code e;
    return call<int>("words_where", static_cast<char*>(at), sizeof at) == 0 && fs::equivalent(at, there, e);
}
long size(const char* name) { return call<long long>("words_size", name); }

// The library is opened where the program is; the program goes on to other places. 0 when all holds.
int walks(std::vector<std::string>) {
    const fs::path was = fs::current_path();
    const fs::path at = fs::canonical(fs::temp_directory_path()) / ("okm-walks-" + std::to_string(std::rand()) + std::to_string(resident()));
    for (const char* d : { "one", "two", "three" }) { fs::create_directories(at / d); std::ofstream(at / d / d) << d; }
    int fails = 0;
    const auto holds = [&](bool h, const char* what) { if (!h) { std::puts(what); ++fails; } };
    words();
    fs::current_path(at / "one");
    holds(names(at / "one") && size("one") == 3 && size("two") < 0, "in the first directory");
    fs::current_path(at / "two");
    holds(names(at / "two") && size("two") == 3 && size("one") < 0, "and in the second");
    holds(size("../one/one") == 3, "a name that ascends begins there too");
    holds(size((at / "three" / "three").string().c_str()) == 5, "a whole name is itself");
    holds(call<int>("words_goes", "../three") == 0, "the library goes to the third");
    holds(names(at / "three") && size("three") == 5, "and is there");
    holds(fs::equivalent(fs::current_path(), at / "two"), "and the program is not");
    fs::current_path(at / "one");
    holds(names(at / "three") && size("three") == 5, "where the library stays");
    fs::current_path(was);
    fs::remove_all(at);
    return fails;
}

std::string variable(const char* name) {
    char v[64];
    return call<int>("words_variable", name, static_cast<char*>(v), sizeof v) < 0 ? "<none>" : v;
}
void set(const char* name, const char* value) {
#if defined(_WIN32)
    _putenv_s(name, value);
#else
    ::setenv(name, value, 1);
#endif
}

int variables(std::vector<std::string>) {
    set("OKM_WORDS", "as it was opened");
    words();
    set("OKM_WORDS", "later");
    return variable("OKM_WORDS") == "as it was opened" && variable("OKM_NO_SUCH") == "<none>" ? 0 : 1;
}

int unread(std::vector<std::string>) {
#if !defined(_WIN32)
    std::signal(SIGPIPE, SIG_DFL);                                    // one of these would end this program
#endif
    constexpr int kNobodyReads = -32;                                 // -EPIPE, the C library's
    const int r = call<int>("words_unread");
    if (r != kNobodyReads) std::printf("the write answered %d\n", r);
    return r == kNobodyReads ? 0 : 1;
}

}  // namespace

child walking{"walks", walks};
child of_variables{"variables", variables};
child writing{"unread", unread};

UTest places{"a_name_begins_where_the_program_works", [] { const ended e = run(child_command("walks")); expect(eq(e.status, 0)) << e.said; }};
UTest values{"the_variables_are_the_programs", [] { const ended e = run(child_command("variables")); expect(eq(e.status, 0)) << e.said; }};
UTest a_pipe{"a_write_nobody_reads_is_an_error", [] { const ended e = run(child_command("unread")); expect(eq(e.status, 0)) << e.said; }};
