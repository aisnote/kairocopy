// copier.cpp — see copier.hpp. Each file goes through CopyFile2 (the system's own copy: large unbuffered transfers,
// attributes and times kept), to a temporary name, then renamed.
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <xxhash.h>
#include <algorithm>
#include <chrono>
#include <deque>
#include <memory>
#include <mutex>
#include <set>
#include <stdexcept>
#include <thread>
#include "core/copier.hpp"
#include "core/manifest.hpp"
#include "win/sys.hpp"

namespace kc {

namespace {
using Clock = std::chrono::steady_clock;
double since(Clock::time_point t) { return std::chrono::duration<double>(Clock::now() - t).count(); }

// the folders a file needs, made once each
class Dirs {
  public:
    bool make(const std::string& dir) {
        {
            std::lock_guard<std::mutex> l(mu_);
            if (made_.count(dir)) return true;
        }
        const std::wstring w = win::longw(dir);
        if (!CreateDirectoryW(w.c_str(), nullptr)) {
            const DWORD e = GetLastError();
            if (e == ERROR_PATH_NOT_FOUND) {
                const std::string up = win::parent_of(dir);
                if (up.empty() || !make(up)) return false;
                if (!CreateDirectoryW(w.c_str(), nullptr) && GetLastError() != ERROR_ALREADY_EXISTS) return false;
            } else if (e != ERROR_ALREADY_EXISTS) return false;
        }
        std::lock_guard<std::mutex> l(mu_);
        made_.insert(dir);
        return true;
    }
  private:
    std::mutex mu_;
    std::set<std::string> made_;
};

constexpr const char* kStopped = "stopped";

// xxh3-128 of a file, read past the system's cache (so that the target's copy is read from the disk, not from memory).
// Stopped: false, error kStopped.
bool hash_file(const std::string& path, std::string& hex, std::string& error, const std::atomic<bool>* stop = nullptr) {
    HANDLE h = CreateFileW(win::longw(path).c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING,
                           FILE_FLAG_NO_BUFFERING | FILE_FLAG_SEQUENTIAL_SCAN, nullptr);
    if (h == INVALID_HANDLE_VALUE) { error = win::error_text(GetLastError()); return false; }
    const DWORD kBuf = 4u << 20;                                 // a multiple of any sector size
    void* buf = VirtualAlloc(nullptr, kBuf, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE);
    XXH3_state_t* st = XXH3_createState();
    XXH3_128bits_reset(st);
    bool ok = true;
    for (;;) {
        if (stop && stop->load()) { error = kStopped; ok = false; break; }
        DWORD got = 0;
        if (!ReadFile(h, buf, kBuf, &got, nullptr)) { error = win::error_text(GetLastError()); ok = false; break; }
        if (!got) break;
        XXH3_128bits_update(st, buf, got);
        if (got < kBuf) break;
    }
    const XXH128_hash_t r = XXH3_128bits_digest(st);
    XXH3_freeState(st);
    VirtualFree(buf, 0, MEM_RELEASE);
    CloseHandle(h);
    if (ok) { char b[40]; snprintf(b, sizeof b, "%016llx%016llx", (unsigned long long)r.high64, (unsigned long long)r.low64); hex = b; }
    return ok;
}

// 1: the same file (two paths to it: a hard link, a mapped drive ...), 0: two files, -1: not known
int same_file(const std::string& a, const std::string& b) {
    auto info = [](const std::string& p, BY_HANDLE_FILE_INFORMATION& i) {
        HANDLE h = CreateFileW(win::longw(p).c_str(), FILE_READ_ATTRIBUTES, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr,
                               OPEN_EXISTING, FILE_FLAG_BACKUP_SEMANTICS, nullptr);
        if (h == INVALID_HANDLE_VALUE) return false;
        const bool ok = GetFileInformationByHandle(h, &i) != FALSE;
        CloseHandle(h);
        return ok;
    };
    BY_HANDLE_FILE_INFORMATION x, y;
    if (!info(a, x) || !info(b, y)) return -1;
    return x.dwVolumeSerialNumber == y.dwVolumeSerialNumber && x.nFileIndexHigh == y.nFileIndexHigh && x.nFileIndexLow == y.nFileIndexLow ? 1 : 0;
}

// a move: the source of a file now at the target, removed (read-only or not). Never when the target is that very file.
bool remove_source(const Item& it, std::string& why) {
    const int same = same_file(it.src, it.dst);
    if (same != 0) {
        why = same > 0 ? "the target is this very file (another path to it): the original is kept" : "cannot tell the target from the original: kept";
        return false;
    }
    const std::wstring w = win::longw(it.src);
    const DWORD a = GetFileAttributesW(w.c_str());
    const bool ro = a != INVALID_FILE_ATTRIBUTES && (a & FILE_ATTRIBUTE_READONLY);
    if (ro) SetFileAttributesW(w.c_str(), a & ~DWORD(FILE_ATTRIBUTE_READONLY));
    if (DeleteFileW(w.c_str())) return true;
    const DWORD e = GetLastError();
    if (ro) SetFileAttributesW(w.c_str(), a);
    why = "at the target, but the original could not be removed: " + win::error_text(e);
    return false;
}

// a move: the folders under `dir`, and `dir`, left empty: removed, and each made at the target (an empty folder moves
// too). Links and junctions are neither entered nor removed. How many were removed.
int64_t remove_empty(const std::string& dir, const std::string& target, Dirs& dirs) {
    int64_t n = 0;
    WIN32_FIND_DATAW f;
    HANDLE h = FindFirstFileExW((win::longw(dir) + L"\\*").c_str(), FindExInfoBasic, &f, FindExSearchNameMatch, nullptr, 0);
    if (h != INVALID_HANDLE_VALUE) {
        std::vector<std::string> subs;
        do {
            if (!wcscmp(f.cFileName, L".") || !wcscmp(f.cFileName, L"..")) continue;
            if ((f.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) && !(f.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT))
                subs.push_back(win::narrow(std::wstring(f.cFileName)));
        } while (FindNextFileW(h, &f));
        FindClose(h);
        for (auto& s : subs) n += remove_empty(win::join(dir, s), win::join(target, s), dirs);
    }
    const std::wstring w = win::longw(dir);
    const DWORD a = GetFileAttributesW(w.c_str());
    if (a == INVALID_FILE_ATTRIBUTES || !(a & FILE_ATTRIBUTE_DIRECTORY) || (a & FILE_ATTRIBUTE_REPARSE_POINT)) return n;
    const bool ro = a & FILE_ATTRIBUTE_READONLY;                 // a customised folder (desktop.ini) is marked read-only
    if (ro) SetFileAttributesW(w.c_str(), a & ~DWORD(FILE_ATTRIBUTE_READONLY));
    if (RemoveDirectoryW(w.c_str())) { dirs.make(target); n++; }
    else if (ro) SetFileAttributesW(w.c_str(), a);
    return n;
}

struct Shared {
    const Plan& plan;
    const CopyOptions& opt;
    std::atomic<int64_t> bytes{0}, files{0}, errors{0}, in_use{0}, times_set{0};
    // a move; moved_bytes: renamed, or already there (counted in the progress, not in what was copied)
    std::atomic<int64_t> moved_bytes{0}, renamed{0}, dropped{0}, differs{0}, sources_removed{0};
    std::atomic<bool> disk_full{false};
    std::mutex mu;
    std::vector<CopiedFile> done;                                // to record
    std::vector<std::pair<std::string, std::string>> failed;
    // what is under way, per writer: its file and how far
    struct Now { std::atomic<const Item*> item{nullptr}; std::atomic<uint64_t> at{0}; };
    std::unique_ptr<Now[]> now;
    size_t writers = 0;
    Dirs dirs;
    Shared(const Plan& p, const CopyOptions& o) : plan(p), opt(o) {}
    bool stopping() const { return (opt.stop && opt.stop->load()) || disk_full.load(); }
    void wait_while_paused() const { while (opt.pause && opt.pause->load() && !stopping()) Sleep(100); }
};

struct Ctx { Shared* sh; size_t slot; uint64_t last = 0; };

COPYFILE2_MESSAGE_ACTION CALLBACK on_progress(const COPYFILE2_MESSAGE* m, PVOID p) {
    auto* c = static_cast<Ctx*>(p);
    if (m->Type == COPYFILE2_CALLBACK_CHUNK_FINISHED) {
        const uint64_t at = m->Info.ChunkFinished.uliTotalBytesTransferred.QuadPart;
        c->sh->bytes += int64_t(at - c->last);
        c->last = at;
        c->sh->now[c->slot].at = at;
    }
    c->sh->wait_while_paused();
    return c->sh->stopping() ? COPYFILE2_PROGRESS_CANCEL : COPYFILE2_PROGRESS_CONTINUE;
}

void copy_one(Shared& sh, size_t slot, const Item& it) {
    auto fail = [&](const std::string& why) {
        sh.errors++;
        std::lock_guard<std::mutex> l(sh.mu);
        if (sh.failed.size() < 100000) sh.failed.push_back({it.src, why});
    };
    const bool move = sh.plan.move;
    auto record = [&](const std::string& hash) {
        std::lock_guard<std::mutex> l(sh.mu);
        sh.done.push_back(CopiedFile{it.dst, it.src, it.size, it.mtime, hash});
    };
    if (move && (it.action == Action::FixTime || it.action == Action::DropSource)) {
        // already at the target: both read whole and compared; the same, the source goes
        sh.now[slot].at = 0;
        sh.now[slot].item = &it;
        std::string a, b, err;
        const bool read = hash_file(it.src, a, err, sh.opt.stop) && hash_file(it.dst, b, err, sh.opt.stop);
        sh.now[slot].item = nullptr;
        if (!read) { if (err != kStopped) fail("comparing it with the target's: " + err); return; }
        if (a != b) {
            sh.differs++;
            std::lock_guard<std::mutex> l(sh.mu);
            if (sh.failed.size() < 100000)
                sh.failed.push_back({it.src, "the target has a file of this name, size and time, but another content: the original is kept"});
            return;
        }
        if (it.action == Action::FixTime) {
            HANDLE h = CreateFileW(win::longw(it.dst).c_str(), FILE_WRITE_ATTRIBUTES, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr,
                                   OPEN_EXISTING, FILE_FLAG_BACKUP_SEMANTICS, nullptr);
            FILETIME ft{DWORD(uint64_t(it.mtime) & 0xffffffff), DWORD(uint64_t(it.mtime) >> 32)};
            if (h != INVALID_HANDLE_VALUE && SetFileTime(h, nullptr, nullptr, &ft)) sh.times_set++;
            if (h != INVALID_HANDLE_VALUE) CloseHandle(h);
        }
        std::string why;
        if (!remove_source(it, why)) { fail(why); return; }
        sh.dropped++;
        sh.sources_removed++;
        sh.moved_bytes += int64_t(it.size);
        record(a);
        return;
    }
    if (it.action == Action::FixTime) {
        // the same content is there: the source's time on it, so that the next analysis sees it as the same at once
        HANDLE h = CreateFileW(win::longw(it.dst).c_str(), FILE_WRITE_ATTRIBUTES, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr,
                               OPEN_EXISTING, FILE_FLAG_BACKUP_SEMANTICS, nullptr);
        FILETIME ft{DWORD(uint64_t(it.mtime) & 0xffffffff), DWORD(uint64_t(it.mtime) >> 32)};
        const bool ok = h != INVALID_HANDLE_VALUE && SetFileTime(h, nullptr, nullptr, &ft);
        const DWORD e = GetLastError();
        if (h != INVALID_HANDLE_VALUE) CloseHandle(h);
        if (!ok) { fail("cannot set its time: " + win::error_text(e)); return; }
        sh.times_set++;
        std::lock_guard<std::mutex> l(sh.mu);
        sh.done.push_back(CopiedFile{it.dst, it.src, it.size, it.mtime, ""});
        return;
    }
    if (!sh.dirs.make(win::parent_of(it.dst))) { fail("cannot make the folder " + win::parent_of(it.dst) + ": " + win::error_text(GetLastError())); return; }
    const std::wstring src = win::longw(it.src), dst = win::longw(it.dst), tmp = dst + kPartSuffix;
    if (move && sh.opt.rename && sh.plan.same_drive) {
        // one drive: renamed, nothing copied (another drive after all, a folder mounted there: copied below)
        if (it.action == Action::Overwrite) SetFileAttributesW(dst.c_str(), FILE_ATTRIBUTE_NORMAL);
        if (MoveFileExW(src.c_str(), dst.c_str(), it.action == Action::Overwrite ? MOVEFILE_REPLACE_EXISTING : 0)) {
            sh.files++;
            sh.renamed++;
            sh.sources_removed++;
            sh.moved_bytes += int64_t(it.size);
            record("");
            return;
        }
        const DWORD e = GetLastError();
        if (e != ERROR_NOT_SAME_DEVICE) {
            if (e == ERROR_SHARING_VIOLATION || e == ERROR_LOCK_VIOLATION) sh.in_use++;
            fail("cannot move it: " + win::error_text(e));
            return;
        }
    }
    sh.now[slot].at = 0;
    sh.now[slot].item = &it;
    Ctx ctx{&sh, slot, 0};
    COPYFILE2_EXTENDED_PARAMETERS p{};
    p.dwSize = sizeof p;
    p.dwCopyFlags = COPY_FILE_ALLOW_DECRYPTED_DESTINATION | (it.size >= kBigFile ? COPY_FILE_NO_BUFFERING : 0);
    p.pProgressRoutine = on_progress;
    p.pvCallbackContext = &ctx;
    const HRESULT hr = CopyFile2(src.c_str(), tmp.c_str(), &p);
    sh.now[slot].item = nullptr;
    if (FAILED(hr)) {
        sh.bytes -= int64_t(ctx.last);                           // what went before the failure is not copied
        DeleteFileW(tmp.c_str());
        const DWORD e = HRESULT_FACILITY(hr) == FACILITY_WIN32 ? HRESULT_CODE(hr) : DWORD(hr);
        if (e == ERROR_REQUEST_ABORTED || hr == HRESULT_FROM_WIN32(ERROR_REQUEST_ABORTED)) return;   // stopped
        if (e == ERROR_DISK_FULL || e == ERROR_HANDLE_DISK_FULL) { sh.disk_full = true; fail("the target is full"); return; }
        if (e == ERROR_SHARING_VIOLATION || e == ERROR_LOCK_VIOLATION) { sh.in_use++; fail("in use by another program"); return; }
        fail(win::error_text(e));
        return;
    }
    // files of size 0 report no chunk
    sh.bytes += int64_t(it.size - ctx.last);
    std::string hash;
    if (sh.opt.verify || move) {                                 // a move: always (the source is removed next)
        std::string a, b, err;
        if (!hash_file(it.src, a, err) || !hash_file(it.dst + win::narrow(std::wstring(kPartSuffix)), b, err)) { DeleteFileW(tmp.c_str()); sh.bytes -= int64_t(it.size); fail("checking: " + err); return; }
        if (a != b) { DeleteFileW(tmp.c_str()); sh.bytes -= int64_t(it.size); fail("the copy differs from the original"); return; }
        hash = a;
    }
    if (it.action == Action::Overwrite) SetFileAttributesW(dst.c_str(), FILE_ATTRIBUTE_NORMAL);
    if (!MoveFileExW(tmp.c_str(), dst.c_str(), MOVEFILE_REPLACE_EXISTING)) {
        const DWORD e = GetLastError();
        DeleteFileW(tmp.c_str());
        sh.bytes -= int64_t(it.size);
        fail("cannot put it in place: " + win::error_text(e));
        return;
    }
    sh.files++;
    record(hash);
    if (move) {
        std::string why;
        if (remove_source(it, why)) sh.sources_removed++; else fail(why);
    }
}
}  // namespace

CopyReport copy(const Plan& plan, const CopyOptions& opt, const std::function<void(const CopyProgress&)>& progress) {
    const auto t0 = Clock::now();
    if (plan.move) {
        const std::string why = move_problem(plan.sources, plan.dest);
        if (!why.empty()) throw std::runtime_error(why);
    }
    CopyReport rep;
    Manifest manifest(plan.dest);
    rep.manifest = manifest.path();
    std::string srcs;
    for (auto& s : plan.sources) srcs += (srcs.empty() ? "" : "|") + s;
    const int64_t run = manifest.begin_run(srcs, plan.dest, opt.options, plan.todo.files, plan.todo.bytes);
    // half-copied files of an earlier run: each is either written again below or no longer wanted
    for (auto& part : plan.stale_parts)
        if (DeleteFileW(win::longw(part).c_str())) rep.parts_removed++;

    Shared sh(plan, opt);
    // a move on one drive: a source the target has nothing of yet is renamed whole (everything under it goes at once)
    std::vector<std::string> whole;
    if (plan.move && opt.rename && plan.same_drive && !plan.important_only && !plan.stopped && !(opt.stop && opt.stop->load()))
        for (size_t i = 0; i < plan.sources.size() && i < plan.targets.size(); i++) {
            const std::string& t = plan.targets[i];
            if (GetFileAttributesW(win::longw(t).c_str()) != INVALID_FILE_ATTRIBUTES) continue;    // some of it there: file by file
            if (!sh.dirs.make(win::parent_of(t))) continue;
            if (MoveFileExW(win::longw(plan.sources[i]).c_str(), win::longw(t).c_str(), 0)) whole.push_back(win::key_of(plan.sources[i]));
        }
    auto renamed_whole = [&](const Item& it) {
        if (whole.empty()) return false;
        const std::string k = win::key_of(it.src);
        for (auto& w : whole) if (k == w || k.rfind(w + "\\", 0) == 0) return true;
        return false;
    };

    // two queues, both in the order of the target's paths
    std::vector<const Item*> big, small;
    for (auto& it : plan.items) {
        if (renamed_whole(it)) {
            sh.files++; sh.renamed++; sh.sources_removed++; sh.moved_bytes += int64_t(it.size);
            sh.done.push_back(CopiedFile{it.dst, it.src, it.size, it.mtime, ""});
            continue;
        }
        (it.size >= kBigFile ? big : small).push_back(&it);
    }
    const int nbig = opt.big_writers > 0 ? opt.big_writers : (plan.target_seeks ? 1 : 2);
    // measured on a USB hard disk (exFAT): small files 61 a second with one writer, 86 with 8 (no gain past that)
    const int nsmall = opt.small_writers > 0 ? opt.small_writers : 8;
    sh.writers = size_t(nbig + nsmall);
    sh.now = std::make_unique<Shared::Now[]>(sh.writers);
    std::atomic<size_t> next_big{0}, next_small{0};
    std::atomic<int> running{0};
    auto writer = [&](size_t slot, std::vector<const Item*>* mine, std::atomic<size_t>* next, std::vector<const Item*>* other, std::atomic<size_t>* onext) {
        // a hard disk: the large files after the small ones (both at once: the heads go back and forth between them)
        if (plan.target_seeks && mine == &big)
            while (next_small.load() < small.size() && !sh.stopping()) Sleep(50);
        for (;;) {
            sh.wait_while_paused();
            if (sh.stopping()) break;
            size_t k = (*next)++;
            const Item* it = nullptr;
            if (k < mine->size()) it = (*mine)[k];
            else {
                // its queue is empty: help with the other one, except on a hard disk, where a second large file written at
                // the same time only makes the heads go back and forth (measured: 24 MB/s instead of 41)
                if (plan.target_seeks && mine == &small) break;
                k = (*onext)++;
                if (k < other->size()) it = (*other)[k]; else break;
            }
            copy_one(sh, slot, *it);
        }
        running--;
    };
    std::vector<std::thread> pool;
    running = nbig + nsmall;
    for (int i = 0; i < nbig; i++) pool.emplace_back(writer, size_t(i), &big, &next_big, &small, &next_small);
    for (int i = 0; i < nsmall; i++) pool.emplace_back(writer, size_t(nbig + i), &small, &next_small, &big, &next_big);

    std::deque<std::pair<double, int64_t>> window;              // (time, bytes) samples for the speed
    auto last_record = Clock::now();
    CopyProgress pr;
    pr.files_total = plan.todo.files + (plan.move ? plan.drop.files : 0);
    pr.bytes_total = plan.todo.bytes + (plan.move ? plan.drop.bytes : 0);
    for (bool more = true; more;) {
        more = running > 0;
        if (more) Sleep(200);
        if (!more || since(last_record) > 1.0) {
            std::vector<CopiedFile> batch;
            { std::lock_guard<std::mutex> l(sh.mu); batch.swap(sh.done); }
            manifest.record(batch);
            last_record = Clock::now();
        }
        const double t = since(t0);
        const int64_t handled = sh.bytes.load() + sh.moved_bytes.load();
        window.push_back({t, handled});
        while (window.size() > 2 && t - window.front().first > 3.0) window.pop_front();
        pr.seconds = t;
        pr.files_done = sh.files + sh.dropped + sh.differs; pr.bytes_done = handled; pr.errors = sh.errors;
        pr.speed = window.size() > 1 && window.back().first > window.front().first
                       ? double(window.back().second - window.front().second) / (window.back().first - window.front().first) : 0;
        pr.paused = opt.pause && opt.pause->load();
        // the largest file under way
        pr.current.clear(); pr.current_done = pr.current_size = 0;
        for (size_t i = 0; i < sh.writers; i++) {
            const Item* it = sh.now[i].item;
            if (it && it->size >= pr.current_size) { pr.current = it->src; pr.current_size = it->size; pr.current_done = sh.now[i].at; }
        }
        if (progress) progress(pr);
    }
    for (auto& th : pool) th.join();
    if (plan.move)
        for (size_t i = 0; i < plan.sources.size() && i < plan.targets.size(); i++)
            if (win::is_dir(plan.sources[i])) rep.dirs_removed += remove_empty(plan.sources[i], plan.targets[i], sh.dirs);
    rep.renamed = sh.renamed; rep.dropped = sh.dropped; rep.differs = sh.differs; rep.sources_removed = sh.sources_removed;
    rep.times_set = sh.times_set;
    rep.files = sh.files; rep.bytes = sh.bytes; rep.errors = sh.errors; rep.in_use = sh.in_use;
    rep.failed = std::move(sh.failed);
    rep.disk_full = sh.disk_full;
    rep.stopped = (opt.stop && opt.stop->load()) || rep.disk_full;
    rep.seconds = since(t0);
    manifest.end_run(run, rep.files, rep.bytes, rep.errors, rep.stopped);
    return rep;
}

}  // namespace kc
