// tests.cpp — the engine on a made-up tree: analyse, copy, nothing copied twice, a newer file copied again, the rules.
//   kc_tests                       the checks
//   kc_tests --speed <dir> <n>     a tree of n small files and a few large ones under <dir>\kc_speed_src, copied to
//                                  <dir>\kc_speed_dst on the same drive... or pass the target with --to
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <random>
#include <string>
#include "core/copier.hpp"
#include "core/manifest.hpp"
#include "core/plan.hpp"
#include "win/sys.hpp"

using namespace kc;
namespace fs = std::filesystem;

static int failures = 0;
#define CHECK(c) do { if (!(c)) { std::printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #c); failures++; } } while (0)

static void write(const fs::path& p, const std::string& data) {
    fs::create_directories(p.parent_path());
    std::ofstream(p, std::ios::binary) << data;
}
static std::string read(const fs::path& p) {
    std::ifstream f(p, std::ios::binary);
    return std::string(std::istreambuf_iterator<char>(f), {});
}
static void touch_later(const fs::path& p, int seconds) {
    fs::last_write_time(p, fs::last_write_time(p) + std::chrono::seconds(seconds));
}

static AnalyzeOptions opts(bool important_only, bool strict = false) {
    AnalyzeOptions o;
    o.important_only = important_only;
    o.strict = strict;
    return o;
}
static CopyOptions verify_opts() { CopyOptions o; o.verify = true; return o; }
static CopyOptions stop_opts(std::atomic<bool>* stop) { CopyOptions o; o.stop = stop; return o; }
static void set_time(const fs::path& p, int64_t ticks) {
    HANDLE h = CreateFileW(p.wstring().c_str(), FILE_WRITE_ATTRIBUTES, FILE_SHARE_READ, nullptr, OPEN_EXISTING, 0, nullptr);
    FILETIME ft{DWORD(uint64_t(ticks) & 0xffffffff), DWORD(uint64_t(ticks) >> 32)};
    SetFileTime(h, nullptr, nullptr, &ft);
    CloseHandle(h);
}
static int64_t get_time(const fs::path& p) {
    WIN32_FILE_ATTRIBUTE_DATA d;
    GetFileAttributesExW(p.wstring().c_str(), GetFileExInfoStandard, &d);
    return int64_t((uint64_t(d.ftLastWriteTime.dwHighDateTime) << 32) | d.ftLastWriteTime.dwLowDateTime);
}
static std::string noise(size_t n, unsigned seed) {
    std::mt19937 r(seed);
    std::string s(n, '\0');
    for (auto& c : s) c = char(r() % 251 + 1);       // never 0: a block of zeros is "not written yet"
    return s;
}

static AnalyzeOptions move_opts(bool important_only = false) {
    AnalyzeOptions o;
    o.move = true;
    o.important_only = important_only;
    return o;
}
static CopyOptions by_copy() { CopyOptions o; o.rename = false; return o; }    // a move as across drives

// A move: on one drive renamed (a whole folder, or file by file into a target that has some of it); across drives
// copied, read back and only then removed. A source goes only when the target has it.
static void moves() {
    const fs::path base = fs::temp_directory_path() / ("kc_moves_" + std::to_string(GetCurrentProcessId()));
    fs::remove_all(base);

    // 1. a folder the target has nothing of: renamed whole, everything with it (a move has no rules), empty folders too
    const fs::path a = base / "a" / "Trip", to = base / "to";
    write(a / "x.jpg", "x");
    write(a / "sub" / "y.txt", "y");
    write(a / "Thumbs.db", "t");
    fs::create_directories(a / "empty");
    fs::create_directories(to);
    Plan p = analyze({a.string()}, to.string(), move_opts(), nullptr);
    CHECK(p.move && p.same_drive && p.all.files == 3 && p.todo.files == 3);
    CopyReport r = copy(p, CopyOptions{}, nullptr);
    CHECK(r.errors == 0 && r.files == 3 && r.renamed == 3 && r.sources_removed == 3 && r.bytes == 0);
    CHECK(!fs::exists(a) && read(to / "Trip" / "sub" / "y.txt") == "y" && read(to / "Trip" / "Thumbs.db") == "t" && fs::is_directory(to / "Trip" / "empty"));

    // 2. into a target that has some of it, as across drives
    const fs::path s = base / "b" / "Pics", t = base / "dst", d = t / "Pics";
    const std::string same = noise(100000, 11), look = noise(5000, 12), conf = noise(3000, 13);
    write(s / "same.jpg", same);
    write(s / "lookalike.jpg", look);
    write(s / "conflict.doc", conf);
    write(s / "new" / "n.txt", "n");
    write(s / "older.txt", "new content");
    write(s / "ro.txt", "ro");
    fs::create_directories(s / "emptydir" / "deeper");
    for (auto& e : fs::recursive_directory_iterator(s)) if (e.is_regular_file()) touch_later(e.path(), -86400);
    fs::permissions(s / "ro.txt", fs::perms::owner_write, fs::perm_options::remove);
    write(d / "same.jpg", same);                                   // the same, same time: the source goes after a comparison
    set_time(d / "same.jpg", get_time(s / "same.jpg"));
    std::string look2 = look;
    look2[10] ^= 1;
    write(d / "lookalike.jpg", look2);                             // same name, size and time, another content: kept
    set_time(d / "lookalike.jpg", get_time(s / "lookalike.jpg"));
    write(d / "conflict.doc", conf + "edited");                    // larger and newer at the target: a conflict, kept
    write(d / "older.txt", "old");                                 // older at the target: replaced
    touch_later(d / "older.txt", -2 * 86400);
    Plan p2 = analyze({s.string()}, t.string(), move_opts(), nullptr);
    CHECK(p2.drop.files == 2 && p2.todo.files == 3 && p2.conflict.files == 1);
    CopyReport r2 = copy(p2, by_copy(), nullptr);
    CHECK(r2.errors == 0 && r2.files == 3 && r2.renamed == 0 && r2.dropped == 1 && r2.differs == 1 && r2.sources_removed == 4);
    CHECK(r2.dirs_removed == 3);                                   // new, emptydir, emptydir\deeper
    CHECK(!fs::exists(s / "same.jpg") && read(d / "same.jpg") == same);
    CHECK(read(s / "lookalike.jpg") == look && read(d / "lookalike.jpg") == look2);
    CHECK(read(s / "conflict.doc") == conf && read(d / "conflict.doc") == conf + "edited");
    CHECK(!fs::exists(s / "new") && read(d / "new" / "n.txt") == "n");
    CHECK(!fs::exists(s / "older.txt") && read(d / "older.txt") == "new content");
    CHECK(!fs::exists(s / "ro.txt") && read(d / "ro.txt") == "ro");
    CHECK(!fs::exists(s / "emptydir") && fs::is_directory(d / "emptydir" / "deeper"));
    CHECK(fs::exists(s));                                          // what was kept keeps its folder
    bool part = false;
    for (auto& e : fs::recursive_directory_iterator(t)) if (e.path().extension() == ".kcpart") part = true;
    CHECK(!part);

    // 3. on one drive into a target that has some of it: file by file, renamed
    const fs::path s3 = base / "c" / "Docs", t3 = base / "dst3";
    write(s3 / "k.txt", "k");
    write(s3 / "m.txt", "m");
    write(t3 / "Docs" / "k.txt", "k");
    set_time(t3 / "Docs" / "k.txt", get_time(s3 / "k.txt"));
    CopyReport r3 = copy(analyze({s3.string()}, t3.string(), move_opts(), nullptr), CopyOptions{}, nullptr);
    CHECK(r3.errors == 0 && r3.renamed == 1 && r3.dropped == 1 && r3.dirs_removed == 1 && !fs::exists(s3) && read(t3 / "Docs" / "m.txt") == "m");

    // 4. only what matters: the rest stays, and so does its folder
    const fs::path s4 = base / "e" / "Mix", t4 = base / "dst4";
    write(s4 / "a.jpg", "a");
    write(s4 / "b.bin", "b");
    fs::create_directories(t4);
    Plan p4 = analyze({s4.string()}, t4.string(), move_opts(true), nullptr);
    CopyReport r4 = copy(p4, CopyOptions{}, nullptr);
    CHECK(r4.errors == 0 && r4.files == 1 && read(t4 / "Mix" / "a.jpg") == "a" && !fs::exists(s4 / "a.jpg") && read(s4 / "b.bin") == "b");

    // 5. never onto itself: a folder moved to where it is (its target would be the folder itself), into itself, a root
    CHECK(!move_problem({d.string()}, t.string()).empty());
    CHECK(!move_problem({s.string()}, (s / "inner").string()).empty());
    CHECK(!move_problem({"C:\\"}, t.string()).empty());
    CHECK(move_problem({s.string()}, t.string()).empty());
    Plan self = analyze({d.string()}, t.string(), move_opts(), nullptr);
    bool refused = false;
    try { copy(self, by_copy(), nullptr); } catch (const std::exception&) { refused = true; }
    CHECK(refused && read(d / "same.jpg") == same && read(d / "new" / "n.txt") == "n");

    fs::permissions(d / "ro.txt", fs::perms::owner_write, fs::perm_options::add);
    std::error_code ec;
    fs::remove_all(base, ec);
}

// A target that another program filled halfway: each kind of file left behind is told apart.
static void others() {
    const fs::path base = fs::temp_directory_path() / ("kc_others_" + std::to_string(GetCurrentProcessId()));
    fs::remove_all(base);
    const fs::path src = base / "src" / "Pics", dst = base / "dst", d = dst / "Pics";
    const std::string trunc = noise(3u << 20, 1), pre = noise(3u << 20, 2), robo = noise(1u << 20, 3), same = noise(2u << 20, 4), ed = noise(1u << 20, 5);
    const std::string big = noise(80u << 20, 6), bigsame = noise(70u << 20, 7);
    write(src / "trunc.bin", trunc);
    write(src / "prealloc.bin", pre);
    write(src / "robo.bin", robo);
    write(src / "notime.jpg", same);
    write(src / "edited.doc", ed);
    write(src / "big.mp4", big);
    write(src / "bigsame.mp4", bigsame);
    write(src / "x.txt", "x");
    // the sources a day old; what the other program left: written now (newer)
    for (auto& e : fs::directory_iterator(src)) touch_later(e.path(), -86400);
    write(d / "trunc.bin", trunc.substr(0, 1u << 20));                                   // stopped after 1 MB
    write(d / "prealloc.bin", pre.substr(0, 2u << 20) + std::string(1u << 20, '\0'));    // full size, the end not written
    write(d / "robo.bin", robo);
    set_time(d / "robo.bin", 119600064000000000LL);                                       // robocopy's 1980-01-01 mark
    write(d / "notime.jpg", same);                                                         // complete, another time
    std::string ed2 = ed;
    ed2[500000] ^= 0x55;
    write(d / "edited.doc", ed2);                                                          // changed at the target
    write(d / "big.mp4", big.substr(0, 60u << 20) + std::string(20u << 20, '\0'));
    write(d / "bigsame.mp4", bigsame);
    write(d / "x.txt.kcpart", "half");                                                     // ours, of an earlier run
    write(d / "gone.txt.kcpart", "half");
    write(d / "extra.txt", "only at the target");

    Plan p = analyze({src.string()}, dst.string(), opts(false), nullptr);
    CHECK(p.incomplete.files == 4);          // trunc, prealloc, robo, big
    CHECK(p.same_content.files == 2);        // notime (whole), bigsame (sampled)
    CHECK(p.same_sampled.files == 1);
    CHECK(p.conflict.files == 1 && p.conflicts.size() == 1 && fs::path(p.conflicts[0].dst).filename() == "edited.doc");
    CHECK(p.fresh.files == 1);               // x.txt
    CHECK(p.target_only.files == 1);
    CHECK(p.stale_parts.size() == 2);
    CHECK(p.checked.files == 6);             // all but robo (marked) and x.txt (new) were read
    CHECK(p.checked.bytes < (40ll << 20));   // the 80 and 70 MB ones in samples

    const int64_t robo_src = get_time(src / "notime.jpg");
    CopyReport r = copy(p, CopyOptions{}, nullptr);
    CHECK(r.errors == 0 && r.files == 5 && r.times_set == 1 && r.parts_removed == 2);
    CHECK(read(d / "trunc.bin") == trunc && read(d / "prealloc.bin") == pre && read(d / "robo.bin") == robo && read(d / "big.mp4") == big);
    CHECK(get_time(d / "notime.jpg") == robo_src);          // given the source's time
    CHECK(read(d / "edited.doc") == ed2);                    // a conflict: left alone
    CHECK(!fs::exists(d / "x.txt.kcpart") && !fs::exists(d / "gone.txt.kcpart") && read(d / "x.txt") == "x");
    CHECK(read(d / "extra.txt") == "only at the target");

    // again: nothing left but the conflict, and bigsame (sampled, so its time was not set: compared again)
    Plan again = analyze({src.string()}, dst.string(), opts(false), nullptr);
    CHECK(again.todo.files == 0 && again.conflict.files == 1 && again.same_sampled.files == 1 && again.same.files == 6);
    // strict: bigsame compared whole, so its time is set
    Plan strict = analyze({src.string()}, dst.string(), opts(false, true), nullptr);
    CHECK(strict.same_sampled.files == 0 && strict.same_content.files == 1);
    CHECK(copy(strict, CopyOptions{}, nullptr).times_set == 1);
    CHECK(analyze({src.string()}, dst.string(), opts(false), nullptr).same.files == 7);
    // the conflict, both kept
    Plan both = analyze({src.string()}, dst.string(), opts(false), nullptr);
    resolve_conflicts(both, ConflictPolicy::KeepBoth);
    CHECK(both.todo.files == 1 && both.conflicts.empty());
    CHECK(copy(both, CopyOptions{}, nullptr).files == 1);
    CHECK(read(d / "edited.doc") == ed2 && read(d / u8"edited（来自源）.doc") == ed);
    // the kept source's name in another language (the window's)
    Plan both_en = analyze({src.string()}, dst.string(), opts(false), nullptr);
    resolve_conflicts(both_en, ConflictPolicy::KeepBoth, "{1} (from source{2}){3}");
    CHECK(both_en.items.size() == 1 && fs::path(both_en.items[0].dst).filename() == "edited (from source).doc");

    // a run stopped is found unfinished, until a run of the same finishes
    write(src / "new.txt", "new");
    std::atomic<bool> stop{true};
    Plan ps = analyze({src.string()}, dst.string(), opts(false), nullptr);
    copy(ps, stop_opts(&stop), nullptr);
    const std::string mpath = Manifest(dst.string()).path();
    Manifest::Run run;
    CHECK(Manifest::unfinished(mpath, run) && run.sources == src.string() && run.dest == dst.string());
    copy(analyze({src.string()}, dst.string(), opts(false), nullptr), CopyOptions{}, nullptr);
    CHECK(!Manifest::unfinished(mpath, run) || run.dest != dst.string());   // (the stopped run of checks() may be there)

    std::error_code ec;
    fs::remove_all(base, ec);
}

static int checks() {
    // the copy records in a folder of the tests' own, not at the root of the drive
    const fs::path state = fs::temp_directory_path() / ("kc_state_" + std::to_string(GetCurrentProcessId()));
    fs::create_directories(state);
    SetEnvironmentVariableW(L"KAIROCOPY_STATE", state.wstring().c_str());
    _wputenv_s(L"KAIROCOPY_STATE", state.wstring().c_str());
    const fs::path base = fs::temp_directory_path() / ("kc_test_" + std::to_string(GetCurrentProcessId()));
    fs::remove_all(base);
    const fs::path src = base / "src" / "Docs", dst = base / "dst";
    write(src / "a.txt", "hello");
    write(src / u8"照片" / "IMG_1.jpg", std::string(1000, 'j'));
    write(src / "sub" / "deep" / "notes.md", "# notes");
    write(src / "proj" / "node_modules" / "x" / "index.js", "skip me");
    write(src / "AppData" / "Local" / "Temp" / "t.tmp", "skip me too");
    write(src / "thing.bin", "other");
    write(src / "Thumbs.db", "never");
    std::string big(20u << 20, 'b');
    for (size_t i = 0; i < big.size(); i += 4096) big[i] = char(i / 4096);
    write(src / "video.mp4", big);
    fs::permissions(src / "a.txt", fs::perms::owner_write, fs::perm_options::remove);   // read-only

    // 1. analyse
    Plan p = analyze({src.string()}, dst.string(), opts(false), nullptr);
    CHECK(p.all.files == 5);                        // node_modules, AppData\Local\Temp and Thumbs.db left out
    CHECK(p.todo.files == 5 && p.fresh.files == 5);
    CHECK(p.by_cat[int(Cat::Photo)].files == 1 && p.by_cat[int(Cat::Video)].files == 1 && p.by_cat[int(Cat::Document)].files == 2);
    CHECK(p.skipped_dirs == 2);
    Plan pi = analyze({src.string()}, dst.string(), opts(true), nullptr);
    CHECK(pi.todo.files == 4 && pi.not_important.files == 1);   // thing.bin is "other"

    // 2. copy
    CopyReport r = copy(p, CopyOptions{}, nullptr);
    CHECK(r.files == 5 && r.errors == 0);
    CHECK(read(dst / "Docs" / "a.txt") == "hello");
    CHECK(read(dst / "Docs" / "video.mp4") == big);
    CHECK(read(dst / "Docs" / u8"照片" / "IMG_1.jpg").size() == 1000);
    CHECK(!fs::exists(dst / "Docs" / "proj" / "node_modules"));
    CHECK(fs::last_write_time(dst / "Docs" / "video.mp4") == fs::last_write_time(src / "video.mp4"));
    bool part = false;
    for (auto& e : fs::recursive_directory_iterator(dst)) if (e.path().extension() == ".kcpart") part = true;
    CHECK(!part);

    // 3. nothing twice
    Plan again = analyze({src.string()}, dst.string(), opts(false), nullptr);
    CHECK(again.todo.files == 0 && again.same.files == 5);

    // 4. a newer source is copied again (over a read-only copy too); a newer target is left alone
    write(src / "sub" / "deep" / "notes.md", "# notes, longer");
    touch_later(src / "sub" / "deep" / "notes.md", 10);
    fs::permissions(src / "a.txt", fs::perms::owner_write, fs::perm_options::add);
    write(src / "a.txt", "hello again");
    touch_later(src / "a.txt", 10);
    write(dst / "Docs" / "thing.bin", "changed at the target");
    touch_later(dst / "Docs" / "thing.bin", 60);
    Plan p2 = analyze({src.string()}, dst.string(), opts(false), nullptr);
    CHECK(p2.overwrite.files == 2 && p2.conflict.files == 1 && p2.todo.files == 2);   // thing.bin: larger and newer at the target
    CopyReport r2 = copy(p2, verify_opts(), nullptr);
    CHECK(r2.files == 2 && r2.errors == 0);
    CHECK(read(dst / "Docs" / "sub" / "deep" / "notes.md") == "# notes, longer");
    CHECK(read(dst / "Docs" / "a.txt") == "hello again");
    CHECK(read(dst / "Docs" / "thing.bin") == "changed at the target");

    // 5. the record
    Manifest m(dst.string());
    const auto s = m.summary((dst / "Docs").string());
    CHECK(s.files == 5);
    CHECK(s.runs >= 2);

    // 6. a single file as the source
    Plan one = analyze({(src / "a.txt").string()}, (base / "one").string(), opts(false), nullptr);
    CHECK(one.todo.files == 1);
    CHECK(copy(one, CopyOptions{}, nullptr).files == 1);
    CHECK(read(base / "one" / "a.txt") == "hello again");

    // 7. stopped at once: nothing half there
    std::atomic<bool> stop{true};
    Plan p3 = analyze({src.string()}, (base / "stopped").string(), opts(false), nullptr);
    CopyReport r3 = copy(p3, stop_opts(&stop), nullptr);
    CHECK(r3.stopped && r3.files == 0);

    fs::permissions(dst / "Docs" / "a.txt", fs::perms::owner_write, fs::perm_options::add);
    std::error_code ec;
    fs::remove_all(base, ec);
    others();
    moves();
    fs::remove_all(state, ec);
    std::printf(failures ? "%d failed\n" : "all passed\n", failures);
    return failures ? 1 : 0;
}

// --speed <source-dir> <target-dir> <small-files> <big-files> [big MB]
static int speed(const std::string& srcdir, const std::string& dstdir, int nsmall, int nbig, int big_mb) {
    const fs::path src = fs::path(srcdir) / "kc_speed", dst = fs::path(dstdir);
    std::mt19937 rng(1);
    if (!fs::exists(src)) {
        std::printf("making %d small files and %d of %d MB under %s\n", nsmall, nbig, big_mb, src.string().c_str());
        std::string buf;
        for (int i = 0; i < nsmall; i++) {
            buf.resize(4000 + rng() % 400000);
            for (size_t k = 0; k < buf.size(); k += 64) buf[k] = char(rng());
            write(src / ("d" + std::to_string(i / 500)) / ("f" + std::to_string(i) + ".jpg"), buf);
        }
        buf.assign(size_t(big_mb) << 20, 'x');
        for (int i = 0; i < nbig; i++) {
            for (size_t k = 0; k < buf.size(); k += 4096) buf[k] = char(rng());
            write(src / "big" / ("v" + std::to_string(i) + ".mp4"), buf);
        }
    }
    Plan p = analyze({src.string()}, dst.string(), opts(false), nullptr);
    std::printf("analysed %lld files (%.2f GB) in %.2f s; to copy %lld; target %s\n", (long long)p.all.files, p.all.bytes / 1e9, p.seconds,
                (long long)p.todo.files, p.target_seeks ? "a hard disk" : "an SSD");
    const char* w = std::getenv("KC_WRITERS");
    CopyOptions o;
    if (w) { o.big_writers = std::atoi(w); const char* c = std::strchr(w, ','); o.small_writers = c ? std::atoi(c + 1) : o.big_writers; }
    CopyReport r = copy(p, o, nullptr);
    std::printf("copied %lld files, %.2f GB in %.1f s: %.0f MB/s, %.0f files/s, %lld errors\n", (long long)r.files, r.bytes / 1e9, r.seconds,
                r.bytes / r.seconds / 1e6, r.files / r.seconds, (long long)r.errors);
    return 0;
}

int main(int argc, char** argv) {
    if (argc >= 6 && std::string(argv[1]) == "--speed")
        return speed(argv[2], argv[3], std::atoi(argv[4]), std::atoi(argv[5]), argc > 6 ? std::atoi(argv[6]) : 512);
    return checks();
}
