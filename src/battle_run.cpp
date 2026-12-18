#include "battle_run.hpp"

#include "assets/fighter_tables.hpp"
#include "audio/audio.hpp"
#include "audio/sound_cues.hpp"
#include "battle/battle_data.hpp"
#include "battle/battle_ending.hpp"
#include "battle/battle_spawn.hpp"
#include "battle_world.hpp"
#include "cook/pack_library.hpp"
#include "input/devices.hpp"
#include "input/menu_input.hpp"
#include "perf_log.hpp"
#include "render/renderer.hpp"
#include "report/report_fight.hpp"
#include "report/reports.hpp"
#include "screens/flow/front_end.hpp"
#include "screens/pc/pc_settings.hpp"
#ifdef __SWITCH__
#include "screens/ui/screen_text.hpp"
#endif
#include "state.hpp"
#include "story/rumble.hpp"
#include "view/cockpit_view.hpp"
#include "view/combat_viewer.hpp"
#include "world/world.hpp"
#include "world/world_hash.hpp"

#include <algorithm>
#ifdef __SWITCH__
#include <chrono>
#include <exception>
#endif
#if defined(__GLIBC__)
#include <malloc.h>
#endif
#include <cstdio>
#include <cstdlib>

#ifdef __SWITCH__
namespace {

// eight frames in the user-provided common_2d atlas, already bound at UI startup.
// use the registry's rectangles rather than duplicating or embedding their pixels.
constexpr int loading_asset = 1685;
constexpr int loading_first = 3685;
constexpr int loading_frames = 8;

bool loading_animation_ready(const Ui& ui) {
    const auto set = ui.registry.texture_sets.find(loading_asset);
    if (set == ui.registry.texture_sets.end() || set->second.files.empty()) {
        return false;
    }
    const int slot = set->second.first_slot;
    const auto bound = ui.slots.files.find(slot);
    if (slot < 0 || slot >= static_cast<int>(ui.slot_textures.size()) ||
        bound == ui.slots.files.end() || bound->second != set->second.files[0] ||
        ui.registry.sprites.size() < loading_first + loading_frames) {
        return false;
    }
    const SlotTexture& texture = ui.slot_textures[slot];
    if (texture.texture == texture_none || texture.width <= 0 || texture.height <= 0) {
        return false;
    }
    for (int i = 0; i < loading_frames; ++i) {
        const RegistrySprite& sprite = ui.registry.sprites[loading_first + i];
        if (sprite.asset != loading_asset || sprite.slot != slot ||
            sprite.sheet[0] != texture.width || sprite.sheet[1] != texture.height ||
            sprite.rect[0] < 0 || sprite.rect[1] < 0 ||
            sprite.rect[2] > sprite.sheet[0] || sprite.rect[3] > sprite.sheet[1] ||
            sprite.rect[2] <= sprite.rect[0] || sprite.rect[3] <= sprite.rect[1]) {
            return false;
        }
    }
    return true;
}

// a temporary 2D presentation while the main thread loads a battle. No gameplay steps,
// extra asset lookups or background access to the renderer.
struct BattleLoading {
    Ui& ui;
    Renderer& renderer;
    std::uint64_t started = 0, last = 0;
    int presented = 0;
    unsigned frame_mask = 0;
    bool active = false;
    bool animation = false;

    BattleLoading(Ui& ui, Renderer& renderer, bool enabled) : ui(ui), renderer(renderer) {
        if (enabled && renderer.vk && !renderer.loading_checkpoint) {
            active = true;
            started = SDL_GetTicksNS();
            animation = loading_animation_ready(ui);
            renderer.loading_context = this;
            renderer.loading_checkpoint = [](void* context) {
                static_cast<BattleLoading*>(context)->update();
            };
            update();
        }
    }

    ~BattleLoading() {
        if (active) {
            renderer.loading_checkpoint = nullptr;
            renderer.loading_context = nullptr;
            std::printf("loading presentation: %d frames in %.1f ms animation=%s mask=0x%02x\n",
                        presented, static_cast<double>(SDL_GetTicksNS() - started) / 1e6,
                        animation ? "atlas" : "fallback", frame_mask);
        }
    }

    void update() {
        const std::uint64_t now = SDL_GetTicksNS();
        if (last && now - last < 150000000ULL) {
            return;
        }
        last = now;

        // use the resident animation and font; retain the segmented indicator as a fallback.
        Draw2D draw;
        draw.quads.swap(ui.draw.quads);
        const int view = ui.view;
        const bool panel = ui.panel;
        ui.view = -1;
        ui.panel = false;
        const int frame = presented % loading_frames;
        if (animation) {
            const int id = loading_first + frame;
            const RegistrySprite& sprite = ui.registry.sprites[id];
            const float w = sprite.rect[2] - sprite.rect[0];
            const float h = sprite.rect[3] - sprite.rect[1];
            // the port's loading feedback layout: centre the supplied picture above the label.
            submit_sprite(ui.draw, ui.registry, id, (640.0f - w) * 0.5f, 243.0f - h,
                          0x108, 0xffffffff, 1.0f);
        }
        const GlyphText label = utf8_to_glyphs(ui.data, "ＬＯＡＤＩＮＧ");
        text_draw(ui, label, (640 - text_width(ui, label)) / 2, 255, 7, 18, 18,
                  0xffe5edf3, 7);
        const int phase = static_cast<int>(((now - started) / 150000000ULL) % loading_frames);
        for (int i = 0; i < loading_frames; ++i) {
            Quad2D segment;
            segment.x = 240.0f + 20.0f * i;
            segment.y = 284.0f;
            segment.w = 16.0f;
            segment.h = 5.0f;
            segment.layer = 0x108;
            const int trail = (phase - i + loading_frames) % loading_frames;
            segment.color = trail == 0 ? 0xff7ce4d2 : trail == 1 ? 0xff459d97 : 0xff31434b;
            submit_quad(ui.draw, segment);
        }
        for (Quad2D& quad : ui.draw.quads) {
            quad.flags |= quad_full_window;
        }
        ui.view = view;
        ui.panel = panel;
        draw.quads.swap(ui.draw.quads);

        FrameSetup setup;
        // the supplied sheet is monochrome; black also avoids a visible atlas-cell background.
        if (!animation) {
            setup.clear[0] = 0.025f;
            setup.clear[1] = 0.035f;
            setup.clear[2] = 0.045f;
        }
        renderer_set_sprites(renderer, draw, ui.slot_textures);
        const int x = renderer.screen_shift[0], y = renderer.screen_shift[1];
        renderer.screen_shift[0] = renderer.screen_shift[1] = 0;
        const bool ok = renderer_draw_frame(renderer, setup, FrameDraws{}, "");
        renderer.screen_shift[0] = x;
        renderer.screen_shift[1] = y;
        if (ok) {
            if (animation) {
                frame_mask |= 1u << frame;
            }
            ++presented;
        } else {
            // stop attempting intermediate presentations on a renderer failure. The main
            // loop still owns the normal renderer-error handling path.
            renderer.loading_checkpoint = nullptr;
            std::fprintf(stderr, "loading presentation: draw failed\n");
        }
    }
};

// Only CPU and read-only SD operations here; the renderer and world remain on the main thread.
bool begin_replacement(BattleRun& run, const PackLibrary& source, int slot, int rig) {
    try {
        if (!run.replacement_worker) {
            run.replacement_worker = std::make_unique<ReplacementWorker>();
        }
        auto job = std::make_unique<ReplacementJob>();
        job->slot = slot;
        job->rig = rig;
        job->started = perf_now();
        auto* pending = job.get();
        auto* worker = run.replacement_worker.get();
        const auto* scenery = run.scenery.get();
        job->read = std::async(std::launch::async,
            [pending, worker, scenery, data = source.data_dir, cooked = source.cooked_dir] {
                if (!worker->initialized) {
                    if (!packs_start(worker->packs, data, cooked, pending->error)) {
                        return false;
                    }
                    worker->initialized = true;
                }
                if (!mech_load_open(pending->mech, pending->load, scenery->fighters,
                                    pending->rig, scenery->manifest, worker->packs, pending->error)) {
                    return false;
                }
                if (!mech_load_read(pending->mech, pending->load)) {
                    pending->error = pending->load.error;
                    return false;
                }
                return true;
            });
        run.replacement_job = std::move(job);
        return true;
    } catch (const std::exception& e) {
        std::fprintf(stderr, "replacement worker: %s\n", e.what());
        return false;
    }
}

struct BattleStepProfile {
    std::uint64_t started = perf_now(), last = started;
    double ms[8] = {};
    void mark(int i) {
        const std::uint64_t now = perf_now();
        ms[i] = static_cast<double>(now - last) * 1e-6;
        last = now;
    }
    void finish(unsigned long long step) const {
        const double total = static_cast<double>(last - started) * 1e-6;
        if (total >= 40.0) {
            std::fprintf(stderr, "perf step detail: tick=%llu total=%.2f pre=%.2f world=%.2f "
                         "replay=%.2f pose=%.2f hud=%.2f effects=%.2f audio=%.2f replacement=%.2f ms\n",
                         step, total, ms[0], ms[1], ms[2], ms[3], ms[4], ms[5], ms[6], ms[7]);
        }
    }
};

} // namespace
#endif

bool battle_run_start(BattleRun& run, State& state, FrontEnd& fe, Ui& ui, Renderer& renderer,
                      PackLibrary& packs, Audio* audio, std::string& error) {
    report_busy(60); // a battle's load is no hang (src/report/reports.hpp)
    const PerfLoad timed("battle"); // the run log's load line
#ifdef __SWITCH__
    BattleLoading loading(ui, renderer, state.options.frames <= 0 && state.options.capture.empty());
#endif
    if (fe.vs_mode && fe.campaign.battle_wanted == 1) {
        return battle_vs_start(run, state, fe, ui, renderer, packs, audio, error);
    }
    if (fe.campaign.battle_wanted == 3) {
        run.ui = &ui;
        return battle_replay_start(run, state, fe, renderer, packs, audio, error);
    }
    World& world = state.world;
    const int selector = world.story.rumble_selected;
    const int context = rumble_slot_of_selector(selector);
    RumbleSlot& rumble = world.rumble[context];
    // the result screen's demo battle (result_screen_setup, demo_battle_enter):
    // what its roster draw borrows is put back when it stops; fought by AIs alone in phase 1
    run.demo = fe.campaign.battle_wanted == 2;
    if (run.demo) {
        run.demo_rumble = rumble;
        run.demo_lineup = world.story.lineup[context];
        run.demo_result = world.battle_state.result;
    }
    // the fight in the world (battle_world.cpp): the demo's draw and every build that may fight
    BattleWorldSetup setup;
    setup.menu_state = fe.state;
    setup.phase = fe.campaign.battle_phase;
    setup.demo = run.demo;
    setup.demo_tournament = fe.campaign.demo_tournament;
    setup.rental_build = fe.campaign.rental_build;
    const BattleWorldPlan plan =
        battle_world_plan(world, setup, fe.campaign.roster, fe.story_tables);

    // the stage and the human's fighter, the battle's data in fixed point; what reaches the GPU
    // from here to the HUD is the battle's, freed when it stops
    const std::uint64_t load_start = SDL_GetTicksNS();
    run.renderer = &renderer;
    run.packs = &packs;
    run.fe = &fe;
    run.ui = &ui;
    {
        // what the GPU and the process hold as the battle loads (flat across battles)
        const RendererMemory m = renderer_memory(renderer);
        long pages = 0, resident = 0;
        if (std::FILE* statm = std::fopen("/proc/self/statm", "r")) {
            if (std::fscanf(statm, "%ld %ld", &pages, &resident) != 2) {
                resident = 0;
            }
            std::fclose(statm);
        }
        // the heap in use apart from what the allocator keeps (glibc), so a leak shows from
        // fragmentation and the software Vulkan's memory, which resident counts too
        double heap = 0;
#if defined(__GLIBC__)
        heap = static_cast<double>(mallinfo2().uordblks) / 1048576.0;
#endif
        std::printf("battle memory: %d meshes %.1f MB, %d textures %.1f MB, %d handles, %zu packs "
                    "open, resident %.1f MB, heap in use %.1f MB\n",
                    m.meshes, static_cast<double>(m.mesh_bytes) / 1048576.0, m.textures,
                    static_cast<double>(m.texture_texels) / 1048576.0, m.slots, packs.open.size(),
                    static_cast<double>(resident) * 4096.0 / 1048576.0, heap);
    }
    renderer_set_owner(renderer, render_owner_battle);
    run.scenery = std::make_unique<Scenery>();
    Scenery& scenery = *run.scenery;
    if (!load_scenery(scenery, renderer, packs, selector, plan.player_rig, error,
                      {fighter_build_of(plan.extra[0])})) {
        return false;
    }
    renderer_loading_checkpoint(renderer);
    scenery.day = world.story.day;
    scenery.safe_rect = state.options.safe_rect || (fe.pc && fe.pc->settings.safe_area);
    const std::shared_ptr<BattleData> battle = battle_world_data(world, plan, packs, error);
    if (!battle) {
        return false;
    }
    renderer_loading_checkpoint(renderer);
    std::printf("battle: selector %d tournament %d, %d entrants, %zu builds loaded in %.1f ms\n",
                selector, world.story.lineup[context], rumble.entrants, plan.rigs.size(),
                static_cast<double>(SDL_GetTicksNS() - load_start) / 1e6);

    // the battle state, each fighter (its look loaded just before it spawns) and the stage
    run.mech_rig[0] = plan.player_rig;
    const auto look = [&](int slot, int rig, std::string& why) {
        if (!load_scenery_fighter(scenery, renderer, packs, slot, rig, why)) {
            return false;
        }
        run.mech_rig[slot] = rig;
        renderer_loading_checkpoint(renderer);
        return true;
    };
    // each seat's PC control settings, set up in the world before the spawns read them
    if (fe.pc && fe.pc->gubsy) {
        pc_controls_commit(world, *fe.pc->gubsy);
    }
    if (!battle_world_spawn(world, setup, fe.campaign.roster, scenery.stage_data, look, error)) {
        return false;
    }
    stage_view_step(scenery.stage_view, world.stage);
    // the effects (the pool cleared as the effects task's first update does) and the HUD
    run.effects = std::make_unique<Effects>();
    if (!effects_load(*run.effects, packs, scenery, renderer, error)) {
        return false;
    }
    renderer_loading_checkpoint(renderer);
    effects_reset(*run.effects, selector, 0);
    {
        const float* d = scenery.lighting.stages[selector].light_direction;
        run.effects->sun[0] = -d[0], run.effects->sun[1] = -d[1], run.effects->sun[2] = -d[2];
    }
    scenery.effects = run.effects.get();
    renderer_set_owner(renderer, 0); // the HUD's sheets are the front end's, kept
    run.hud = HudView{};
    if (!run.demo && !hud_init(run.hud, ui, world, error)) {
        return false;
    }
    renderer_loading_checkpoint(renderer);
    run.hud.viewer = std::max(seat_slot(world, 0), 0);
    // the Area Rankers' defeat lines' lengths, which their scene waits out (the world's)
    for (int area = 0; area < 3; ++area) {
        battle->ranker_line_ticks[area] =
            scene_text_ticks(ui, run.hud.barks.tables.ranker_scripts[area]);
    }
    battle->scene_text_scripts = scene_text_addresses(ui); // the lessons' lines that exist
    // the scene cameras (their rail clocks zeroed as camera_init does)
    if (!run.camera_tables.loaded &&
        !load_scene_camera_tables(run.camera_tables, packs.core, error)) {
        std::fprintf(stderr, "scene cameras: %s\n", error.c_str()); // the fighters' own only
        error.clear();
    }
    run.cameras = SceneCameraState{};
    run.cameras.selector = selector;
    state.view = View{};
    take_step_poses(state.view, world, world);
    scene_cameras_step(run.cameras, run.camera_tables, state.view, world);
    if (audio && run.demo) {
        // the demo's battle sounds muted (effect banks 1..3)
        for (int bank : {bank_battle, bank_battle_old, bank_battle_player}) {
            mute_sound_bank(*audio, bank, true);
        }
    } else if (audio) {
        const FighterPose& p = state.view.current.fighters[0];
        stage_audio_start(run.stage_audio, *audio, scenery.stage_data, selector,
                          p.present ? p.position : state.view.current.camera.position,
                          scenery.stage_view, world.stage);
    }
    // a live fight is recorded for its replay (replay_snapshot_take: a tournament's, battle phase
    // 0; only state 6 reaches the result screen that offers it) and for a bug report's
    // (src/report/report_fight.hpp), so free play, the test drive and the ending's are too
    run.replay.recording = false;
    report_fight_clear();
    if (!run.demo) {
        replay_record_start(run.replay, world);
        report_fight_begin(run.replay, plan);
    }
    run.active = true;
    return true;
}

namespace {

void replacement_sync(BattleRun& run, Renderer& renderer, PackLibrary& packs, int slot, int rig) {
    std::string error;
    renderer_set_owner(renderer, render_owner_battle);
#ifdef __SWITCH__
    const std::uint64_t started = perf_now();
#endif
    const bool loaded = load_scenery_fighter(*run.scenery, renderer, packs, slot, rig, error);
#ifdef __SWITCH__
    std::fprintf(stderr, "perf replacement: slot=%d rig=%d sync=%.2f ms %s\n", slot, rig,
                 static_cast<double>(perf_now() - started) * 1e-6, loaded ? "ok" : "failed");
    pack_cache_log(packs);
#endif
    renderer_set_owner(renderer, 0);
    if (loaded) {
        run.mech_rig[slot] = rig;
    } else {
        std::fprintf(stderr, "replacement: %s\n", error.c_str());
    }
}

} // namespace

void battle_run_step(BattleRun& run, State& state, Ui& ui, Renderer& renderer, PackLibrary& packs,
                     Audio* audio, const Inputs& inputs) {
    const PerfScope timed(PerfPart::step);
#ifdef __SWITCH__
    BattleStepProfile profile;
#endif
    World& world = state.world;
    Scenery& scenery = *run.scenery;
    if (run.vs) {
        battle_vs_debug_step(world);
    }
    viewer_debug_hurt(world); // PHANTOMCRASH_HURT (view/combat_viewer.hpp)
    // a replay steps the recorded input instead (replay_input_play)
    Inputs played;
    const bool replaying = run.replay.playing;
    if (replaying && !replay_next_inputs(run.replay, played)) {
        run.replay.done = true;
        return;
    }
    const Inputs& in = replaying ? played : inputs;
    const World before = world;
    if (!replaying) {
        report_fight_step(in); // a crash inside the step has its input too
    }
#ifdef __SWITCH__
    profile.mark(0);
#endif
    const std::uint64_t world_start = perf_now();
    step_world(world, in);
    perf_world_step(perf_now() - world_start);
#ifdef __SWITCH__
    profile.mark(1);
#endif
    world_hash_print(world, state.options.hash);
    if (replaying) {
        replay_play_step(run.replay, world);
    } else {
        replay_record_step(run.replay, in, world);
    }
#ifdef __SWITCH__
    profile.mark(2);
#endif
    take_step_poses(state.view, before, world);
    scene_cameras_step(run.cameras, run.camera_tables, state.view, world);
#ifdef __SWITCH__
    profile.mark(3);
#endif
    if (!run.demo && !replaying) {
        // the bark interpreter reads player 0's pad (seat 0's): accept and the skip chord
        const PadRecord& pad = in.pads[0];
        run.hud.barks.pads.accept = run.hud.barks.pads.accept || menu_accept_pressed(pad);
        run.hud.barks.pads.chord = text_skip_held(pad);
        hud_step(run.hud, ui, world);
    }
#ifdef __SWITCH__
    profile.mark(4);
#endif
    stage_animation_step(scenery.stage.animation);
    stage_view_step(scenery.stage_view, world.stage);
    run.effects->replay_view = run.cameras.replay_view;
    effects_step(*run.effects, before, world);
#ifdef __SWITCH__
    profile.mark(5);
#endif
    if (audio) {
        // where the stage's ambience hears from: VS's one point, else seat 0's fighter
        // (first_human_actor), or the camera when there is none
        const int heard = seat_slot(world, 0);
        const float* at = run.vs ? battle_vs_sound_point()
                          : heard >= 0 && state.view.current.fighters[heard].present
                              ? state.view.current.fighters[heard].position
                              : state.view.current.camera.position;
        set_sound_trace_step(*audio, static_cast<long long>(world.step));
        stage_audio_step(run.stage_audio, *audio, scenery.stage_data, world.stage,
                         scenery.stage_view, at);
        combat_sounds_step(run.combat_sounds, *audio, before, world);
        fighter_sounds_step(run.fighter_sounds, *audio, before, world, run.effects.get());
    }
#ifdef __SWITCH__
    profile.mark(6);
#endif
    // A replacement is chosen before its spawn. Read its assets during that window.
    const int slot = world.battle_state.loading_slot;
#ifdef __SWITCH__
    if (run.replacement_job) {
        ReplacementJob& job = *run.replacement_job;
        // If the spawn deadline has arrived, finish now rather than render the old rig.
        if (slot != job.slot || job.read.wait_for(std::chrono::seconds(0)) == std::future_status::ready) {
            const std::uint64_t wait_start = perf_now();
            bool ok = false;
            try {
                ok = job.read.get();
            } catch (const std::exception& e) {
                job.error = e.what();
            }
            const std::uint64_t wait_end = perf_now();
            const bool current = world.battle_state.slots[job.slot].rig == job.rig;
            if (ok && current) {
                renderer_set_owner(renderer, render_owner_battle);
                mech_load_upload(job.mech, job.load, renderer, scenery.textures);
                scenery.other_mechs[job.slot - 1] = std::move(job.mech);
                renderer_set_owner(renderer, 0);
                run.mech_rig[job.slot] = job.rig;
            }
            const std::uint64_t uploaded = perf_now();
            mech_load_close(job.load, run.replacement_worker->packs);
            std::fprintf(stderr, "perf replacement async: slot=%d rig=%d elapsed=%.2f wait=%.2f "
                         "upload=%.2f ms %s\n", job.slot, job.rig,
                         static_cast<double>(uploaded - job.started) * 1e-6,
                         static_cast<double>(wait_end - wait_start) * 1e-6,
                         static_cast<double>(uploaded - wait_end) * 1e-6,
                         !ok ? "failed" : current ? "ok" : "stale");
            std::printf("replacement worker ");
            pack_cache_log(run.replacement_worker->packs);
            if (!ok && current) {
                std::fprintf(stderr, "replacement worker: %s; falling back to synchronous load\n",
                             job.error.c_str());
                replacement_sync(run, renderer, packs, job.slot, job.rig);
            }
            run.replacement_job.reset();
        }
    }
#endif
    if (slot > 0 && slot < 6 && run.mech_rig[slot] != world.battle_state.slots[slot].rig) {
        const int rig = world.battle_state.slots[slot].rig;
#ifdef __SWITCH__
        if (!run.replacement_job && !begin_replacement(run, packs, slot, rig)) {
            replacement_sync(run, renderer, packs, slot, rig);
        }
#else
        replacement_sync(run, renderer, packs, slot, rig);
#endif
    }
#ifdef __SWITCH__
    profile.mark(7);
    profile.finish(static_cast<unsigned long long>(world.step));
#endif
    // PHANTOMCRASH_DEV_BATTLE_LOOP: the same fight again from its start, for the memory check
    static const char* loop = SDL_getenv("PHANTOMCRASH_DEV_BATTLE_LOOP");
    int loop_steps = 0, loop_count = 0;
    if (loop && std::sscanf(loop, "%d:%d", &loop_steps, &loop_count) == 2 && run.fe &&
        run.dev_loops_done < loop_count && world.battle_state.frame >= loop_steps) {
        const int done = run.dev_loops_done + 1;
        FrontEnd& fe = *run.fe;
        battle_run_stop(run, state, audio);
        std::string error;
        if (!battle_run_start(run, state, fe, ui, renderer, packs, audio, error)) {
            std::fprintf(stderr, "battle loop: %s\n", error.c_str());
        }
        run.dev_loops_done = done;
    }
}

bool battle_run_draw(BattleRun& run, State& state, Renderer& renderer, Audio* audio, float alpha,
                     const std::string& capture) {
    if (run.vs) {
        return battle_vs_draw(run, state, renderer, alpha, capture);
    }
    World& world = state.world;
    Scenery& scenery = *run.scenery;
    const float ticks = static_cast<float>(world.step) + alpha;
    CameraPose camera = interpolate_camera(state.view, alpha);
    fight_fov_apply(camera, run.cameras.main.source, renderer.options.fov); // FIELD OF VIEW
    // the hit shake on the cockpit view, seat 0's (src/view/cockpit_view.hpp), outside a scene
    // camera's own
    const int viewer = seat_slot(world, 0);
    const float shake = static_cast<float>(renderer.options.camera_shake) / 100.0f;
    if (run.cameras.main.source == 0 && !run.demo && !run.replay.playing) {
        cockpit_shake_apply(camera, world, viewer, shake);
    } else if (run.replay.playing && replay_cockpit_shown(run.cameras)) {
        replay_shake_apply(camera, world, viewer, shake);
    }
    if (run.replay.playing && run.cameras.main.source >= 1100) {
        dying_tilt_apply(camera, world, viewer, shake);
    }
    FighterPose fighters[fighter_slots];
    for (int slot = 0; slot < fighter_slots; ++slot) {
        fighters[slot] = interpolate_fighter(state.view, slot, alpha);
        if (world.battle_state.slots[slot].parked) {
            fighters[slot].present = false; // a parked task draws nothing
        }
        // actor_draw draws nothing in the ending's last shot: the camera is in its cockpit
        if (world.battle_state.slots[slot].scene.state == scene_ending_last) {
            fighters[slot].present = false;
        }
    }
    // a human's own body in its cockpit view, or a replay's view 0 (actor_draw)
    for (int slot = 0; slot < fighter_slots; ++slot) {
        const bool replay_cockpit = run.replay.playing && run.cameras.main.source >= 1100;
        fighters[slot].body_hidden =
            own_body_hidden(world, slot, replay_cockpit ? run.cameras.replay_view : -1);
    }
    if (audio) {
        stage_audio_listener(*audio, camera.position, camera.yaw, camera.pitch);
    }
    // the front end's own 3D over it (the result screen's trophy, render pass 13)
    scenery.late = run.ui && run.ui->scene_drawn ? &run.ui->scene : nullptr;
    // the cockpit instruments the HUD picked this frame (none in a demo or a replay)
    scenery.cockpit = run.demo || run.replay.playing ? nullptr : &run.hud.cockpit;
    return draw_scenery_fighters(scenery, renderer, camera, fighters, ticks, alpha, capture);
}

void battle_run_hud(BattleRun& run, State& state, Ui& ui, const Renderer& renderer, float alpha) {
    const PerfScope timed(PerfPart::hud);
    if (run.demo || run.replay.playing) {
        return; // no one's HUD over the result sheet, nor in a replay (battle phase 2)
    }
    if (run.vs) {
        battle_vs_hud(run, state, ui, renderer, alpha);
        return;
    }
    HudScreen screen{interpolate_camera(state.view, alpha), renderer.width, renderer.height,
                     run.scenery->safe_rect};
    fight_fov_apply(screen.camera, run.cameras.main.source, renderer.options.fov);
    screen.shake = static_cast<float>(renderer.options.camera_shake) / 100.0f;
    hud_draw(run.hud, ui, state.world, screen, alpha);
}

void battle_run_stop(BattleRun& run, State& state, Audio* audio) {
#ifdef __SWITCH__
    // Join before freeing the scenery/tables or the worker's private pack library.
    run.replacement_job.reset();
    run.replacement_worker.reset();
#endif
    if (audio) {
        stage_audio_stop(run.stage_audio, *audio);
        combat_sounds_stop(run.combat_sounds, *audio);
        fighter_sounds_stop(run.fighter_sounds, *audio);
    }
    if (run.vs) {
        battle_vs_stop(run, state, audio);
    }
    // camera_view_save (battle_destroy): a fight of the player's own, outside VS, keeps
    // slot 0's view for the next fight
    if (!run.replay.playing && !run.demo) {
        battle_camera_view_save(state.world);
    }
    // a replay puts the live world back (replay_end); a live fight's record is complete
    if (run.replay.playing) {
        replay_play_stop(run.replay, state.world);
    }
    run.replay.recording = false;
    run.rumble = PadRumble{}; // main halted the pads first (pad_rumble_stop)
    run.scenery.reset();
    run.effects.reset();
    run.active = false;
    // the GPU memory the battle uploaded (the stage, the machines, the effects) and the packs it
    // read them from: the stage's, the parts' and their paint
    if (run.renderer) {
        renderer_set_owner(*run.renderer, 0);
        renderer_free_owner(*run.renderer, render_owner_battle);
    }
    if (run.packs) {
        std::vector<std::string> names;
        for (const auto& [name, pack] : run.packs->open) {
            for (const char* prefix : {"stage", "leg", "arm_", "back_", "body", "paint", "cab_"}) {
                if (name.rfind(prefix, 0) == 0) {
                    names.push_back(name);
                    break;
                }
            }
        }
        for (const std::string& name : names) {
            pack_close(*run.packs, name);
        }
    }
    for (int& rig : run.mech_rig) {
        rig = -1;
    }
    // a demo battle's borrowings put back (demo_battle_destroy: the roster, the line-up, the
    // result its sheet shows), its sounds unmuted
    World& world = state.world;
    if (run.demo) {
        const int context = rumble_slot_of_selector(world.story.rumble_selected);
        world.rumble[context] = run.demo_rumble;
        world.story.lineup[context] = run.demo_lineup;
        world.battle_state.result = run.demo_result;
        world.battle_phase = 0;
        if (audio) {
            for (int bank : {bank_battle, bank_battle_old, bank_battle_player}) {
                mute_sound_bank(*audio, bank, false);
            }
        }
        run.demo = false;
    }
    // the world keeps the result and the rosters; its fight is over
    state.world.battle.reset();
    for (Fighter& f : state.world.fighters) {
        f = Fighter{};
    }
}
