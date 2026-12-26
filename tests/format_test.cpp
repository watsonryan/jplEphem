/**
 * @file format_test.cpp
 * @brief Exercise binary DE header and record loading with both byte orders.
 * @author Watson
 */
// SPDX-License-Identifier: GPL-3.0-or-later
#include "file_format.hpp"

#include "binary_reader.hpp"
#include "fixture.hpp"

#include <algorithm>
#include <array>
#include <bit>
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <limits>
#include <span>
#include <stdexcept>
#include <string_view>
#include <vector>

namespace {
using namespace jpl::eph;
namespace fs = std::filesystem;

constexpr std::size_t kHeader = 2652;
constexpr std::size_t kIpt = kHeader + 44;
constexpr std::size_t kExtended = 2856 + 6;
constexpr std::size_t kWords = 422;
constexpr std::size_t kBytes = kWords * sizeof(double);
constexpr double kStart = 2451544.5;
constexpr double kAu = 149597870.7;

void check(bool condition, const char *message) {
  if (!condition) {
    throw std::runtime_error(message);
  }
}

/// @brief Generate a compact DE file with names and coefficients beyond the original IPT.
struct Fixture {
  std::vector<char> data = std::vector<char>(4 * kBytes);
  bool swap;

  void u32(std::size_t offset, std::uint32_t v) {
    if (swap) {
      v = std::byteswap(v);
    }
    std::memcpy(data.data() + offset, &v, sizeof(v));
  }

  void number(std::size_t offset, double value) {
    auto v = std::bit_cast<std::uint64_t>(value);
    if (swap) {
      v = std::byteswap(v);
    }
    std::memcpy(data.data() + offset, &v, sizeof(v));
  }

  explicit Fixture(bool swapped) : swap(swapped) {
    constexpr std::string_view title = "JPL Planetary Ephemeris DE440/LE440";
    std::copy(title.begin(), title.end(), data.begin());
    std::memcpy(data.data() + 252, "AU    ", 6);
    std::memcpy(data.data() + 2856, "EXTRA ", 6);
    number(kHeader, kStart);
    number(kHeader + 8, kStart + 64);
    number(kHeader + 16, 32.0);
    u32(kHeader + 24, 401);
    number(kHeader + 28, kAu);
    number(kHeader + 36, 81.3);
    const auto series = [this](std::size_t at, std::uint32_t start, std::uint32_t terms = 2,
                               std::uint32_t intervals = 1) {
      u32(at, start);
      u32(at + 4, terms);
      u32(at + 8, intervals);
    };
    series(kIpt, 3, 16, 8);
    series(kIpt + 2 * 12, 387);
    series(kIpt + 9 * 12, 393);
    series(kIpt + 10 * 12, 399);
    series(kIpt + 11 * 12, 405);
    u32(kIpt + 12 * 12, 440);
    series(kIpt + 12 * 12 + 4, 409);
    series(kExtended, 415);
    series(kExtended + 12, 421);
    number(kBytes, kAu);
    number(kBytes + 400 * 8, 4.25);
    for (std::size_t n = 0; n < 2; ++n) {
      const auto offset = (2 + n) * kBytes;
      number(offset, kStart + 32.0 * static_cast<double>(n));
      number(offset + 8, kStart + 32.0 * static_cast<double>(n + 1));
      number(offset + 414 * 8, 2.0);
      number(offset + 415 * 8, 16.0);
      number(offset + 418 * 8, -4.0);
      number(offset + 419 * 8, -8.0);
      number(offset + kBytes - 8, static_cast<double>(n) + 0.25);
    }
  }

  void write(const fs::path &path) const {
    std::ofstream out(path, std::ios::binary);
    out.exceptions(std::ios::badbit | std::ios::failbit);
    out.write(data.data(), static_cast<std::streamsize>(data.size()));
    out.close();
  }
};

void check_header(const fs::path &path, bool swap, bool capped) {
  Fixture f(swap);
  if (capped) {
    f.u32(kHeader + 24, 400);
  }
  f.write(path);
  const auto result = internal::parse_ephemeris_file(path);
  check(result.has_value(), "Valid extended header rejected");
  const auto &parsed = result.value();
  const auto &m = parsed.metadata;
  check(m.ncoeff == kWords && m.recsize == kBytes && m.kernel_size == 2 * kWords,
        "Extended pointers must contribute to the record size");
  check(m.ephemeris_version == 440 && m.swap_bytes == swap &&
            m.series[14] == SeriesDescriptor{421, 2, 1},
        "Wrong DE version, byte order, or TT-TDB descriptor");
  check(m.series[0].offset == 3 && m.series[0].terms == 16 && m.series[0].intervals == 8 &&
            !m.series[1].available() && m.series[12].available() &&
            m.series[12] == SeriesDescriptor{409, 2, 1} &&
            m.series[13] == SeriesDescriptor{415, 2, 1},
        "Incorrect standard, absent or extended series descriptors");
  check(m.ncon == 401 && parsed.names.size() == 401 &&
            std::string_view(parsed.names.back().data(), 6) == "EXTRA " &&
            parsed.values.size() == 401 && parsed.values.front() == kAu &&
            parsed.values.back() == 4.25,
        "Bad extended constant names or values");
  internal::BinaryReader reader(path);
  std::array<double, kWords> record{};
  check(internal::read_record(reader, m, 1, record).has_value() && record.back() == 1.25,
        "Wrong record stride or byte order");
  check(!internal::read_record(reader, m, 2, record), "Nonexistent record accepted");
  check(!internal::read_record(reader, m, 0, std::span(record).first(4)),
        "Short destination accepted");
  check(internal::read_record(reader, m, 0, record).has_value() && record.back() == 0.25,
        "Backward seek failed");

  // Access both extra series through the public API to check units and dimensions.
  const auto model = Ephemeris::open(path).value();
  Workspace workspace;
  const auto omega = model->mantle_rotation({kStart + 16}, workspace);
  check(omega && omega->angular_velocity_rad_per_day == Vector3{2, 0, -4} &&
            omega->angular_acceleration_rad_per_day2 == Vector3{1, 0, -0.5},
        "Incorrect mantle series");
  const auto boundary = model->tt_minus_tdb({kStart + 32}, workspace);
  check(boundary && boundary->seconds == -1.25 && boundary->seconds_per_day == 1.25 / 16,
        "TT-TDB must use the next record at a shared boundary");
  const auto time = model->tt_minus_tdb({kStart + 64}, workspace);
  check(time && time->seconds == 1.25 && time->seconds_per_day == 1.25 / 16,
        "Incorrect TT-TDB series");
}

/// @brief A bad interval must leave earlier intervals accessible.
void check_records(const fs::path &path) {
  auto reject_second = [&](auto edit, ErrorCode expected) {
    Fixture f(false);
    edit(f);
    f.write(path);
    const auto parsed = internal::parse_ephemeris_file(path);
    check(parsed.has_value(), "Record validation must be lazy");
    internal::BinaryReader reader(path);
    std::array<double, kWords> record{};
    const auto &m = parsed.value().metadata;
    const auto result = internal::read_record(reader, m, 1, record);
    check(!result && result.error().code == expected, "Unexpected status for bad second record");
    check(internal::read_record(reader, m, 0, record).has_value() && record.back() == 0.25,
          "Valid first record unavailable after failed read");
  };
  reject_second([](Fixture &f) { f.data.pop_back(); }, ErrorCode::kIo);
  reject_second([](Fixture &f) { f.number(3 * kBytes, kStart); }, ErrorCode::kCorruptFile);
  reject_second(
      [](Fixture &f) { f.number(4 * kBytes - 8, std::numeric_limits<double>::quiet_NaN()); },
      ErrorCode::kCorruptFile);
}

void check_overflow(const fs::path &path) {
  Fixture f(false);
  constexpr auto large = std::numeric_limits<double>::max();
  // Overflow on the final kilometer-to-meter conversion and in a two-term sum.
  f.number(2 * kBytes + 398 * 8, large / 2);
  f.number(2 * kBytes + 414 * 8, large);
  f.number(2 * kBytes + 415 * 8, large);
  f.write(path);
  const auto model = Ephemeris::open(path).value();
  Workspace ws;
  // Three quarters into the first record, T1 = 0.5 and the sum overflows.
  const TdbEpoch epoch{kStart + 24};
  const auto solar = model->state_si(epoch, Body::Sun, Body::Earth, DerivativeOrder::position, ws);
  check(!solar && solar.error().code == ErrorCode::kCorruptFile, "Nonfinite solar state");
  check(!model->earth_ephemeris(epoch, DerivativeOrder::velocity, ws), "Nonfinite pair");
  check(!model->mantle_rotation(epoch, ws), "Nonfinite mantle rotation");
}

void check_invalid_headers(const fs::path &path) {
  auto reject = [&](auto edit, const char *reason) {
    Fixture f(false);
    edit(f);
    f.write(path);
    check(!internal::parse_ephemeris_file(path), reason);
  };
  reject([](Fixture &f) { f.number(kHeader + 28, 0); }, "Zero AU accepted");
  reject([](Fixture &f) { f.number(kHeader + 28, std::numeric_limits<double>::max()); },
         "Overflow in conversion from AU to meters");
  reject([](Fixture &f) { f.number(kHeader + 28, std::numeric_limits<double>::denorm_min()); },
         "Overflow in conversion from km to AU");
  reject([](Fixture &f) { f.number(kHeader + 36, std::numeric_limits<double>::quiet_NaN()); },
         "Nonfinite Earth/Moon mass ratio accepted");
  reject([](Fixture &f) { f.number(kHeader + 8, kStart + 63); },
         "Incomplete record interval accepted");
  reject([](Fixture &f) { f.number(kBytes, std::numeric_limits<double>::infinity()); },
         "Nonfinite constant accepted");
  reject([](Fixture &f) { f.u32(kIpt + 4, 33); }, "Unsupported polynomial order accepted");
  reject([](Fixture &f) { f.u32(kIpt + 8, 0); }, "Partial descriptor accepted");
  reject([](Fixture &f) { f.u32(kIpt + 2 * 12, 386); }, "Overlapping coefficients accepted");
  reject([](Fixture &f) { f.u32(kExtended + 12, 422); }, "Inconsistent extended pointer accepted");
  reject([](Fixture &f) { f.u32(kHeader + 24, 423); }, "Too many constants for record accepted");
  reject([](Fixture &f) { f.data.resize(kHeader + 4); }, "Short header accepted");
  reject([](Fixture &f) { f.data.resize(2 * kBytes - 1); }, "Short constants record accepted");
}

} // namespace

int main() try {
  const test::Scratch tmp;
  const auto path = tmp.dir / "test.de";
  for (bool swap : {false, true}) {
    check_header(path, swap, false);
    check_header(path, swap, true);
  }
  check_invalid_headers(path);
  check_records(path);
  check_overflow(path);
  return 0;
} catch (const std::exception &e) {
  std::cerr << e.what() << '\n';
  return 1;
}
