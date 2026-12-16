# OpeNXCrash on Switch 1

## First hardware run

Download OpeNXCrash-switch from the Switch NRO workflow and unzip it. Copy
`OpeNXCrash.nro` to `sdmc:/switch/OpeNXCrash/`. Launch from hbmenu on Horizon
at stock clocks. No game files are needed for the input and log checks.

Move the left stick and check both coordinates. Press A to rescan and + to exit.
Each scan replaces `sdmc:/switch/OpeNXCrash/boot.log` with the latest result.
Without a pack, expect “Cannot open core.pack”. A log write failure appears separately.

For the optional read check, copy only `cooked/core.pack` from a desktop OpenPCrash
installation prepared from your own US disc into `sdmc:/switch/OpeNXCrash/cooked/`.
Use the same upstream revision if the version differs. The probe checks the header,
table and entry bounds and presence of a plan. It does not decode payloads or verify
source hashes. Keep disc files, converted data and logs out of git.

## Developer handoff

Run `make -C nx -j2` with devkitA64, switch-tools and libnx installed, or in
`devkitpro/devkita64`. The output is `nx/build/OpeNXCrash.nro`. Desktop CMake
targets are unchanged. The image tag floats, so record the image digest from CI
when investigating differences between builds.

The probe streams the index using the upstream layout in `src/cook/pack_format.hpp`.
The POSIX reader in `src/cook/pack.cpp` uses mmap. Before integrating that reader,
measure pack sizes and peak memory on hardware and choose a bounded read strategy.
Next verify a real core index on SD and capture boot.log. SDL3, graphics, sound,
simulation and gameplay are outside this diagnostic.
