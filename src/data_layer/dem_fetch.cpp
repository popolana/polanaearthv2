// dem_fetch.cpp - fetch-worker seam implementation (Gate 03). The ONE
// worker thread, queue-64 drop counting, completion-64 backpressure
// (never drop-oldest), 45 s per-tile failure cooldown, and the C3
// parent-chain backfill. See dem_fetch.hpp for the pinned contracts
// (ARCHITECTURE.md Q3/C3, INV-15). No network code; the fetcher is
// injected.
#include "data_layer/dem_fetch.hpp"

#include <utility>

namespace polanaearth::data {

// ---------------------------------------------------------------------------
// DemFetchWorker
// ---------------------------------------------------------------------------

DemFetchWorker::DemFetchWorker(IDemFetcher& fetcher, const IDemClock& clock)
    : fetcher_(fetcher), clock_(clock) {}

DemFetchWorker::~DemFetchWorker() { stop(); }

bool DemFetchWorker::start() {
  std::lock_guard<std::mutex> lock(mutex_);
  // Single-worker invariant (Q3): at most one worker thread; a second
  // start while running is refused. After stop() the seam may start
  // again (the same single-worker seam, a fresh thread).
  if (worker_.has_value()) {
    return false;
  }
  stop_requested_ = false;
  worker_.emplace([this] { run(); });
  return true;
}

void DemFetchWorker::stop() {
  {
    std::lock_guard<std::mutex> lock(mutex_);
    if (!worker_.has_value()) {
      return;
    }
    stop_requested_ = true;
  }
  work_cv_.notify_all();
  completion_cv_.notify_all();
  if (worker_.has_value()) {
    worker_->join();  // every thread joined before exit (INV-16 discipline)
  }
  {
    std::lock_guard<std::mutex> lock(mutex_);
    worker_.reset();
    stop_requested_ = false;
  }
}

bool DemFetchWorker::is_running() const {
  std::lock_guard<std::mutex> lock(mutex_);
  return worker_.has_value();
}

std::size_t DemFetchWorker::thread_count() const {
  std::lock_guard<std::mutex> lock(mutex_);
  return worker_.has_value() ? 1 : 0;
}

DemEnqueueResult DemFetchWorker::enqueue(const RawTileKey& key) {
  std::lock_guard<std::mutex> lock(mutex_);
  // Request queue 64 with drops counted (Q3): a full queue rejects
  // loudly; drops are never silent.
  if (requests_.size() >= kDemRequestQueueCapacity) {
    ++drops_queue_full_;
    return DemEnqueueResult::RejectedQueueFull;
  }
  // 45 s per-tile failure cooldown (Q3): boundary semantics - a tile
  // failed at t may be enqueued again at t + 45000 ms.
  const auto cooldown = failure_cooldowns_.find(key);
  if (cooldown != failure_cooldowns_.end()) {
    const std::uint64_t now = clock_.now_ms();
    if (now - cooldown->second < kDemFailureCooldownMs) {
      ++cooldown_rejects_;
      return DemEnqueueResult::RejectedCooldownActive;
    }
  }
  requests_.push_back(key);
  work_cv_.notify_one();
  return DemEnqueueResult::Accepted;
}

void DemFetchWorker::pump_all() {
  std::unique_lock<std::mutex> lock(mutex_);
  while (!requests_.empty()) {
    // Completion queue 64 with backpressure (Q3): when the completion
    // queue is full the worker STALLS (one stall counted per call);
    // completions are never dropped (never drop-oldest) - a stalled
    // completion waits for the consumer to drain.
    if (completions_.size() >= kDemCompletionQueueCapacity) {
      ++backpressure_stalls_;
      return;
    }
    const RawTileKey key = requests_.front();
    requests_.pop_front();
    lock.unlock();
    FetchResult result;
    const bool ok = fetcher_.fetch(key, result);  // outside the lock
    lock.lock();
    if (!ok) {
      failure_cooldowns_[key] = clock_.now_ms();
      ++failures_;
    } else {
      completions_.push_back(FetchCompletion{key, std::move(result.bytes)});
      completion_cv_.notify_all();
    }
  }
}

bool DemFetchWorker::take_completion(FetchCompletion& out) {
  std::lock_guard<std::mutex> lock(mutex_);
  if (completions_.empty()) {
    return false;
  }
  out = std::move(completions_.front());
  completions_.pop_front();
  completion_cv_.notify_all();  // unblock a backpressured worker
  return true;
}

std::size_t DemFetchWorker::queue_depth() const {
  std::lock_guard<std::mutex> lock(mutex_);
  return requests_.size();
}

std::size_t DemFetchWorker::completion_depth() const {
  std::lock_guard<std::mutex> lock(mutex_);
  return completions_.size();
}

std::size_t DemFetchWorker::drops_queue_full() const {
  std::lock_guard<std::mutex> lock(mutex_);
  return drops_queue_full_;
}

std::size_t DemFetchWorker::cooldown_rejects() const {
  std::lock_guard<std::mutex> lock(mutex_);
  return cooldown_rejects_;
}

std::size_t DemFetchWorker::backpressure_stalls() const {
  std::lock_guard<std::mutex> lock(mutex_);
  return backpressure_stalls_;
}

std::size_t DemFetchWorker::failure_count() const {
  std::lock_guard<std::mutex> lock(mutex_);
  return failures_;
}

std::size_t DemFetchWorker::shutdown_discards() const {
  std::lock_guard<std::mutex> lock(mutex_);
  return shutdown_discards_;
}

void DemFetchWorker::run() {
  for (;;) {
    RawTileKey key;
    {
      std::unique_lock<std::mutex> lock(mutex_);
      work_cv_.wait(lock, [this] { return stop_requested_ || !requests_.empty(); });
      if (stop_requested_) {
        return;
      }
      // Completion queue 64 with backpressure (Q3): block while the
      // completion queue is full; one stall counted per episode.
      // Never drop-oldest: completions wait for the consumer.
      if (completions_.size() >= kDemCompletionQueueCapacity) {
        ++backpressure_stalls_;
        completion_cv_.wait(lock, [this] {
          return stop_requested_ ||
                 completions_.size() < kDemCompletionQueueCapacity;
        });
        if (stop_requested_) {
          return;
        }
      }
      key = requests_.front();
      requests_.pop_front();
    }

    FetchResult result;
    // fetch() runs outside the lock and must not throw (interface
    // contract); the real WinHTTP implementation is Gate 11.
    const bool ok = fetcher_.fetch(key, result);

    {
      std::unique_lock<std::mutex> lock(mutex_);
      if (!ok) {
        failure_cooldowns_[key] = clock_.now_ms();
        ++failures_;
        if (stop_requested_) {
          return;
        }
        continue;
      }
      if (stop_requested_) {
        // In-flight result at shutdown: counted loudly, never silent.
        // Capacity is guaranteed otherwise: this worker is the only
        // completion producer and checked capacity before taking the
        // request; the consumer only ever removes completions.
        ++shutdown_discards_;
        return;
      }
      completions_.push_back(FetchCompletion{key, std::move(result.bytes)});
      completion_cv_.notify_all();
    }
  }
}

// ---------------------------------------------------------------------------
// C3 parent-chain backfill
// ---------------------------------------------------------------------------

bool parent_backfill_keys(std::uint32_t zoom, std::int32_t x, std::int32_t y,
                          const std::set<RawTileKey>& resident,
                          std::vector<RawTileKey>& out_keys) {
  // Validation: Web Mercator wire zoom domain and extent.
  if (zoom < 1 || zoom > kDemWireZoomMax) {
    return false;
  }
  if (x < 0 || y < 0) {
    return false;
  }
  const std::int64_t extent = std::int64_t{1} << zoom;
  if (std::int64_t{x} >= extent || std::int64_t{y} >= extent) {
    return false;
  }

  std::vector<RawTileKey> keys;
  // Bounded chain (C3): z-1 .. 8, finest parent first. Tiles at
  // zoom <= 8 have no parents; zoom 30 yields the full 22-tile chain.
  for (int zp = static_cast<int>(zoom) - 1;
       zp >= static_cast<int>(kParentBackfillMinZoom); --zp) {
    const std::uint32_t shift = static_cast<std::uint32_t>(zoom) -
                                static_cast<std::uint32_t>(zp);
    const RawTileKey parent{static_cast<std::uint32_t>(zp),
                            x >> shift, y >> shift};
    // Deduped against the resident set (C3).
    if (resident.count(parent) != 0) {
      continue;
    }
    keys.push_back(parent);
  }
  out_keys = std::move(keys);
  return true;
}

}  // namespace polanaearth::data