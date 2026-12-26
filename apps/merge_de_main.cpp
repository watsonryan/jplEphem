/**
 * @file merge_de_main.cpp
 * @brief Merge aligned, compatible DE kernels without duplicating records.
 * @author Watson
 */
// SPDX-License-Identifier: GPL-3.0-or-later
#include "jpl_eph/jpl_eph.hpp"
#include "kernel_output.hpp"

#include <algorithm>
#include <bit>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <memory>
#include <utility>
#include <vector>

namespace {
using jpl::eph::Ephemeris;

/// Only combine files with the same record encoding, scales and constants.
bool compatible(const Ephemeris &a, const Ephemeris &b) {
  const auto &x = a.metadata();
  const auto &y = b.metadata();
  return x.ephemeris_version == y.ephemeris_version && x.ephem_step == y.ephem_step &&
         x.recsize == y.recsize && x.swap_bytes == y.swap_bytes && x.au_km == y.au_km &&
         x.emrat == y.emrat && x.series == y.series &&
         std::ranges::equal(a.constant_names(), b.constant_names()) &&
         std::ranges::equal(a.constant_values(), b.constant_values()) &&
         std::fmod(x.ephem_start - y.ephem_start, x.ephem_step) == 0;
}

/// Use the last input's closing date in both binary and text headers.
void update_header(std::vector<char> &block, const Ephemeris &last) {
  const auto &meta = last.metadata();
  auto end = std::bit_cast<std::uint64_t>(meta.ephem_end);
  if (meta.swap_bytes)
    end = std::byteswap(end);
  std::memcpy(block.data() + 2660, &end, sizeof(end));
  std::ifstream input(last.path(), std::ios::binary);
  input.exceptions(std::ios::badbit | std::ios::failbit);
  input.seekg(2 * 84);
  input.read(block.data() + 2 * 84, 84);
}

} // namespace

/// Prefer the later file for overlapping records when it extends coverage.
int main(int argc, char **argv) try {
  if (argc < 4) {
    std::cerr << "usage: merge_de <output-eph> <input1> <input2> [inputN...]\n";
    return 2;
  }

  const std::filesystem::path destination(argv[1]);
  const bool existing = std::filesystem::exists(destination);
  std::vector<std::shared_ptr<const Ephemeris>> inputs;
  for (int i = 2; i < argc; ++i) {
    const std::filesystem::path source(argv[i]);
    if (existing && std::filesystem::equivalent(destination, source)) {
      std::cerr << "Output would overwrite input " << argv[i] << '\n';
      return 1;
    }
    auto model = Ephemeris::open(source);
    if (!model) {
      std::cerr << argv[i] << ": " << model.error().message << '\n';
      return 1;
    }
    if (!inputs.empty() && !compatible(*inputs.front(), **model)) {
      std::cerr << "Incompatible kernel or record grid: " << argv[i] << '\n';
      return 1;
    }
    inputs.push_back(std::move(*model));
  }

  std::stable_sort(inputs.begin(), inputs.end(), [](const auto &a, const auto &b) {
    return a->metadata().ephem_start < b->metadata().ephem_start;
  });
  std::vector<std::shared_ptr<const Ephemeris>> files;
  for (const auto &input : inputs) {
    const auto &meta = input->metadata();
    if (!files.empty()) {
      const double previous_end = files.back()->metadata().ephem_end;
      if (meta.ephem_start > previous_end) {
        std::cerr << "Gap before " << input->path() << '\n';
        return 1;
      }
      if (meta.ephem_end <= previous_end)
        continue;
    }
    files.push_back(input);
  }

  std::vector<char> block(files.front()->metadata().recsize);
  const auto size = static_cast<std::streamsize>(block.size());
  jpl::eph::internal::KernelOutput output(destination);
  auto &out = output.stream();
  for (std::size_t i = 0; i < files.size(); ++i) {
    std::ifstream in(files[i]->path(), std::ios::binary);
    in.exceptions(std::ios::badbit | std::ios::failbit);
    if (i == 0) {
      in.read(block.data(), size);
      update_header(block, *files.back());
      out.write(block.data(), size);
      in.read(block.data(), size);
      out.write(block.data(), size);
    } else {
      in.seekg(2 * size);
    }
    const auto &meta = files[i]->metadata();
    const auto end = i + 1 == files.size() ? meta.ephem_end : files[i + 1]->metadata().ephem_start;
    const auto count = std::llround((end - meta.ephem_start) / meta.ephem_step);
    for (long long j = 0; j < count; ++j) {
      in.read(block.data(), size);
      out.write(block.data(), size);
    }
  }
  output.finish();
  return 0;
} catch (const std::exception &error) {
  std::cerr << "merge_de: " << error.what() << '\n';
  return 1;
}
