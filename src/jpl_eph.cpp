/**
 * @file jpl_eph.cpp
 * @brief Evaluate JPL coefficient records and form relative states.
 * @author Watson
 */
// SPDX-License-Identifier: GPL-3.0-or-later
#include "jpl_eph/jpl_eph.hpp"

#include "binary_reader.hpp"
#include "chebyshev.hpp"
#include "file_format.hpp"

#include <algorithm>
#include <cmath>
#include <filesystem>
#include <optional>
#include <utility>

namespace jpl::eph {
namespace {

using enum Body;
using Series = std::array<double, 9>;
constexpr std::size_t emb_index = 2;
constexpr std::size_t lunar_index = 9;

auto invalid(const char *message) {
  return std::unexpected(Status{ErrorCode::kInvalidArgument, message});
}

auto overflow() {
  return std::unexpected(Status{ErrorCode::kCorruptFile, "Nonfinite interpolated state"});
}

template <std::size_t N> bool finite(const std::array<double, N> &values) {
  return std::ranges::all_of(values, [](double v) { return std::isfinite(v); });
}

bool finite(const CartesianState &state) {
  return finite(state.position_m) && finite(state.velocity_mps) && finite(state.acceleration_mps2);
}

bool valid(Body body) { return body >= Mercury && body <= EarthMoonBarycenter; }
bool valid(DerivativeOrder order) {
  return order >= DerivativeOrder::position && order <= DerivativeOrder::acceleration;
}

bool earth_moon(Body target, Body center) {
  return (target == Earth && center == Moon) || (target == Moon && center == Earth);
}

std::size_t series_index(Body body) {
  if (body == EarthMoonBarycenter)
    return emb_index;
  return static_cast<std::size_t>(body) - 1;
}

struct RecordTime {
  std::uint32_t index;
  double fraction;
  double residual;
};

// Recover the residual of the rounded JD sum. Add it back only after removing
// the record's start date so that a sub-microsecond offset survives.
Result<RecordTime> locate(TdbEpoch epoch, const Metadata &m) {
  const double jd = epoch.jd + epoch.offset_days;
  if (!std::isfinite(jd))
    return invalid("Nonfinite TDB date");
  const double part = jd - epoch.jd;
  const double residual = (epoch.jd - (jd - part)) + (epoch.offset_days - part);
  if (jd < m.ephem_start || jd > m.ephem_end || (jd == m.ephem_start && residual < 0) ||
      (jd == m.ephem_end && residual > 0)) {
    return std::unexpected(Status{ErrorCode::kOutOfRange, "Epoch outside ephemeris range"});
  }

  auto index = static_cast<std::uint32_t>((jd - m.ephem_start) / m.ephem_step);
  double elapsed = jd - (m.ephem_start + index * m.ephem_step);
  // JPL STATE starts a new record at each shared boundary. Step back only
  // for the final endpoint or a split date that rounded up to the boundary.
  if (index > 0 && (elapsed + residual < 0 || jd == m.ephem_end)) {
    --index;
    elapsed += m.ephem_step;
  }
  return RecordTime{index, elapsed / m.ephem_step, residual / m.ephem_step};
}

AstronomicalState unpack(const Series &v) {
  return {{v[0], v[1], v[2]}, {v[3], v[4], v[5]}, {v[6], v[7], v[8]}};
}

CartesianState to_si(const AstronomicalState &state, double au_km, DerivativeOrder order) {
  constexpr double day = 86400;
  const double meters = au_km * 1000;
  CartesianState result;
  for (std::size_t i = 0; i < 3; ++i) {
    result.position_m[i] = state.position_au[i] * meters;
    if (order >= DerivativeOrder::velocity)
      result.velocity_mps[i] = state.velocity_au_per_day[i] * (meters / day);
    if (order == DerivativeOrder::acceleration)
      result.acceleration_mps2[i] = state.acceleration_au_per_day2[i] * (meters / (day * day));
  }
  return result;
}

template <class T, class Sample>
BatchResult batch(std::span<const TdbEpoch> epochs, std::span<T> output, Sample sample) {
  if (epochs.size() != output.size())
    return std::unexpected(
        BatchError{0, {ErrorCode::kInvalidArgument, "Expected one output per epoch"}});
  for (std::size_t i = 0; i < epochs.size(); ++i) {
    auto value = sample(epochs[i]);
    if (!value)
      return std::unexpected(BatchError{i, std::move(value.error())});
    output[i] = *value;
  }
  return {};
}
} // namespace

// Each open model owns a unique path object. Holding it here also distinguishes
// a replacement file opened at the same path after the previous model closed.
struct Workspace::Storage {
  explicit Storage(std::shared_ptr<const std::filesystem::path> source)
      : path(std::move(source)), reader(*path) {}
  std::shared_ptr<const std::filesystem::path> path;
  internal::BinaryReader reader;
  std::vector<double> coefficients;
  std::optional<std::uint32_t> record;
  internal::InterpolationInfo basis{};
  internal::InterpolationTime time{};

  void interpolate(const Metadata &m, std::size_t row, int orders, std::span<double> out) {
    const auto [offset, terms, intervals] = m.series[row];
    const auto dimension = internal::dimension(row);
    internal::interpolate(basis, std::span(coefficients).subspan(offset - 1), time, terms,
                          dimension, intervals, orders, out);
  }

  // Scale each native series before differencing, preserving the arithmetic of
  // the published DE reference comparisons.
  Series body(const Metadata &m, std::size_t row, int orders) {
    Series values{};
    interpolate(m, row, orders, values);
    const double scale = 1. / m.au_km;
    for (int i = 0; i < 3 * orders; ++i)
      values[i] *= scale;
    return values;
  }

  Series relative(const Metadata &m, Body target, Body center, DerivativeOrder order,
                  Series *geocentric_moon = nullptr) {
    const int orders = std::to_underlying(order) + 1;
    if (earth_moon(target, center)) {
      auto lunar = body(m, lunar_index, orders);
      if (target == Earth)
        for (int i = 0; i < 3 * orders; ++i)
          lunar[i] = -lunar[i];
      return lunar;
    }

    // A single EMB and lunar interpolation suffices for every Earth or Moon pair.
    const bool use_earth = target == Earth || target == Moon || center == Earth || center == Moon;
    Series lunar{}, emb{};
    if (use_earth) {
      // EMB and Sun share a subinterval grid on DE440. Keep them adjacent
      // so the solar interpolation can reuse the EMB polynomial basis.
      lunar = body(m, lunar_index, orders);
      emb = body(m, emb_index, orders);
      if (geocentric_moon)
        *geocentric_moon = lunar;
    }
    const auto barycentric = [&](Body id) -> Series {
      if (id == SolarSystemBarycenter)
        return {};
      if (id == EarthMoonBarycenter && use_earth)
        return emb;
      if (id != Earth && id != Moon)
        return body(m, series_index(id), orders);
      Series state{};
      for (int i = 0; i < 3 * orders; ++i) {
        const double earth = emb[i] - lunar[i] / (1. + m.emrat);
        state[i] = id == Earth ? earth : lunar[i] + earth;
      }
      return state;
    };
    auto result = barycentric(target);
    const auto origin = barycentric(center);
    for (int i = 0; i < 3 * orders; ++i)
      result[i] -= origin[i];
    return result;
  }
};

Workspace::Workspace() noexcept = default;
Workspace::Workspace(Workspace &&) noexcept = default;
Workspace &Workspace::operator=(Workspace &&) noexcept = default;
Workspace::~Workspace() = default;

Ephemeris::Ephemeris(std::filesystem::path path, Metadata metadata,
                     std::vector<std::array<char, 6>> names, std::vector<double> values)
    : path_(std::make_shared<const std::filesystem::path>(std::move(path))),
      metadata_(std::move(metadata)), names_(std::move(names)), values_(std::move(values)) {}

Result<std::shared_ptr<const Ephemeris>> Ephemeris::open(const std::filesystem::path &file) {
  std::error_code ec;
  auto path = std::filesystem::canonical(file, ec);
  if (ec)
    return std::unexpected(
        Status{ErrorCode::kIo, "Cannot resolve ephemeris path: " + ec.message()});
  auto parsed = internal::parse_ephemeris_file(path);
  if (!parsed)
    return std::unexpected(std::move(parsed.error()));
  return std::shared_ptr<const Ephemeris>(
      new Ephemeris(std::move(path), std::move(parsed->metadata), std::move(parsed->names),
                    std::move(parsed->values)));
}

bool Ephemeris::supports(Body target, Body center) const noexcept {
  if (!valid(target) || !valid(center))
    return false;
  if (target == center)
    return true;
  if (earth_moon(target, center))
    return metadata_.series[lunar_index].available();
  const auto present = [&](Body body) {
    if (body == SolarSystemBarycenter)
      return true;
    if (body == Earth || body == Moon)
      return metadata_.series[emb_index].available() && metadata_.series[lunar_index].available();
    return metadata_.series[series_index(body)].available();
  };
  return present(target) && present(center);
}

Result<void> Ephemeris::validate_records(TdbEpoch start, TdbEpoch stop) const {
  // Select exactly the same records as a lookup, including split dates at boundaries.
  const auto a = locate(start, metadata_);
  if (!a)
    return std::unexpected(Status{a.error().code, "First endpoint: " + a.error().message});
  const auto b = locate(stop, metadata_);
  if (!b)
    return std::unexpected(Status{b.error().code, "Last endpoint: " + b.error().message});
  const auto [first, last] = std::minmax(a->index, b->index);
  internal::BinaryReader reader(*path_);
  std::vector<double> record(metadata_.ncoeff);
  for (auto i = first; i <= last; ++i) {
    const auto status = internal::read_record(reader, metadata_, i, record);
    if (!status)
      return std::unexpected(Status{status.error().code,
                                    "record " + std::to_string(i) + ": " + status.error().message});
  }
  return {};
}

Result<Workspace::Storage *> Ephemeris::prepare(TdbEpoch epoch, Workspace &workspace) const {
  auto when = locate(epoch, metadata_);
  if (!when)
    return std::unexpected(std::move(when.error()));
  auto &storage = workspace.storage_;
  if (!storage || storage->path != path_) {
    auto next = std::make_unique<Workspace::Storage>(path_);
    if (!next->reader.is_open())
      return std::unexpected(Status{ErrorCode::kIo, "Cannot open workspace reader"});
    next->coefficients.resize(metadata_.ncoeff);
    storage = std::move(next);
  }
  if (storage->record != when->index) {
    auto read =
        internal::read_record(storage->reader, metadata_, when->index, storage->coefficients);
    if (!read) {
      storage.reset();
      return std::unexpected(std::move(read.error()));
    }
    storage->record = when->index;
  }
  storage->time = {when->fraction, metadata_.ephem_step, when->residual};
  return storage.get();
}

Result<AstronomicalState> Ephemeris::state_au(TdbEpoch epoch, Body target, Body center,
                                              DerivativeOrder order, Workspace &workspace) const {
  if (!valid(order) || !valid(target) || !valid(center))
    return invalid("Invalid body or derivative order");
  if (target == center) {
    if (auto time = locate(epoch, metadata_); !time)
      return std::unexpected(std::move(time.error()));
    return AstronomicalState{};
  }
  if (!supports(target, center))
    return std::unexpected(Status{ErrorCode::kUnsupported, "Requested body absent from kernel"});
  auto storage = prepare(epoch, workspace);
  if (!storage)
    return std::unexpected(std::move(storage.error()));
  const auto values = (*storage)->relative(metadata_, target, center, order);
  if (!finite(values))
    return overflow();
  return unpack(values);
}

Result<CartesianState> Ephemeris::state_si(TdbEpoch epoch, Body target, Body center,
                                           DerivativeOrder order, Workspace &workspace) const {
  auto state = state_au(epoch, target, center, order, workspace);
  if (!state)
    return std::unexpected(std::move(state.error()));
  const auto result = to_si(*state, metadata_.au_km, order);
  if (!finite(result))
    return overflow();
  return result;
}

Result<EarthEphemeris> Ephemeris::earth_ephemeris(TdbEpoch epoch, DerivativeOrder order,
                                                  Workspace &workspace) const {
  if (!valid(order))
    return invalid("Invalid derivative order");
  if (!supports(Sun, Earth))
    return std::unexpected(Status{ErrorCode::kUnsupported, "Missing solar, lunar or EMB series"});
  auto storage = prepare(epoch, workspace);
  if (!storage)
    return std::unexpected(std::move(storage.error()));
  Series lunar{};
  const auto solar = (*storage)->relative(metadata_, Sun, Earth, order, &lunar);
  const EarthEphemeris result{to_si(unpack(solar), metadata_.au_km, order),
                              to_si(unpack(lunar), metadata_.au_km, order)};
  if (!finite(result.sun) || !finite(result.moon))
    return overflow();
  return result;
}

BatchResult Ephemeris::state_si_batch(std::span<const TdbEpoch> epochs, Body target, Body center,
                                      DerivativeOrder order, std::span<CartesianState> output,
                                      Workspace &workspace) const {
  return batch(epochs, output,
               [&](TdbEpoch t) { return state_si(t, target, center, order, workspace); });
}

BatchResult Ephemeris::earth_ephemeris_batch(std::span<const TdbEpoch> epochs,
                                             DerivativeOrder order,
                                             std::span<EarthEphemeris> output,
                                             Workspace &workspace) const {
  return batch(epochs, output, [&](TdbEpoch t) { return earth_ephemeris(t, order, workspace); });
}

Result<std::array<double, 6>> Ephemeris::auxiliary(TdbEpoch epoch, std::size_t row,
                                                   Workspace &workspace) const {
  if (!metadata_.series[row].available())
    return std::unexpected(Status{ErrorCode::kUnsupported, "Auxiliary series absent from kernel"});
  auto storage = prepare(epoch, workspace);
  if (!storage)
    return std::unexpected(std::move(storage.error()));
  std::array<double, 6> values{};
  (*storage)->interpolate(metadata_, row, 2, values);
  if (!finite(values))
    return overflow();
  return values;
}

Result<AngularState<2>> Ephemeris::nutations(TdbEpoch epoch, Workspace &workspace) const {
  auto v = auxiliary(epoch, 11, workspace);
  if (!v)
    return std::unexpected(std::move(v.error()));
  return AngularState<2>{{(*v)[0], (*v)[1]}, {(*v)[2], (*v)[3]}};
}
Result<AngularState<3>> Ephemeris::librations(TdbEpoch epoch, Workspace &workspace) const {
  auto v = auxiliary(epoch, 12, workspace);
  if (!v)
    return std::unexpected(std::move(v.error()));
  return AngularState<3>{{(*v)[0], (*v)[1], (*v)[2]}, {(*v)[3], (*v)[4], (*v)[5]}};
}
Result<MantleRotation> Ephemeris::mantle_rotation(TdbEpoch epoch, Workspace &workspace) const {
  auto v = auxiliary(epoch, 13, workspace);
  if (!v)
    return std::unexpected(std::move(v.error()));
  return MantleRotation{{(*v)[0], (*v)[1], (*v)[2]}, {(*v)[3], (*v)[4], (*v)[5]}};
}
Result<TimeOffset> Ephemeris::tt_minus_tdb(TdbEpoch epoch, Workspace &workspace) const {
  auto v = auxiliary(epoch, 14, workspace);
  if (!v)
    return std::unexpected(std::move(v.error()));
  return TimeOffset{(*v)[0], (*v)[1]};
}
} // namespace jpl::eph
