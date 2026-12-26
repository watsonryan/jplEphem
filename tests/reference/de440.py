#!/usr/bin/env python3
## @file de440.py
# @brief Reproduce the DE440 testpo and record-boundary digests with JPL's Fortran reader.
# @author Watson
# SPDX-License-Identifier: GPL-3.0-or-later
"""Print the testpo digest followed by the boundary digest. Requires gfortran and local inputs."""

import argparse
from hashlib import sha256
from pathlib import Path
import subprocess
from tempfile import TemporaryDirectory

# Print the binary64 bits directly so the comparison has no decimal rounding step.
DRIVER = """
program de440
  use iso_fortran_env, only: int64, real64
  implicit none
  integer :: i, target, center, component
  real(real64) :: epoch(2), state(6)
  character(3) :: tag

  do
    read(*,'(a3)') tag
    if (tag == 'EOT') exit
  end do
  do i = 1, 13201
    read(*,'(15x,f10.1,3i3)') epoch(1), target, center, component
    call pleph(epoch(1), target, center, state)
    write(*,'(z16.16)') transfer(state(component), 0_int64)
  end do

  do i = 0, 12556
    epoch = [2287184.5_real64 + 32*i, 0.0_real64]
    do target = 11, 10, -1
      call dpleph(epoch, target, 3, state)
      write(*,'(z16.16)') transfer(state, [0_int64])
    end do
  end do
end program de440
"""


def verify(path, expected):
    """Reject any input other than the reference file before running the reader."""
    digest = sha256()
    with path.open("rb") as stream:
        for block in iter(lambda: stream.read(1024 * 1024), b""):
            digest.update(block)
    if digest.hexdigest() != expected:
        raise SystemExit(f"Incorrect SHA-256 for {path}")


def configure_reader(path):
    """Select FSIZER3, byte record lengths and JPL's SPLIT over the Fortran intrinsic."""
    source = path.read_text(encoding="ascii")
    source = source[source.index("      SUBROUTINE FSIZER3"):]
    source = source.replace("       NRECL=\n", "       NRECL=4\n")
    source = source.replace("      KSIZE = \n", "      KSIZE = 2036\n")
    source = source.replace("C        CALL FSIZER3", "         CALL FSIZER3")
    return source.replace("      DIMENSION ET2(2)", "      EXTERNAL SPLIT\n      DIMENSION ET2(2)")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("testeph", type=Path, help="JPL testeph.f")
    parser.add_argument("kernel", type=Path, help="linux_p1550p2650.440")
    parser.add_argument("testpo", type=Path, help="testpo.440")
    args = parser.parse_args()
    verify(args.testeph, "18f32f073c1a345850d9deebc8b53b06c83a386c066b566f65001b51adeb7120")
    verify(args.kernel, "29915576d0a6555766b99485ac3056ee415e86df4fce282611c31afb329ad062")
    verify(args.testpo, "45084a7f406b8e41032e7d99dd8042d4df97a9f752a68c06d1a27af16693429f")

    with TemporaryDirectory() as directory:
        work = Path(directory)
        (work / "JPLEPH").symlink_to(args.kernel.resolve())
        (work / "reader.f").write_text(configure_reader(args.testeph), encoding="ascii")
        (work / "driver.f90").write_text(DRIVER, encoding="ascii")
        subprocess.run(
            ["gfortran", "-O2", "-std=legacy", "-fno-automatic", "-fno-fast-math",
             "-ffp-contract=off", "reader.f", "driver.f90", "-o", "de440"],
            cwd=work, check=True,
        )
        with args.testpo.open("rb") as testpo:
            rows = subprocess.check_output(["./de440"], cwd=work, stdin=testpo).splitlines()

    if len(rows) != 13201 + 12557 * 12 or any(len(row) != 16 for row in rows):
        raise SystemExit("Incomplete or malformed Fortran output")
    for group in (rows[:13201], rows[13201:]):
        print(sha256(b"".join(row.lower() + b"\n" for row in group)).hexdigest())


if __name__ == "__main__":
    main()
