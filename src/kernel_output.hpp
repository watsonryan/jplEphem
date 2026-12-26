/**
 * @file kernel_output.hpp
 * @brief Publish a binary kernel only after writing and verifying complete records.
 * @author Watson
 */
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "binary_reader.hpp"
#include "file_format.hpp"
#include <vector>

#include <filesystem>
#include <fstream>
#include <stdexcept>
#include <system_error>

namespace jpl::eph::internal {

/// Keep incomplete conversions out of the destination, including on read failures.
class KernelOutput {
public:
  explicit KernelOutput(const std::filesystem::path &path)
      : destination_(path), temporary_(path.string() + ".partial") {
    output_.exceptions(std::ios::failbit | std::ios::badbit);
    output_.open(temporary_, std::ios::binary | std::ios::noreplace);
  }

  KernelOutput(const KernelOutput &) = delete;
  KernelOutput &operator=(const KernelOutput &) = delete;

  ~KernelOutput() {
    if (!temporary_.empty()) {
      output_.exceptions(std::ios::goodbit);
      if (output_.is_open())
        output_.close();
      std::error_code ignored;
      std::filesystem::remove(temporary_, ignored);
    }
  }

  std::ostream &stream() noexcept { return output_; }

  void finish() {
    output_.close();
    verify();
    std::filesystem::rename(temporary_, destination_);
    temporary_.clear();
  }

private:
  // Opening a model intentionally defers record I/O. A converter must check
  // every output record, including the last one, before replacing a file.
  void verify() const {
    const auto file = ParseEphemerisFile(temporary_.string());
    if (!file)
      throw std::runtime_error(file.error().message);
    const auto &meta = file->metadata;
    BinaryReader reader(temporary_.string());
    const auto count =
        static_cast<std::uint32_t>((meta.ephem_end - meta.ephem_start) / meta.ephem_step);
    if (reader.Size() != (std::uint64_t{count} + 2) * meta.recsize)
      throw std::runtime_error("Output size does not match ephemeris coverage.");
    std::vector<double> record(meta.ncoeff);
    for (std::uint32_t i = 0; i < count; ++i) {
      auto status = ReadRecord(reader, meta, i, record);
      if (!status)
        throw std::runtime_error(status.error().message);
    }
  }

  std::filesystem::path destination_;
  std::filesystem::path temporary_;
  std::ofstream output_;
};

} // namespace jpl::eph::internal
