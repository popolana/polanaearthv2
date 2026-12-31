// dem_fetch.hpp - the single fetch-worker seam with an INJECTED
// fetcher (Gate 03, namespace polanaearth::data).
//
// ARCHITECTURE.md Q3/section 5: ONE background fetch worker serves
// pre-fetch and live mode; the bench never starts the worker
// (INV-15). This module contains NO network code - the fetcher is an
// injected interface (tests inject a fake; the real WinHTTP worker is
// Gate 11, src/data_layer/dem_fetch_winhttp). Error signalling is
// bool + status/out-parameters; nothing is thrown across this
// boundary.
//
// The pinned inherited v1 streaming contracts (ARCHITECTURE.md Q3,
// kept verbatim; NEVER re-derive or "correct") are named below as
// constants with their source. The queue/cooldown/backpressure
// constants are consumed by this seam; the 5x5 request window, 250 ms
// merge/invalidate flush window, and 3-tiles/frame decode budget are
// pinned here so the whole contract set is named in one place and are
// consumed by the Gate 11 stream wiring.
//
// Threads: this seam owns at most ONE std::thread (the worker). Every
// thread is joined before exit; stop() joins before returning; the
// destructor stops (joins) a running worker. Tests may additionally
// drive the worker deterministically through the manual-pump seam
// (pump_all) without starting the thread.
#pragma once

#include <condition_variable>
#include <cstdint>
#include <deque>
#include <map>
#include <mutex>
#include <optional>
#include <set>
#include <thread>
#include <vector>

#include "data_layer/cache_caps.hpp"  // RawTileKey
#include "data_layer/dem_stack.hpp"   // kDemWireZoomMax (shared DEM constants)

namespace polanaearth::data {

// ---------------------------------------------------------------------------
// Pinned inherited v1 streaming contracts (ARCHITECTURE.md Q3)
// ---------------------------------------------------------------------------

// 5x5 request window (Gate 11 stream wiring; pinned here per the
// keep-verbatim contract set).
inline constexpr std::uint32_t kDemRequestWindowSize = 5;

// Request queue 64 with drops counted (consumed by this seam).
inline constexpr std::size_t kDemRequestQueueCapacity = 64;

// Completion queue 64 with backpressure and never drop-oldest
// (consumed by this seam).
inline constexpr std::size_t kDemCompletionQueueCapacity = 64;

// 45 s per-tile failure cooldown (consumed by this seam).
inline constexpr std::uint64_t kDemFailureCooldownMs = 45000;

// 250 ms merge/invalidate flush window (Gate 11 merge pump).
inline constexpr std::uint64_t kDemMergeFlushIntervalMs = 250;

// Decode budget 3 tiles/frame (Gate 11 merge pump).
inline constexpr std::size_t kDemDecodeBudgetTilesPerFrame = 3;

// C3 missing-parent backfill bound: activating a tile at zoom z
// requests its covering tiles down the zoom chain, bounded z-1 .. 8
// per activated column, deduped against the resident set. The chain
// stops at zoom 8 (never below); tiles at zoom <= 8 have no parents.
inline constexpr std::uint32_t kParentBackfillMinZoom = 8;

// ---------------------------------------------------------------------------
// Injected seams (fetcher and clock)
// ---------------------------------------------------------------------------

// One fetch result. Bytes are opaque at this gate (the real Terrarium
// PNG payload is Gate 11; tests inject synthetic payloads).
struct FetchResult {
  std::vector<std::uint8_t> bytes;
};

// One completed fetch: the tile key plus its payload.
struct FetchCompletion {
  RawTileKey key;
  std::vector<std::uint8_t> bytes;
};

// The injected fetcher interface. Gate 03 ships NO implementation
// beyond the tests' fake; the real WinHTTP worker is Gate 11.
// Contract: fetch() is synchronous, must not throw across this
// boundary, and reports failure via the bool return (the payload in
// `out` is meaningful only on success).
class IDemFetcher {
 public:
  virtual ~IDemFetcher() = default;
  [[nodiscard]] virtual bool fetch(const RawTileKey& key,
                                   FetchResult& out) = 0;
};

// Deterministic time source seam. Contract: now_ms() is monotonic
// non-decreasing milliseconds. Tests inject a fake clock so cooldown
// behaviour is deterministic; the production clock is a Gate 11
// concern.
class IDemClock {
 public:
  virtual ~IDemClock() = default;
  [[nodiscard]] virtual std::uint64_t now_ms() const = 0;
};

// ---------------------------------------------------------------------------
// The fetch worker
// ---------------------------------------------------------------------------

// Deterministic enqueue outcome codes (loud, never silent).
enum class DemEnqueueResult : std::uint8_t {
  Accepted = 0,
  RejectedQueueFull = 1,    // request queue at 64: drop counted (Q3)
  RejectedCooldownActive = 2,  // per-tile failure cooldown (Q3, 45 s)
};

// The ONE background fetch worker (Q3/section 5; INV-15: the bench
// never starts the worker). The fetcher and clock are BORROWED, not
// owned; borrowed references must outlive the worker. The fetcher is
// borrowed mutable (implementations may record internal accounting
// inside fetch(), e.g. the test fake counts calls); the worker itself
// never mutates the fetcher beyond the interface contract. start/stop
// are called from a single controlling thread. stop() joins the worker
// thread before returning; pending requests survive stop (they are
// never silently dropped) and are processed by a later start.
class DemFetchWorker {
 public:
  DemFetchWorker(IDemFetcher& fetcher, const IDemClock& clock);
  ~DemFetchWorker();  // stops (joins) a running worker

  DemFetchWorker(const DemFetchWorker&) = delete;
  DemFetchWorker& operator=(const DemFetchWorker&) = delete;

  // Starts the ONE worker thread. Returns false when a worker is
  // already running (single-worker invariant: at most one start at a
  // time; a later start after stop re-uses the same seam). The bench
  // path NEVER calls start (INV-15); an unstarted worker is inert no
  // matter what is enqueued.
  bool start();

  // Requests stop and JOINS the worker thread before returning. An
  // in-flight fetch completes and its result is recorded (a
  // completion only when the queue has room, otherwise counted as a
  // shutdown discard - loud, never silent).
  void stop();

  [[nodiscard]] bool is_running() const;

  // Audit seam (INV-15 / Q3 single-worker): 0 or 1, never more.
  [[nodiscard]] std::size_t thread_count() const;

  // Enqueues one tile request. Queue-full rejects are counted
  // (drops counted, Q3); a tile whose fetch failed within the last
  // 45 s is rejected until the cooldown elapses (boundary: at
  // failed_at + 45000 ms the tile may be enqueued again).
  DemEnqueueResult enqueue(const RawTileKey& key);

  // Deterministic manual-pump seam: drains the request queue on the
  // CALLING thread (no worker thread involved). Stops when the
  // request queue is empty or the completion queue reaches capacity
  // (backpressure stall counted once per call; a stalled completion
  // is never dropped - it waits for the consumer to drain, then the
  // next pump_all resumes). Use only when the worker thread is not
  // running.
  void pump_all();

  // Takes the oldest completion (FIFO). Returns false when empty.
  bool take_completion(FetchCompletion& out);

  [[nodiscard]] std::size_t queue_depth() const;
  [[nodiscard]] std::size_t completion_depth() const;

  // Loud accounting counters.
  [[nodiscard]] std::size_t drops_queue_full() const;
  [[nodiscard]] std::size_t cooldown_rejects() const;
  [[nodiscard]] std::size_t backpressure_stalls() const;
  [[nodiscard]] std::size_t failure_count() const;
  [[nodiscard]] std::size_t shutdown_discards() const;

 private:
  void run();

  IDemFetcher& fetcher_;
  const IDemClock& clock_;

  mutable std::mutex mutex_;
  std::condition_variable work_cv_;
  std::condition_variable completion_cv_;
  std::deque<RawTileKey> requests_;
  std::deque<FetchCompletion> completions_;
  // Per-tile failure cooldown: key -> failure time in ms (Q3).
  std::map<RawTileKey, std::uint64_t> failure_cooldowns_;
  bool stop_requested_ = false;
  std::optional<std::thread> worker_;  // the ONE worker thread

  std::size_t drops_queue_full_ = 0;
  std::size_t cooldown_rejects_ = 0;
  std::size_t backpressure_stalls_ = 0;
  std::size_t failures_ = 0;
  std::size_t shutdown_discards_ = 0;
};

// ---------------------------------------------------------------------------
// C3 parent-chain backfill
// ---------------------------------------------------------------------------

// Computes the covering-tile chain for one activated column: the
// tiles at zooms z-1 .. kParentBackfillMinZoom (8) that cover the
// same ground area as (z, x, y), finest parent first, DEDUPED against
// the resident set (C3: "activating a tile at zoom z requests its
// covering tiles down the zoom chain (bounded: z-1 .. 8 per activated
// column, deduped against the resident set)").
//
// Web Mercator covering-tile math: at zoom zp < z the covering tile
// is (x >> (z - zp), y >> (z - zp)). Tiles at zoom <= 8 have no
// parents (empty chain). Validation: zoom in [1, kDemWireZoomMax],
// x/y non-negative and inside the extent; on failure returns false
// and leaves out_keys untouched. Pure; no threads, no I/O.
[[nodiscard]] bool parent_backfill_keys(std::uint32_t zoom, std::int32_t x,
                                        std::int32_t y,
                                        const std::set<RawTileKey>& resident,
                                        std::vector<RawTileKey>& out_keys);

}  // namespace polanaearth::data