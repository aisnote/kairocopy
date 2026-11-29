// copier.hpp — the second step: copying what a plan says, fast, safely and resumably.
//   - every file is written as <name>.kcpart and renamed when complete: the target never holds half a file under its name
//   - each copied file is recorded in the target drive's manifest (with its source's size and time)
//   - large files go unbuffered (straight to the disk); small ones on several threads; on a hard disk one large file at a
//     time, after the small ones, in the order of its folders
//   - pause, stop (what is done is kept), files in use reported, not fatal
//
// A move (a plan analysed with AnalyzeOptions::move) removes each source file once it is at the target:
//   - on the same drive a file (or a whole source, when nothing of it is at the target yet) is renamed: nothing is copied
//   - across drives it is copied as above, always read back and compared (xxh3-128); only then is the source removed
//   - a file the target has already: both are read whole and compared; the same, the source is removed; else it is kept
//   - never removed: a source the target turns out to be (the same file by another path), conflicts left alone, what
//     was left out (not important, only in the cloud), and every file whose copy failed
//   - then the source folders left empty are removed (and made at the target: an empty folder moves too)
#pragma once
#include <atomic>
#include <cstdint>
#include <functional>
#include <string>
#include <vector>
#include "core/plan.hpp"

namespace kc {

struct CopyOptions {
    int big_writers = 0, small_writers = 0;   // 0: by the target (hard disk: 1 and 8, the large files last; SSD: 2 and 8)
    bool verify = false;                      // read both back and compare (xxh3-128), stored in the manifest (a move: always)
    bool rename = true;                       // a move on one drive: rename (false: copy and remove, as across drives; tests)
    std::atomic<bool>* stop = nullptr;
    std::atomic<bool>* pause = nullptr;
    std::string options;                      // recorded with the run ("important", "verify", ...), to go on with it later
};

struct CopyProgress {
    int64_t files_done = 0, files_total = 0, bytes_done = 0, bytes_total = 0, errors = 0;
    double seconds = 0, speed = 0;            // bytes a second, over the last few seconds
    std::string current;                      // a file being copied (the largest under way)
    uint64_t current_done = 0, current_size = 0;
    bool paused = false;
};

struct CopyReport {
    int64_t files = 0, bytes = 0, errors = 0, in_use = 0;
    int64_t times_set = 0;                    // files already there (same content) given the source's time
    int64_t parts_removed = 0;                // half-copied files of an earlier run removed
    double seconds = 0;
    bool stopped = false, disk_full = false;
    std::vector<std::pair<std::string, std::string>> failed;   // source, why (a move: also the sources kept, see `differs`)
    std::string manifest;
    // a move
    int64_t renamed = 0;                      // of `files`: renamed on the drive, not copied
    int64_t dropped = 0;                      // already at the target, the same: the source removed
    int64_t differs = 0;                      // already at the target by size and time, another content: the source kept
    int64_t sources_removed = 0;              // source files gone (renamed, or removed after their copy or comparison)
    int64_t dirs_removed = 0;                 // source folders left empty, removed
};

// Large files: this size and more
constexpr uint64_t kBigFile = 8ull << 20;

CopyReport copy(const Plan& plan, const CopyOptions& opt, const std::function<void(const CopyProgress&)>& progress);

}  // namespace kc
