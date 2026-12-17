# OpeNXCrash on Switch 1

## M1.1 hardware run (0.1.1)

Unzip OpeNXCrash-switch from the Switch NRO workflow into
`sdmc:/switch/OpeNXCrash/`. Keep the existing `cooked/core.pack` there. Use a
desktop OpenPCrash installation prepared from your own US disc. Its Windows
release stores the file under `%APPDATA%\OpenPCrash\OpenPCrash\cooked\`.
Keep disc files, converted data and logs out of git.

Launch once from hbmenu at stock clocks. Wait for the scan, move the left stick,
press A once to repeat, then press + to record input and exit. Collect
`sdmc:/switch/OpeNXCrash/boot.log` before relaunching. Each launch replaces
the log, each rescan appends. A repeated read can benefit from caching.

## Developer handoff

Run `make -C nx -j2` with devkitA64, switch-tools and libnx installed, or in
`devkitpro/devkita64`. Output is `nx/build/OpeNXCrash.nro`. The image tag floats.
The 0.1.0 hardware log confirmed a version 8 index, 63 entries, 4,936,384 bytes.
The desktop writer hashes the plan alone. A matching hash says nothing about
integrity of other payloads. The shared hash now lives in pack_format.hpp.

0.1.1 reads core once per scan (16 MiB cap), checks texture mip byte counts,
then decodes the plan, manifest, stage and fighter tables with upstream io layouts.
The 32 MiB cumulative budget counts requested elements, string bytes and estimated
map node storage. It excludes allocator overhead. Process memory samples bracket
the scan after temporary data is freed and cannot measure peak use. The time for
fread excludes open and allocation. Unassigned manifest rows are allowed.
Unresolved rows name a pack absent from the plan. No secondary pack is required.

Next review the four results, reference counts and repeat timings. A successful
scan still leaves secondary packs, model and texture loading, simulation, sound
and graphics unverified. Avoid loading every pack at once on Horizon.

## M1.2 bulk pack loading (0.1.2)

Hardware 0.1.1 passed on 2026-12-16: all four table payloads decoded,
all 10 texture layouts valid, 408 packs in the plan, 1637 manifest rows and
zero unresolved or unassigned assets. The two reads took 57.056 and 60.137 ms;
index and decode 7.357 and 7.391 ms. Input and + exit confirmed.
The process memory counter includes reserved memory and is not a peak
allocator measurement.

Copy the full desktop-generated cooked/ folder onto the SD card at
sdmc:/switch/OpeNXCrash/cooked/. Copy the new NRO and run once. The diagnostic
scans core and every named secondary pack on disk using the actual shared
Pack reader with the Horizon buffered backend. It checks plan hashes,
decodes model, motion and collision records and validates texture block
layout. It does not parse S-expressions, render graphics or run the
simulation. No assets are shipped in the NRO.

The 128 MiB per-pack input limit and the 32 MiB per-payload estimated
decoded allocation limit are provisional. Large legitimate packs may
exceed those limits; log these rather than rejecting the asset permanently.
Core stays in memory, secondary packs and decoded values are released
individually. The full sweep reads each present pack once. A missing
file is counted separately from malformed or oversized packs.
Hold + between packs to stop early. Report boot.log and packs.log from
the application folder. packs.log is flushed between packs so a partial
log is still useful. There is no need to rescan with A for this build.

MeshVertex now has an independent header with the unchanged 36-byte layout,
allowing native model decoding without SDL headers. The POSIX desktop
reader still uses mmap. A synthetic pack generated with the desktop writer
was inspected successfully in a host build of the buffered backend.
