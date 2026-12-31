// dem_stack.cpp - DEM precedence-ladder resolver implementation
// (Gate 03). Pure: no I/O, no threads. See dem_stack.hpp for the
// pinned contracts (C3 order, INV-06 single-source selection, INV-07
// loud degrade, immutable shared snapshots).
#include "data_layer/dem_stack.hpp"

#include <algorithm>
#include <cmath>
#include <numeric>
#include <utility>

namespace polanaearth::data {

// ---------------------------------------------------------------------------
// make_dem_column
// ---------------------------------------------------------------------------

DemColumnStatus make_dem_column(std::uint32_t width, std::uint32_t height,
                                const std::vector<double>& heights,
                                const std::vector<std::uint8_t>& covered,
                                DemColumn& out_column) {
  DemColumnStatus status;
  const std::size_t pixel_count =
      static_cast<std::size_t>(width) * static_cast<std::size_t>(height);
  if (width == 0 || height == 0 || heights.size() != pixel_count ||
      covered.size() != pixel_count) {
    status.error = DemColumnError::InvalidGeometry;
    return status;
  }
  for (std::size_t i = 0; i < pixel_count; ++i) {
    if (covered[i] != 0 && covered[i] != 1) {
      status.error = DemColumnError::BadCoverageBit;
      return status;
    }
    if (!std::isfinite(heights[i])) {
      status.error = DemColumnError::NonFiniteHeight;
      return status;
    }
  }
  DemColumn column;
  column.width = width;
  column.height = height;
  column.heights = heights;
  column.covered = covered;
  out_column = std::move(column);
  status.ok = true;
  status.error = DemColumnError::None;
  return status;
}

// ---------------------------------------------------------------------------
// DemSnapshotPublisher
// ---------------------------------------------------------------------------

bool DemSnapshotPublisher::same_inputs(const std::vector<DemNamedColumn>& a,
                                       const std::vector<DemNamedColumn>& b) {
  if (a.size() != b.size()) {
    return false;
  }
  for (std::size_t i = 0; i < a.size(); ++i) {
    // Input identity is tile-handle POINTER identity (tiles shared,
    // never copied): a snapshot is republished only when an input
    // tile handle, name, kind, or zoom changes.
    if (a[i].name != b[i].name || a[i].kind != b[i].kind ||
        a[i].zoom != b[i].zoom || a[i].column.get() != b[i].column.get()) {
      return false;
    }
  }
  return true;
}

DemSnapshotHandle DemSnapshotPublisher::publish(
    std::vector<DemNamedColumn> columns) {
  // One snapshot per build/burst: repeated builds over the same
  // inputs see the SAME immutable handle (no republish, no tile
  // copy).
  if (last_published_ != nullptr && same_inputs(columns, last_inputs_)) {
    return last_published_;
  }
  auto snapshot = std::make_shared<DemSnapshot>();
  snapshot->columns_ = std::move(columns);
  last_published_ = snapshot;
  last_inputs_ = snapshot->columns_;  // metadata copy; tile handles shared
  return last_published_;
}

// ---------------------------------------------------------------------------
// resolve_dem_ladder
// ---------------------------------------------------------------------------

namespace {

// Ladder rank of a source kind (the enum values ARE the C3 ranks).
[[nodiscard]] constexpr std::uint8_t kind_rank(DemSourceKind kind) noexcept {
  return static_cast<std::uint8_t>(kind);
}

// Deterministic ladder order over the input sources. Returns the
// input indices sorted into C3 consultation order.
[[nodiscard]] std::vector<std::size_t> ladder_order(
    std::span<const DemNamedColumn> sources) {
  std::vector<std::size_t> order(sources.size());
  std::iota(order.begin(), order.end(), std::size_t{0});
  std::stable_sort(order.begin(), order.end(),
                   [&sources](std::size_t lhs, std::size_t rhs) {
                     const DemNamedColumn& a = sources[lhs];
                     const DemNamedColumn& b = sources[rhs];
                     const std::uint8_t rank_a = kind_rank(a.kind);
                     const std::uint8_t rank_b = kind_rank(b.kind);
                     if (rank_a != rank_b) {
                       return rank_a < rank_b;
                     }
                     if (a.kind == DemSourceKind::Live ||
                         a.kind == DemSourceKind::RawSparse) {
                       // Highest covering zoom wins (Live), and the
                       // raw sparse set is consulted finest-first
                       // (meters-per-pixel order, z-descending).
                       return a.zoom > b.zoom;
                     }
                     if (a.kind == DemSourceKind::FrozenOverlay) {
                       // Documented deterministic tie-break within
                       // the frozen-overlay band (design constant of
                       // this resolver).
                       return a.name < b.name;
                     }
                     // BaseAtlas: stable input order.
                     return false;
                   });
  return order;
}

}  // namespace

DemLadderStatus resolve_dem_ladder(std::span<const DemNamedColumn> sources,
                                   DemResolvedColumn& out_column,
                                   DemLadderStats& out_stats) {
  DemLadderStatus status;

  // --- validation (loud rejection; out parameters untouched) ---
  if (sources.empty()) {
    status.error = DemLadderError::EmptySources;
    return status;
  }
  for (const DemNamedColumn& source : sources) {
    if (!source.column) {
      status.error = DemLadderError::NullColumn;
      return status;
    }
    const DemColumn& column = *source.column;
    if (column.width == 0 || column.height == 0) {
      status.error = DemLadderError::InvalidGeometry;
      return status;
    }
    const std::size_t pixel_count =
        static_cast<std::size_t>(column.width) *
        static_cast<std::size_t>(column.height);
    if (column.heights.size() != pixel_count ||
        column.covered.size() != pixel_count) {
      status.error = DemLadderError::InvalidGeometry;
      return status;
    }
    for (std::size_t i = 0; i < pixel_count; ++i) {
      if (column.covered[i] != 0 && column.covered[i] != 1) {
        status.error = DemLadderError::BadCoverageBit;
        return status;
      }
      if (!std::isfinite(column.heights[i])) {
        status.error = DemLadderError::NonFiniteHeight;
        return status;
      }
    }
    if (column.width != sources.front().column->width ||
        column.height != sources.front().column->height) {
      status.error = DemLadderError::DimensionMismatch;
      return status;
    }
  }

  // --- resolve over the C3 ladder order ---
  const std::size_t width = sources.front().column->width;
  const std::size_t height = sources.front().column->height;
  const std::size_t pixel_count = width * height;
  const std::vector<std::size_t> order = ladder_order(sources);

  DemResolvedColumn resolved;
  resolved.width = static_cast<std::uint32_t>(width);
  resolved.height = static_cast<std::uint32_t>(height);
  resolved.heights.assign(pixel_count, kDemNodataSentinelM);
  resolved.covered.assign(pixel_count, 0);
  resolved.winners.assign(pixel_count, -1);

  DemLadderStats stats;
  stats.total_samples = pixel_count;
  stats.winner_samples_per_source.assign(sources.size(), 0);

  for (std::size_t sample = 0; sample < pixel_count; ++sample) {
    bool winner_found = false;
    for (const std::size_t source_index : order) {
      const DemNamedColumn& source = sources[source_index];
      const DemColumn& column = *source.column;
      if (column.covered[sample] == 0) {
        // Uncovered sample: fall through to the next source (loud
        // probe accounting, INV-07).
        ++stats.uncovered_fallthroughs;
        continue;
      }
      if (is_dem_nodata(column.heights[sample])) {
        // Per-tile nodata (the -32768.0 m sentinel) falls through
        // (C3 level 1; counted loudly).
        ++stats.nodata_fallthroughs;
        continue;
      }
      // EXACTLY ONE source wins this sample (INV-06): no max(), no
      // inter-zoom feather - the value is copied verbatim from the
      // single winning source.
      winner_found = true;
      resolved.heights[sample] = column.heights[sample];
      resolved.covered[sample] = 1;
      resolved.winners[sample] = static_cast<std::int32_t>(source_index);
      ++stats.winner_samples_per_source[source_index];
      break;
    }
    if (winner_found) {
      ++stats.covered_samples;
    } else {
      // Loud degrade (INV-07): counted hole, coverage bit 0, height
      // is the nodata sentinel - NEVER zero-filled or fabricated.
      resolved.heights[sample] = kDemNodataSentinelM;
      resolved.covered[sample] = 0;
      resolved.winners[sample] = -1;
      ++stats.uncovered_samples;
    }
  }

  out_column = std::move(resolved);
  out_stats = std::move(stats);
  status.ok = true;
  status.error = DemLadderError::None;
  return status;
}

}  // namespace polanaearth::data