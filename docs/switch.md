# PhantomCrash-NX on Switch 1

M5.9+ uses `sdmc:/switch/PhantomCrash-NX/PhantomCrash-NX.nro`. Rename the whole
old SD directory as described in the latest milestone below; earlier milestones
retain their historical paths and filenames for reproducibility.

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

## M2 headless simulator (0.2.0)

M1.2 passed on hardware on 2026-12-17. All 408 packs were present and valid;
the secondary sweep read 593,117,216 bytes in 10.075 seconds, largest pack
20,429,968 bytes. Zero model, motion, collision or texture layout failures.
Core plus secondary: 5,569 textures, 227 model sets, 105 motion sets, eight
collision grids. Controller and clean exit were logged.

The next workflow builds the prior diagnostic and the upstream pc_sim as
two NROs in one artifact. Use OpeNXCrash-sim.nro alongside the existing cooked/
folder under sdmc:/switch/OpeNXCrash/. No extra disc files are required for
the viewer-mode batch. Launch with full application memory at stock clocks.
The console reports the log path, then stdout/stderr are redirected to
sim.log and sim-error.log. The batch runs up to eight independent 600-step
viewer cases with the existing engine and writes world hashes, rollback
checks, timing statistics and individual result codes. It exits automatically.
Hold + between cases to stop. Collect both logs even if a case fails.
The previously tested OpeNXCrash.nro remains available for asset diagnostics.

The CMake build uses the original pinned gfxp and gsexp dependencies,
phantomcrash_world, and pc_sim. The Horizon pack library reads only the
desktop-cooked packs, verifies plan hashes, and skips source freshness/
recooking. The desktop freshness workflow remains in place. Whole-world
timing copies use the heap to avoid excessive stack consumption. The
existing simulation hash size guards remain enabled. Stage viewer cases
use the existing program without changes to game rules or assets.

Build with:
    cmake -S . -B build-nx-sim -DCMAKE_TOOLCHAIN_FILE=nx/toolchain.cmake -DPHANTOMCRASH_NX_SIM=ON -DCMAKE_BUILD_TYPE=Release
    cmake --build build-nx-sim --parallel 4

The NRO is build-nx-sim/OpeNXCrash-sim.nro. No renderer or audio integration
has been completed. Hardware timing, correctness and repeatability must
be verified from the batch logs before drawing performance conclusions.

## M3 platform graphics reference (0.3.0)

M2 hardware batch: 8/8 cases passed, 4,800 forward steps and 40 rollback
checks with no differences; the user reported empty sim-error.log. World size
335,920 bytes. Mean step times in the reported cases were around 0.94–1.53 ms.
These are simulation-only results, not full-game frametimes.

The M3 platform reference is independent of the upstream Vulkan renderer.
Horizon homebrew does not have the desktop Vulkan/SDL3 setup assumed upstream.
Mesa/EGL via devkitPro's Switch portlibs is a supported GPU reference backend;
this does not select it as the final renderer. The new NRO uses only original
procedural geometry and texture data and has no content dependencies.

Build: install switch-mesa, switch-glad and switch-libdrm_nouveau, then
`make -C nx graphics -j2`. The existing Switch NRO workflow packages the
graphics NRO in addition to the two existing tools. The new NRO is
nx/build/OpeNXCrash-graphics.nro.

Run with stock clocks and full application memory. It presents up to 360 frames
of rotating checkerboard quads at a fixed 1280x720 offscreen render size,
blitted to the actual EGL surface. It exercises indexed instancing, depth
testing, shader compilation and linking, texture upload/mipmaps, renderbuffer
allocation, framebuffer completeness, presentation and resource cleanup.
Press + to stop early. The application exits automatically. No clock changes.
Collect sdmc:/switch/OpeNXCrash/graphics.log and note whether the quads were
visible and rotating. Logs are flushed line-by-line so a failed initialization
or incomplete run should leave a useful trace.

CPU submit, swap and elapsed GPU query statistics are separate. The swap
interval is requested based on the reported EGL config range; a requested
interval is not evidence of 30 FPS. Timer queries are opportunistic and their
sample count can be smaller than the frame count. This is a platform reference,
not a game rendering benchmark. Existing Vulkan sources and simulation are
unchanged. Full renderer integration and actual gameplay remain unverified.

## M3.1 surface-extent recovery (0.3.1)

The 0.3.0 hardware log shows EGL 1.4 and NV120/Nouveau OpenGL 4.3,
successful shader compile/link, a complete 720p RGBA8/D24 framebuffer (0x8cd5),
and 64-bit elapsed query counters. It exits before first swap in the
surface-dimension check, with EGL_SUCCESS (0x3000) and complete teardown.
That check conflated successful zero-size queries with EGL failures. Exact
old query values were not logged, so lazy backbuffer allocation remains a
hypothesis, not a confirmed root cause. The submitted asset and simulator
logs still report no failures.

Request 1280x720 native window dimensions before EGL surface creation.
Record individual EGL dimension results and use libnx window size if EGL
returns an unusable extent; use the explicitly requested size only as a last
fallback. Do not abort solely due to a zero extent. Prime the default
framebuffer with a clear and swap before creating rendering resources.
Present a direct geometry frame, then an offscreen FBO/blit frame, then
enable GPU timing queries after those paths. Query extents again after the
first swap and periodically rather than every draw. If the offscreen blit
reports a GL error, preserve the direct render path but report offscreen
fallback as a failed overall graphics run. Direct mode has no depth test.
No game assets are included; this remains a platform reference.

Replace OpeNXCrash-graphics.nro and run it at stock clocks with full
application memory. Collect graphics.log after it exits; note the first
clear and visible geometry. Success is 360/360 geometry frames, one direct
and 359 offscreen, positive timer samples, and clean shutdown. An
interruption via + or applet exit is recorded separately. If any stage
fails, the last checkpoint identifies the first-swap, direct draw,
offscreen draw/blit, or timed submission path. Do not confuse a successful
CI with a validated GPU runtime.

## M3.1 hardware sign-off (2026-12-17)

The tester visually confirmed correct rendering. The 0.3.1 log reports
360/360 geometry frames (1 direct and 359 offscreen), 358 timer samples,
no fallback, and clean resource shutdown. Native 720p configuration
succeeded. EGL reported width=0 and height=0 with EGL_SUCCESS both before
and after first swap and on every refresh; libnx reported 1280x720.
Therefore the native extent fallback is required on this Mesa version
(not merely during initial acquisition).

The measured average submission-plus-present wall time was 32.962 ms
(max 33.581 ms), approximately 30.34 frames/sec; wall time within submission
averaged 32.713 ms and swap averaged 0.250 ms. GPU elapsed averaged 0.880 ms
(max 20.059 ms), with framebuffer setup 7.164 ms. Submission wall time
includes driver and pacing waits; it is not CPU active time. No conclusion
about full-scene performance follows from this synthetic workload.
The submitted M2 and asset logs again report 8/8 cases, 40 rollback checks
without mismatch, and all 408 packs valid.

## M3.2 reusable presentation host (0.3.2)

The validated EGL initialization, native extent workaround, default-buffer
prime, present and teardown move into nx/egl_host.hpp and nx/egl_host.cpp.
The procedural sample now consumes this host as a client. It retains the
same draw sequence, 720p resolution, and default requested swap interval 2.
The host is single-owner, on the owning thread; release GL client objects
before stop_context on both success and partial failure.

Measure both elapsed frame submission and kernel-reported scheduled time
for the main thread via InfoType_ThreadTickCount (legacy query fallback).
Unsupported queries produce zero samples, not fabricated timings. This
counts scheduled time including driver calls on the main thread, not
other driver worker threads or total system CPU usage. GPU elapsed time
remains measured separately. No changes to gameplay, game assets or the
existing Vulkan renderer. No clock changes.

Next platform work should focus on reusable resource upload, render target
and scene interfaces. Do not treat the reference pipeline as a complete
renderer or benchmark of the original game.

## M3.2 hardware sign-off (2026-12-17)

0.3.2 completed all 360 frames; offscreen=359/direct=1; 358 GPU timing
samples, no fallback, clean shutdown. Scheduled thread ticks available
with InfoType_ThreadTickCount (0x19). Mean submission wall 32.729 ms;
mean scheduled submission 0.072 ms; main-thread scheduled time across
submit/present 0.094 ms; frame wall 32.971 ms; GPU elapsed 0.878 ms
(max 20.044 ms). This verifies the main thread was largely waiting in this
synthetic sample. It does not measure all driver worker threads. The
submitted simulator and pack logs again passed.

## M3.3 generic GPU resource and draw layer (0.3.3)

nx/gl_resources.hpp/.cpp provides generic vertex/index upload with index
bounds validation and a bounded per-upload allocation budget, 16/32-bit
indices, per-instance matrix streams with orphaned GPU buffers, explicit
RGBA8/BC1/BC2/BC3 mip chains with exact payload-size checks, shader program
creation, RGBA8/D24 render targets, blit and resource destruction. Compressed
upload requires an advertised extension. The sample uses a procedural RGBA8
replacement if a compressed format is unavailable/rejected; the resource
API does not pretend to decode arbitrary compressed data.

The graphics reference now draws original lit 3D cubes using four material
batches and alternating index widths. Three sequential phases cover 48,
192 and 768 instances (576, 2304 and 9216 triangles per frame); each phase
runs 120 frames, with explicit 64x64 texture mips down to 1x1 including
compressed block tails. Preserves 720p and requests swap interval 2.
Phase-tagged asynchronous GPU queries and scheduled main-thread statistics
are printed separately. CPU includes generation of the instance matrices.
No game assets or original levels are reproduced or shipped.

Launch only OpeNXCrash-graphics.nro, full application memory, stock clocks.
Expect four colors of rotating 3D cubes; the grid becomes denser every 120
frames. The first frame is direct, the rest offscreen. Collect graphics.log.
Successful path reports 360 presented frames, all phases, 359 offscreen
frames, clean shutdown and positive GPU samples. Three compressed material
uploads are expected only if their formats are supported by the driver;
otherwise log the selected fallback. This is the resource-path validation,
not a full-game benchmark. Existing Vulkan and simulation code is unchanged.

## M3.3 hardware sign-off (2026-12-17)

- User confirmed correct visualization; all 360 frames presented (359 via the offscreen target).
- RGBA8 and all three block-compressed material uploads succeeded, including the seven-mip chains.
- 48/192/768 instance phases: GPU draw + blit mean 0.724/0.925/1.589 ms; worst 20.224 ms.
  Frame wall means 32.535/33.210/33.212 ms. Main-thread scheduled means 0.181/0.200/0.307 ms.
  This is a synthetic draw reference, not a gameplay performance measurement.
- Pack scan: 407/407 secondary packs, no failures, 593,117,216 bytes read in 18,106 ms.
- Existing simulator: 8/8 cases passed.

## M4.0: native application host (hardware validated)

The desktop entry point depends on SDL3, Gubsy and a Vulkan renderer. Upstream SDL3's
pinned desktop revision does not contain a public libnx backend; devkitPro's portlibs
currently ship SDL2, not SDL3. The public nx-mod/sdl3-nx fork carries a Switch backend
on the same SDL 3.4.18 version, pinned at 07ea26a3ca7b60bac414823f0f45e8738c61c217.
Use it only on the new host target; leave existing desktop and simulator builds unchanged.

OpeNXCrash-host.nro starts SDL video and gamepads, creates a native SDL window and
presentable context, opens the existing PackLibrary (pre-cooked only), initializes
the existing audio subsystem and service thread, pumps application events and checks
for real device callback activity. No media is requested. The color is a simple
host-status indicator: amber during startup, green once the pack and audio callback
are ready, red on an incomplete startup. Press Plus to exit, or wait 30 seconds.
The results and phase markers are in sdmc:/switch/OpeNXCrash/host.log.

Build target: PHANTOMCRASH_NX_HOST=ON with devkitPro's Switch.cmake; CI packages
the fourth NRO alongside the three previously verified NROs. The host is not
the full application, and makes no changes to gameplay or existing assets. No clock changes.

Next critical path: integrate and pin a reproducible native Vulkan/NVK build
(including VK_NN_vi_surface and statically linked driver), compile the existing
renderer against its API, and then resolve the remaining Gubsy SDL3 add-on
dependencies and desktop-only services. The SDL fork already offers an opt-in
static Vulkan path; its current library name and dependencies must be reconciled
with the selected NVK build. Keep the verified EGL reference separately available.


### M4.0 hardware sign-off (2026-12-17)

Hardware log: native SDL 3.4.18 video and gamepad init, GL context and
presentation, 408 indexed packs, 390 frames, 397 axis events, 38 button
events and 608 audio callbacks; clean shutdown. Audio device opened as
48 kHz stereo, 1024-frame device buffer. No sound was requested; the
optional volume/music/reverb files were missing, and audio thread priority
was ordinary. Hardware output device is proved, not media playback.

## M4.1: existing renderer with static native Vulkan (hardware validated)

Separate OpeNXCrash-nvk.nro target; the GL host remains unchanged.
PHANTOMCRASH_NX_NVK selects the native Vulkan SDL3 backend and the existing
Vulkan renderer (no desktop loader). The SDL patch guards EGL-only code
so that the older Mesa GL and native NVK driver archives are not linked
in the same process. Existing shader source is built for Vulkan 1.1 and
packaged into the NRO ROMFS. PNG capture is disabled for this host only
until SDL3_image is available. Native startup logs each Vulkan phase.

Driver provenance: Armacham-NX public generic SDK build recipe at commit
260298b9a6f575bf025cd2908f596d4aa8717b72, Mesa base
d4a00ea0ab3f59afb967cc5d779e4263d237bd77, eight pinned patches and
devkitPro base image digest pinned by the recipe. The public workflow
first attempts reusing the verified driver archives, falling back to
the source build if cross-repository artifact access is unavailable.
SHA256 checks precede linking. No game content from Armacham is used.

The host calls the existing renderer's initialization and frame submission
with an empty draw list and a status clear color, not game-specific content.
The result is an application-platform integration step, not the full game
frontend. Device, pack, audio and input paths must pass together before
further boot work. Collect sdmc:/switch/OpeNXCrash/nvk-host.log.

### M4.1 hardware sign-off (2026-12-17)

NVK Vulkan 1.4.354 (Mesa 26.2.3, git-d4a00ea0ab), Tegra X1 GM20B,
1280x720 FIFO, three swapchain images and one frame in flight. First present
succeeded; 766 frames, 220 axis and 23 button events, 599 audio pulls, 408 indexed
packs, clean shutdown. This validates the native Vulkan platform lifecycle,
not gameplay throughput.

## M4.2: static application runtime stack

PHANTOMCRASH_NX_RUNTIME=ON adds pinned SDL3_image (PNG), SDL3_ttf
(vendored FreeType, no complex shaping/emoji), SDL3_mixer (built-in WAV/Vorbis
and related decoders) and the existing Gubsy runtime to the established NVK
host. Gubsy receives a dedicated runtime-probe/data directory, separate from
user data, and is not asked to create another window or audio device.
The existing renderer's PNG readback path is enabled; one captured frame is
decoded again and its dimensions checked. A failed runtime or PNG stage
makes the overall host result incomplete. Optional codecs remain off.

The new public workflow artifact is OpeNXCrash-runtime.nro. Use the same
SD layout and full application memory, stock clocks, then press Plus to
exit normally. Return runtime-host.log and, if present, runtime-capture.png.
The previous M4.1 artifact remains a known-good fallback. No original assets
are added by this milestone; it validates platform dependencies, not the
complete application.

The first runtime build exposed missing POSIX ifaddrs.h in the Horizon
toolchain. On this offline host, HTTP mod downloads and room-server
requests explicitly return unavailable, and local adapter discovery
returns no interfaces. The desktop HTTP paths remain unchanged; no
networking behavior is claimed to work on the Switch.

### M4.2 hardware sign-off (2026-12-17)

The runtime host initializes native Vulkan, SDL_ttf, SDL_mixer (7 decoders),
Gubsy and the isolated runtime data folder, and writes a 1280x720 capture
which SDL_image decodes successfully. 661 frames, 1353 axis events, 26
button events, 528 audio pulls, 408 packs indexed, clean shutdown. The
provided WebP copy of the captured frame is uniform green, as intended
by the probe. Optional audio volume/music files are absent; no actual
media playback was tested.

## M5.0 existing application cross-build

PHANTOMCRASH_NX_APP=ON reuses the validated static native SDL3/NVK/Gubsy
stack in the existing application target. The native entry mounts shader
ROMFS, sets SDL main readiness, and redirects stdout/stderr to
sdmc:/switch/OpeNXCrash/application.log and application-error.log.
Runtime settings and saves use a separate appdata/ folder. Large startup
and loop state allocations move to the heap on Horizon. The main window
uses the native Vulkan flag and the boot configuration is 1280x720,
FIFO and a 30 FPS cap. Clock settings are untouched.

The native target uses pre-cooked packs only, excludes the desktop
extractor/cooker and desktop crash-report transport, and leaves
application behavior and content sources unchanged. No asset data is
embedded in the NRO except the existing compiled renderer shaders.
The user must supply their own data/, cooked/ and optional assets/
under sdmc:/switch/OpeNXCrash/; the earlier green probes only validated
the pack index, not the loose files required by the existing application.
If the application reports missing files, do not regenerate or alter
them on-device. The previous proven runtime NRO remains a fallback.

CI creates OpeNXCrash-application.nro when compilation, linking and the
NRO header check succeed. This does not establish a hardware boot until
the application startup log confirms it.

## M5.1 native input correction

User hardware signoff for M5.0: title, new-game flow and name-entry state
were reached on Switch. The supplied logs report 408 packs, 89 music
tracks, 1280x720 and a 30 FPS menu sample. Gameplay performance remains
unverified.

The pinned SDL Switch driver's default mapping swaps A/B and X/Y to
match positions. Apply the native letter-button patch before compiling
SDL, so handheld, paired Joy-Con and Pro Controller inputs map A/B/X/Y
to their respective Xbox action codes. A lone right Joy-Con follows
its printed letters too; a lone left Joy-Con has no face letters and
keeps its previous effective mapping. No gameplay bindings, D-pad,
analogue axes, or clocks are changed. Desktop SDL is unaffected.

Switch name entry no longer invokes SDL_StartTextInput or accepts
desktop typed text events. The existing controller cursor and input
handling remain active; the desktop text session is unchanged.
The optional PC report panel remains unavailable on Switch.

Hardware check: launch the application NRO, enter new game, navigate
the existing name grid without an OS keyboard appearing, verify each
face button by letter, complete name entry, and advance to the next
screen. Preserve the application logs for any further blockers.

## M5.2 console controls, menus and 16:9 presentation

M5.1 hardware logs confirm name entry, the town map, hangar, dealer and
a live six-entrant battle. The measured battle samples range from 24–29
FPS (GPU median roughly 10–11 ms); isolated long CPU frame spikes still
need investigation after functional validation.

Native SDL now uses the active Npad ID (including handheld), reports
both axes from the active libnx pad and refreshes held axes after
controller changes. The SDL-native axis order is LX, LY, RX, RY.
On Horizon the application samples this order directly, rather than
depending on stored PC stick bindings or PC calibration. The platform
uses a 15% inner dead zone with full-range rescaling and selects the
strongest stick across the assigned pads. SDL's button-letter patch
and controller trigger/button bindings remain unchanged. A periodic
battle log records raw and post-dead-zone stick peaks for both sticks
so a hardware test can isolate remaining problems.

The existing 640x480 2D coordinates are mapped independently in X and Y
to the 1280x720 target (2.0x and 1.5x at 720p). Sprite viewports,
scissors, projection of 3D effects and pointer coordinates use the
same transform. Original title-safe clipping is retained, and the 3D
camera still renders in wide aspect. This is intentional horizontal
stretching, not a menu redesign or artwork replacement.

Horizon options use the existing six non-PC rows and their stored
positions; no PC CONFIG entry. The desktop-only pause items are
disabled, leaving the existing base pause controls. Hidden PC options
no longer load on Switch, while game saves and in-game options remain.
Desktop settings and presentation are unchanged. Resolution, FIFO
vsync, the 30 FPS cap and stock clocks remain unchanged.

Hardware: move the left stick in four directions and diagonals in a
live fight, verify the right stick and all buttons, visit options and
pause screens, and check the new 16:9 UI. Send application-error.log
even if it works, for the native stick peak counters.

## M5.3 rumble-off and hitch isolation

M5.2 hardware feedback: the user reports good gameplay and successful
widescreen stretching. The native stick diagnostics show both axes
reaching full signed positive range (32767 raw and routed). No input
or renderer changes are needed for this follow-up.

Disable all platform rumble in the Horizon application, including
trigger rumble, for now. Do not submit SDL rumble calls or advance the
presentation rumble tables on this target. The original saved vibration
preference stays untouched; it has no effect while this temporary gate
is active. Desktop behavior, in-game configuration and the deterministic
simulation are unchanged.

M5.2 busy CPU medians in live battle were about 14–17 ms, GPU medians
about 9–10 ms, and occasional CPU tails about 380–420 ms. This is not
evidence for a sustained GPU bottleneck. Replacement fighter visuals are
synchronously read/uploaded inside battle_run_step while the original
game loaded them asynchronously. The slow samples coincide with elevated
whole-step averages, so replacement streaming is a strong lead, not a
proven cause. Log every replacement load duration and the breakdown of
the worst busy frame in each existing ten-second perf window; also count
busy frames over 50/100 ms. No clock, frame pacing, rendering or resource
lifetime changes in this comparison build.

Hardware check: vibration must be absent even when hit with the saved
option enabled; repeat a comparable fight and send both app logs, paying
attention to replacement arrival and frame-time spikes.

## M5.4 cooked UI startup recovery

M5.3 hardware log from 2026-12-18 ends at
`start: can't open sdmc:/switch/OpeNXCrash/data/ui/images.sexp`.
Renderer, audio, input and the 408-pack index initialized; the
application returned status 1 and completed Horizon shutdown. This is
a missing/unreadable loose metadata file, not a proven rumble or
renderer regression. M5.2 had previously reached live gameplay.

On Horizon, pass the already validated core pack into the existing
sprite-registry reader. Load the packed portraits layout when indexed,
and prefer the packed font map with loose fallback for older packs.
The original loose metadata reader remains available on desktop.
The registry's manifest still requires the user's loose manifest.sexp;
other remaining loose dependencies are not removed in this build.
No user files are generated, replaced, or repaired automatically.
Keep M5.3's disabled vibration and diagnostics. Hardware check: valid
cooked packs with the loose images.sexp absent should reach the title.
If any other loose file is unreadable, restore it from the same
original extraction matching the cooked packs.

## M5.5 Switch button prompts and movie playback

M5.4 hardware test reached title, name entry, a complete live battle,
results, day advance and garage (2026-12-18). Native stick movement and
the console pause menu are confirmed. Keep the existing stretched UI,
letter mapping, disabled rumble and 30 fps target.

On Horizon the conversation skip hint is now "- Skip" (the minus
button is already mapped to Back); the title-return caption is blinking
"PRESS +" using the existing UI font rather than the baked caption.
Desktop labels and the input actions themselves are unchanged.

The new logs show entry into the attract and opening movie states, with
10.47 s and 6.20 s menu-thread hitches around the opening sequences. No
movie-open error is logged. A code inspection found that the shared movie
audio stream can expose the old clip's `heard` count before the audio
mixer acknowledges its new generation. This can send the next decoder
far ahead on its first service call. Check the generation before reading
the clock; on Horizon also bound catch-up to four decoded pictures per
update. Clear stale CPU picture data on a new clip, reject an empty first
frame, and retry failed picture-texture uploads instead of marking them
successful. Logs identify the source path, picture dimensions/rate,
audio path and start result, decoded progress, upload errors and whether
the clip was finished when closed. This addresses a plausible source of
the FMV problem, not a hardware-verified root cause.

The decoder continues to read the user's existing `data/movies/*.sfd`
and corresponding extracted WAVs, indexed by `data/audio/movies.sexp`.
No data conversion, copied game content or new required data files.
On hardware, allow the title intro to play for at least 15 seconds
without input, then repeat New Game and let its opening play. Check
the two captions and return both application logs. The M5.4 logs also
show replacement fighter loads about 116–384 ms and CPU hitches near
400 ms during battle; this is a separate storage/streaming optimization
target, not changed here.

## M5.6 internal identity and 60 FPS experiment

The Horizon application reports PhantomCrash-NX in its NACP title, SDL app
metadata/window, Vulkan application name and startup/build label. The native
project retains credit to OpenPCrash. Desktop metadata is unchanged. No GitHub
repository rename or data/save migration is implied: the application NRO filename
and existing sdmc:/switch/OpeNXCrash/ paths remain compatible.

Raise the presentation cap from 30 to 60 FPS with 1280x720, FIFO/vsync, full
render scale, the existing renderer, one frame in flight and stock clocks. The
world already steps at 60 Hz; no gameplay rates or simulation/hash changes.
This is a measurement build, not a claim of stable 60 FPS. A 16.67 ms frame
budget is tighter than the previous 33.33 ms; use the existing perf/hitch
logs to separate renderer, simulation and asset-loading costs. Test M5.5 at
30 FPS first to isolate the movie fix, then compare the same gameplay at 60.

## M5.7 battle loading feedback and pack reuse

M5.6 hardware report (2026-12-18): successful boot, training, tournament,
result demo and return to the garage. 720p60 stays the presentation target.
Four 10 s training windows averaged 59.93 FPS (median and p99 16.67 ms);
seven tournament windows averaged 50.50 FPS (individual windows 43–58 FPS,
median 16.67–18.89 ms, p99 19.11–58.21 ms). Tournament CPU median
9.95–11.75 ms, GPU median 8.53–9.68 ms, mean frame-fence wait
4.36–8.38 ms. Single-frame-in-flight synchronization limits overlap;
GPU tails and CPU-side work both matter. Three replacement asset loads
cost 734, 211 and 195 ms. Training, tournament and result demo loads
cost approximately 6.03, 12.99 and 4.90 s respectively.

Restore the existing blinking PRESS START sprite; keep - Skip, letter
mapping, stretched menus, disabled rumble, movie clock guard and 60 FPS.
The stock loading animation is not implemented in this source tree.
Instead, present a separate renderer-only loading screen (existing resident
font if available and a new simple segmented activity indicator) when
the main thread begins a battle, result demo, VS or replay load. Refresh
it at completed model/texture upload and load phase checkpoints, at most
once per 150 ms. It remains visibly drawn during indivisible synchronous
operations; it does not animate continuously during those operations.
No new art or external data files; no original robot animation is asserted.
Do not run world steps, resolve new UI assets or use a GPU worker on these
presents. Capture runs bypass the intermediate presents. Log the number
of presents and their duration; loading time includes this work.

Horizon reads complete validated cooked packs into memory rather than
mapping them. Keep a 32 MiB LRU of *closed* stage, battle and fighter
part/paint packs to avoid repeated SD reads as fighters change and stages
load. The budget bounds idle buffer capacity, not live packs or total
process memory; oversized packs are not retained. Live pack ownership,
validation and desktop behavior are unchanged. If a pack allocation
fails, discard the idle cache and retry once. Report cumulative cache
hits, misses, evictions, read bytes avoided and idle MiB at battle starts
and replacement loads. Verify the benefit on hardware: cache reuse may
not remove model decode, GPU upload or compulsory first-read stalls.

Test from the existing data/saves with OpeNXCrash-application.nro:
check the title caption, training and tournament loads, replacement
fighters, results/garage transition, and play the opening movie without
skipping. Send both application logs and flag any screen that is still
black, along with where in the game it happened. Compare warm vs cold
load times and tournament windows at stock clocks; the intermediate
loading frames are not steady gameplay performance samples.

## M5.8 resident loading-atlas playback

The user's extracted texture images confirm that common_2d asset 1685's
first sheet contains eight animation cells. The registry indexes them as
3685–3692 (168x168 each, slot 519). The boot texture list already binds
the sheet and the previously verified cab_common_2d_tex pack contains
both textures. The loading presentation can use the existing resident
sheet directly through the registry's texel rectangles; do not copy
or embed art, upload additional textures, or require a repack.

Check the sheet binding, renderer slot, registry ids and rectangle
bounds before playback. If unavailable, retain M5.7's segmented
loading feedback. Show one frame per successful intermediate present,
cycling in sequence; keep the existing 150 ms checkpoint throttle.
Use the port's own centred loading layout and existing label/indicator;
the retail screen's complete layout and timing have not been verified.
This is still cooperative main-thread presentation, so pauses during
indivisible loads remain possible. Log atlas/fallback and a bit mask
of successfully presented animation frames (0xff means all eight).
No data, path, save, simulation, clock, pack cache or frame limit changes.

M5.7 hardware confirms 12 intermediate presentations in 5.28 s and
14 idle-cache hits avoiding 36.90 MiB of reads, with 23.95 MiB idle.
The provided logs end on entering the tournament, before a full
combat timing window; heavy-action stutters still need a gameplay
capture. Keep those optimizations separate from the loading UI change.


## M5.9 distribution rename and combat streaming

M5.8 hardware playthrough validates saves and their dates, soundtrack
selection, mech purchase/naming, battle completion, and all eight loading
animation frames. The cumulative main pack cache avoided 193.31 MiB of
reads. Recent fight windows ran near 40–52 FPS with roughly 11–14 ms CPU
and 9–12 ms GPU medians. Some replacement loads blocked the main thread
for 690–871 ms; other presentation steps took about 400–500 ms despite
fast world simulation.

Install the public application artifact PhantomCrash-NX, containing
PhantomCrash-NX.nro. Close the application and back up the whole old
SD directory, then rename it to /switch/PhantomCrash-NX. Replace the old
NRO with the new one. Keep all subdirectories (cooked, data, appdata,
optional assets), including existing saves and music. No asset conversion
or automatic save migration. Diagnostic NROs have PhantomCrash-NX-probe,
-sim, -graphics and -host names; they are not needed to play.

Horizon-only replacement asset opens and decoding move to a worker with
its own read-only pack library and a 16 MiB idle cache. Only the main
thread uploads GPU resources, installs the new look, and closes the job;
if the world reaches its existing spawn deadline the main thread waits
for readiness. Worker failure falls back to synchronous loading. The job
is joined before battle scenery or pack ownership is released. Additional
memory includes the worker core, open packs and decoded model buffers.
The gameplay step and spawn schedule are unchanged.

Cache the installed dialogue group's decoded commands at HUD setup rather
than reopening and parsing the entire group for each in-battle bark. This
addresses a suspected source of presentation-side hitches, not yet proven
on hardware. Cache only that group and retain the existing interpreter.

Compare both logs from a long tournament at stock clocks: look for
"perf replacement async" (elapsed, wait, upload), "bark script cache",
"perf step detail" (pre, world, replay, pose, hud, effects, audio,
replacement), and the existing perf windows. Check replacement visuals,
trip through results and garage, return to a subsequent battle, save and
reload, and verify the new SD folder. Worker deadline waits, synchronous
GPU uploads and other unrelated stalls can still occur; 60 FPS is not
guaranteed. Keep the former NRO and backup independently until the
hardware regression test passes.


## M5.10 results frame and immutable model reuse

M5.9 hardware feedback: substantially reduced stutter, with the results
frame not reaching the sides of the stretched screen. Both frame bars are
640 pixels wide in the installed registry (top 96 pixels high, bottom 104).
The Switch sprite frame already scales to 1280x720, but ordinary overlay
runs still clip to the old 576x448 title-safe rectangle. Mark only the two
results frame bars as full-window on Horizon, leaving their positions,
the results figures, text, menu, trophy, battle viewport and desktop
behavior unchanged. No extra anchors file or new assets are required.

M5.8 had 33 synchronous replacement loads, median 365.99 ms, worst
915.39 ms. M5.9 has 34 successful async replacements, median main wait
0.07 ms (max 0.22), median GPU upload 69.97 ms (max 97.02), and 983
dialogue scripts cached at startup of combat. The two waits measure
different phases; the remaining upload and release steps still cost time.

Reuse immutable GPU model sets in the scenery's existing lifetime,
keyed by validated pack path and model asset id. The main thread owns
these shared handles; separated paint/sticker textures and per-instance
poses are unchanged. Failed mesh uploads are not cached. Garage
stand uploads and desktop paths are unchanged; scenery owner teardown
frees the handles once. This is intended to reduce repeat GPU allocations
and uploads, not eliminate compulsory first-use costs. Log cumulative
"mech GPU cache" counts and the existing replacement timing.

Use the same PhantomCrash-NX.nro and SD structure from M5.9. Verify
the full-width results header/footer, text and grade alignment,
normal combat and replacement visuals (paint, sticker, weapons, shadows),
and repeat a second battle to verify lifetime cleanup. Compare both logs
for cache hits, upload time and residual frametime spikes at stock clocks.

## M5.11 native docked display mode

Select 1280x720 in handheld/tabletop operation and 1920x1080 in console
(docked) operation using libnx's current operation mode. Both the Vulkan
swapchain and the full-resolution scene, depth, final, post and output
targets use the native extent, not an upscaled 720p scene. Keep the
existing half/quarter-resolution effects passes proportional to the
target. The Switch render-scale policy remains 100%, the frame cap is
60 FPS, and clocks are unchanged.

SDL's resize event updates its logical window metadata, without touching
Vulkan's active NWindow buffer queue. The renderer checks for operation
mode changes, waits for idle, releases the old swapchain registration,
sets native dimensions, verifies the surface extent, and recreates the
size-dependent resources. Existing 640x480 layout stretching and
full-window results bars remain unchanged. Switch resize events do not
persist desktop window settings.

Hardware verification: launch from handheld, then from docked with the
TV output set to 1080p; verify the "Switch display mode" and "render:
swapchain" log lines report matching native and target extents. Check
the title, garage, loading animation, battle HUD and results in both
modes. Dock and undock during a menu and battle, then check the same
log lines and rendering after each transition. The 1080p target has
2.25x the pixels of 720p; compare the existing perf frame and GPU
timings at stock clocks. No guarantee of sustained 60 FPS in docked
mode until measured on hardware. Use the existing SD structure and
back up the prior NRO.

## M5.12 airship display and rigid pose

Hardware screenshot from M5.10 shows a sky craft (the advertising ship)
with a live picture that appears disconnected from its frame. There is
no cooked sky craft geometry in the development checkout, so this is a
targeted candidate fix rather than a hardware-confirmed mesh repair.

The live feedback copy deliberately pads the scene to the 32,16,576,448
title-safe rectangle for stationary stage screens. On Horizon only, the
airship's existing four screen vertices now sample that active rectangle
in normalized coordinates, rather than including the extra black border.
Its own modeled bezel and advert UV scrolling remain unchanged. Live
feedback is opaque, so scene alpha cannot expose the craft or sky behind
the picture. Keep the geometry, panel local transforms and hinge pivots
from the cooked model and existing animation; do not guess a mesh scale.

Interpolate the craft's yaw and translation as a rigid pose, not the
components of two rotation matrices; preserve the last valid orientation
at repeated route endpoints. This prevents scale collapse during turns.
At stage load log the actual hull, wing, frame and panel bounds in craft
space (day and night slots) as "sky craft geometry", to distinguish any
remaining physical seam from a texture-placement problem. No new game
assets, geometry diagnostics only at load, no changes to gameplay.

M5.11's native 720p handheld/1080p docked swapchain and render-target
policy, stock clock 60 FPS target, 16:9 UI and previous fixes are retained.
Verify both live and advert phases on the flying craft, including frames
and hinges when it turns; also cold boot docked at 1080p and handheld at
720p, and test live mode changes. Send both application logs and further
screenshots if a physical gap remains.

## M5.13 gate and stationary live screens

M5.12 hardware feedback confirms the airship correction works. The
static gate displays still show incorrect edges. Stage animation kind 5
used the original 0..640 by 0..520 texel mapping, including the 40
out-of-range rows and the feedback texture's intentional title-safe
padding. Horizon now takes the UV bounds of the first indexed panel
section and fits them to the same active feedback rectangle as the
airship (normalized 0.05..0.95 by 0.033333..0.966667). This preserves
the source UV orientation and vertices, clamps addressing and treats
single-section display meshes as opaque. No new texture or per-frame
copy, and no changes to desktop mapping or the scene feedback target.

Validate index and finite UV bounds and reject ambiguous shared
vertices; unsupported panels retain the previous mapping and log that
fallback. Print "stage live screen" once per loaded display with source
and fitted UV bounds. The M5.12 airship fix is untouched. The supplied
M5.12 logs identify Shinjuku day and 1280x720 handheld; docked 1080p
remains unverified from these logs. Test gates at close and far camera
distances, both handheld and docked; send screenshots and both logs
if any edge remains. Stock clocks, 60 FPS target, prior UI and saves
unchanged.
