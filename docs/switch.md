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
