// dem_stack.hpp - DEM precedence-ladder resolver, coverage bits, and
// immutable shared snapshot handles (Gate 03, namespace polanaearth::data).
//
// The ladder is the C3 pinned order (ARCHITECTURE.md C3, "every reader
// and writer uses the SAME order"):
//   1. Live Terrarium tiles: highest covering zoom wins; per-tile
//      nodata falls through to the next source; NEVER max().
//   2. Raw sparse set: finest-first (meters-per-pixel order,
//      z-descending) among frozen overlay layers.
//   3. Frozen .plc1 overlay dirs: verified layers.
//   4. Base atlas (.plc1 Earth grid) last.
//
// The gate prompt (rule 9) resolves the C3 "interleaved finest-first
// among frozen overlay layers" phrasing into kind bands: raw sparse
// (each band internally z-descending) is consulted before frozen
// overlays, before the base atlas. No max() across sources and no
// inter-zoom feathering exist anywhere in this resolver (INV-06).
//
// Coverage (INV-07): every sample carries an explicit coverage bit.
// Uncovered samples degrade LOUDLY (counted holes, surfaced through
// the stats struct); ground is NEVER fabricated - no synthesized
// parents, no zero-filled holes presented as data. An uncovered
// sample resolves to the nodata sentinel with coverage bit 0.
//
// Snapshots (ARCHITECTURE.md 1.2): data_layer publishes immutable
// shared snapshots; tiles are SHARED via std::shared_ptr<const
// DemColumn>, never copied, and a published snapshot is immutable
// for the lifetime of a build/burst. Snapshot handles are the only
// cross-thread read currency (workers never touch mutable state).
//
// This module is pure: no I/O, no threads, no GPU, no network, no
// third-party dependency. Errors are bool + status/out-parameters;
// corrupt or unparseable inputs are rejected with an error code,
// never silently accepted, never thrown across module boundaries.
#pragma once

#include <cstdint>
#include <memory>
#include <span>
#include <string>
#include <vector>

namespace polanaearth::data {

// ---------------------------------------------------------------------------
// Pinned format constants (quoted from docs, never re-derived)
// ---------------------------------------------------------------------------

// Nodata sentinel: -32768.0 m is the Terrarium encoding floor
// (DATA_FORMATS.md section 4); it is unreachable as a real elevation
// and never aliases a real sample.
inline constexpr double kDemNodataSentinelM = -32768.0;

// Web Mercator wire zoom bound accepted by the Terrarium service
// (DATA_FORMATS.md section 4: the AWS service accepts z in [1, 30]).
// The v2 DEM-USE domain [1, 15] is a policy, not a wire limit.
inline constexpr std::uint32_t kDemWireZoomMax = 30;

// C3 frozen-overlay edge feather blend fraction: default 0.05,
// clamp 0-0.25. This is an overlay blending parameter, DISTINCT from
// inter-zoom feathering (which the ladder never does). The Gate 03
// resolver does not blend; the parameter is represented here so the
// frozen-overlay layer contract is complete, and single-source
// selection never consults it.
inline constexpr double kOverlayEdgeFeatherDefault = 0.05;
inline constexpr double kOverlayEdgeFeatherClampMin = 0.0;
inline constexpr double kOverlayEdgeFeatherClampMax = 0.25;

// Clamps an overlay edge-feather blend fraction into [0, 0.25]
// (C3). Pure; does not affect ladder source selection.
[[nodiscard]] constexpr double clamp_overlay_edge_feather(double fraction) noexcept {
  if (fraction < kOverlayEdgeFeatherClampMin) return kOverlayEdgeFeatherClampMin;
  if (fraction > kOverlayEdgeFeatherClampMax) return kOverlayEdgeFeatherClampMax;
  return fraction;
}

// True when a decoded height is the nodata sentinel (exact equality:
// -32768.0 is exactly representable and never aliases a real sample).
[[nodiscard]] constexpr bool is_dem_nodata(double height_m) noexcept {
  return height_m == kDemNodataSentinelM;
}

// ---------------------------------------------------------------------------
// Source kinds (C3 order; the enum values ARE the ladder ranks)
// ---------------------------------------------------------------------------

enum class DemSourceKind : std::uint8_t {
  Live = 0,          // 1. live Terrarium tiles (highest covering zoom wins)
  RawSparse = 1,     // 2. raw sparse set (finest-first, z-descending)
  FrozenOverlay = 2, // 3. frozen .plc1 overlay dirs
  BaseAtlas = 3,     // 4. base atlas last
};

// ---------------------------------------------------------------------------
// DemColumn: one immutable grid of DEM samples
// ---------------------------------------------------------------------------

// One immutable DEM column: a width x height grid of samples.
// Row-major, row 0 first; decoded layers carry row 0 = north
// (DATA_FORMATS.md section 4). Immutable once built; shared through
// std::shared_ptr<const DemColumn> (never copied across the snapshot
// interface). Heights are absolute MSL meters (double); the coverage
// bit is 1 where a real sample exists and 0 where the column does not
// cover the sample (INV-07 explicit per-sample coverage bit).
struct DemColumn {
  std::uint32_t width = 0;
  std::uint32_t height = 0;
  std::vector<double> heights; // width * height, row-major, row 0 first
  std::vector<std::uint8_t> covered; // width * height; values only 0 or 1
};

enum class DemColumnError : std::uint8_t {
  None = 0,
  InvalidGeometry = 1,  // zero dims, size mismatch, bad coverage bit value
  NonFiniteHeight = 2,  // NaN/Inf height: corrupt, never silently accepted
  BadCoverageBit = 3,   // coverage value not 0 or 1
};

struct DemColumnStatus {
  bool ok = false;
  DemColumnError error = DemColumnError::None;

  [[nodiscard]] constexpr bool has_error() const noexcept { return !ok; }
};

// Builds a DemColumn, validating: nonzero dimensions, heights and
// coverage sized width*height, every coverage value 0 or 1, every
// height finite. On failure returns false and leaves out_column
// untouched (corrupt input is rejected, never silently accepted).
// Never throws.
[[nodiscard]] DemColumnStatus make_dem_column(
    std::uint32_t width, std::uint32_t height,
    const std::vector<double>& heights, const std::vector<std::uint8_t>& covered,
    DemColumn& out_column);

// ---------------------------------------------------------------------------
// Named columns and the immutable snapshot interface
// ---------------------------------------------------------------------------

// A named source column: identity (name, kind, zoom) plus the shared
// immutable tile handle. Zoom is meaningful for Live and RawSparse
// sources; other kinds carry 0.
struct DemNamedColumn {
  std::string name;
  DemSourceKind kind = DemSourceKind::BaseAtlas;
  std::uint32_t zoom = 0;
  std::shared_ptr<const DemColumn> column; // shared, never copied
};

// An immutable published snapshot: the column set handed to builders
// and queries for the lifetime of a build/burst. Mutation is
// impossible by construction: the only handle type is
// std::shared_ptr<const DemSnapshot>, and the column vector is
// private with a const accessor.
class DemSnapshot {
 public:
  DemSnapshot() = default;

  // Const-only view of the published columns (order preserved).
  [[nodiscard]] const std::vector<DemNamedColumn>& columns() const noexcept {
    return columns_;
  }

 private:
  friend class DemSnapshotPublisher;
  std::vector<DemNamedColumn> columns_;
};

// The snapshot handle: immutable shared snapshot (ARCHITECTURE.md
// 1.2: tiles shared, never copied; snapshot handles are the only
// cross-thread read currency).
using DemSnapshotHandle = std::shared_ptr<const DemSnapshot>;

// Publishes immutable snapshots, one per build/burst. Repeated
// publishes over equal inputs see the SAME snapshot handle (input
// identity is tile-handle pointer identity - tiles shared, never
// copied); a new burst (any input change) publishes a NEW snapshot.
// The publisher remembers only the most recent published input set;
// republishing an older input set publishes a fresh snapshot (a new
// burst). Pure: no I/O, no threads.
class DemSnapshotPublisher {
 public:
  // Publishes (or reuses) the snapshot for `columns`. Returns a
  // non-null immutable handle; on equal inputs the handle is
  // pointer-equal to the previously published one.
  [[nodiscard]] DemSnapshotHandle publish(std::vector<DemNamedColumn> columns);

 private:
  [[nodiscard]] static bool same_inputs(const std::vector<DemNamedColumn>& a,
                                        const std::vector<DemNamedColumn>& b);

  DemSnapshotHandle last_published_;
  std::vector<DemNamedColumn> last_inputs_;
};

// ---------------------------------------------------------------------------
// The C3 precedence ladder resolver
// ---------------------------------------------------------------------------

enum class DemLadderError : std::uint8_t {
  None = 0,
  EmptySources = 1,      // no sources handed in
  NullColumn = 2,        // a source carries a null tile handle
  InvalidGeometry = 3,   // zero dims or size mismatch within a column
  NonFiniteHeight = 4,   // NaN/Inf height in a source column
  BadCoverageBit = 5,    // coverage value not 0 or 1
  DimensionMismatch = 6, // source grids disagree
};

struct DemLadderStatus {
  bool ok = false;
  DemLadderError error = DemLadderError::None;

  [[nodiscard]] constexpr bool has_error() const noexcept { return !ok; }
};

// The resolved column: per-sample single-source selection.
// winners[i] is the index (into the INPUT source vector) of the one
// source that won sample i, or -1 when sample i is uncovered
// (INV-06: exactly one source per sample; no max(), no feather).
struct DemResolvedColumn {
  std::uint32_t width = 0;
  std::uint32_t height = 0;
  std::vector<double> heights;              // meaningful only where covered
  std::vector<std::uint8_t> covered;        // 1 covered, 0 hole (INV-07)
  std::vector<std::int32_t> winners;        // input source index, -1 = hole
};

// Loud-degrade accounting for one ladder resolution (INV-07).
struct DemLadderStats {
  std::size_t total_samples = 0;
  std::size_t covered_samples = 0;
  std::size_t uncovered_samples = 0;        // counted holes
  std::size_t nodata_fallthroughs = 0;      // nodata sentinel probes
  std::size_t uncovered_fallthroughs = 0;   // coverage-bit-0 probes
  // Per-input-source winner counts (parallel to the input vector).
  std::vector<std::size_t> winner_samples_per_source;
};

// Resolves one grid over the named source columns in the exact C3
// order. Pure: no I/O, no threads - the ladder consumes snapshot
// handles handed in by callers (the DemNamedColumn vector is what
// snapshot handles carry).
//
// Ordering (deterministic by construction):
//   - kinds in C3 rank order (Live, RawSparse, FrozenOverlay,
//     BaseAtlas);
//   - within Live and RawSparse: z-descending (finest-first,
//     meters-per-pixel order);
//   - within FrozenOverlay: ascending name (documented deterministic
//     tie-break; a design constant of this resolver, not a format
//     fact);
//   - BaseAtlas: input order (stable).
// Per sample the first source that covers the sample (coverage bit 1)
// with a non-nodata height wins; a nodata height or an uncovered
// sample falls through to the next source. If nothing covers, the
// sample is a counted hole: coverage bit 0, height set to the nodata
// sentinel (never 0, never fabricated).
//
// Validation (all before resolution; on failure the out parameters
// are left untouched): sources non-empty; every column non-null with
// nonzero dimensions; heights/coverage sized width*height; coverage
// values 0 or 1; every height finite; all grids equal.
// Never throws.
[[nodiscard]] DemLadderStatus resolve_dem_ladder(
    std::span<const DemNamedColumn> sources, DemResolvedColumn& out_column,
    DemLadderStats& out_stats);

}  // namespace polanaearth::data