#include "catch_amalgamated.hpp"

#include "assets/asset_pipeline.h"
#include "audio/audio_engine.h"
#include "core/platform/fs.h"
#include "core/platform/process.h"

#include <string>

TEST_CASE("audio synthesis produces measured stereo buffers and valid WAV", "[audio]") {
    neon::audio::AudioEngine engine(48000);
    neon::audio::SoundSource source;
    source.position = neon::math::Vec3(2.0f, 0.0f, 0.0f);
    source.amplitude = 0.5f;
    source.waveform = neon::audio::Waveform::Square;

    const auto spatial = engine.compute_spatial(source);
    REQUIRE(spatial.distance_attenuation == Catch::Approx(1.0f / 3.0f).margin(1e-4));
    REQUIRE(spatial.left_gain == Catch::Approx(0.0f).margin(1e-4));
    REQUIRE(spatial.right_gain == Catch::Approx(1.0f).margin(1e-4));

    const auto handle = engine.add_source(source);
    auto buffer = engine.render(480);
    REQUIRE(buffer.frames == 480);
    REQUIRE(buffer.samples.size() == 960);
    REQUIRE(buffer.peak > 0.0f);
    REQUIRE(buffer.rms > 0.0f);
    REQUIRE(buffer.clipped_samples == 0);
    REQUIRE(engine.telemetry().frames_rendered == 480);
    REQUIRE(engine.is_alive(handle));

    const std::string path = neon::fs::join(
        neon::fs::temp_dir(), "neon_audio_test_" + std::to_string(neon::process::pid()) + ".wav");
    neon::audio::write_wav_pcm16(path, buffer);
    const auto validation = neon::assets::validate_asset(path);
    REQUIRE(validation.valid);
    REQUIRE(validation.info.audio_channels == 2);
    REQUIRE(validation.info.frame_count == 480);
    REQUIRE(neon::fs::remove(path));
}

TEST_CASE("audio distance and Doppler calculations follow relative motion", "[audio]") {
    neon::audio::AudioEngine engine;
    neon::audio::SoundSource source;
    source.position = neon::math::Vec3(10.0f, 0.0f, 0.0f);
    const auto distant = engine.compute_spatial(source);
    REQUIRE(distant.distance_attenuation == Catch::Approx(1.0f / 11.0f).margin(1e-4));

    source.velocity = neon::math::Vec3(1.0f, 0.0f, 0.0f); // moving away
    const auto receding = engine.compute_spatial(source);
    REQUIRE(receding.doppler < 1.0f);
    source.velocity = neon::math::Vec3(-1.0f, 0.0f, 0.0f); // moving toward
    const auto approaching = engine.compute_spatial(source);
    REQUIRE(approaching.doppler > 1.0f);

    source.velocity = neon::math::Vec3(0.0f, 0.0f, 0.0f);
    neon::audio::AudioListener listener;
    listener.velocity = neon::math::Vec3(1.0f, 0.0f, 0.0f);
    engine.set_listener(listener);
    REQUIRE(engine.compute_spatial(source).doppler > 1.0f);
}

TEST_CASE("audio buses, one-shot sources, occlusion, and reverb affect real samples", "[audio]") {
    neon::audio::AudioEngine engine(1000);
    const auto bus = engine.add_bus("effects", 0.5f);
    neon::audio::SoundSource source;
    source.waveform = neon::audio::Waveform::Square;
    source.amplitude = 0.5f;
    source.bus_index = bus;
    source.loop = false;
    source.duration_seconds = 0.01f;
    neon::audio::ReverbSettings engine_reverb;
    engine_reverb.enabled = true;
    engine_reverb.delay_seconds = 0.01f;
    engine_reverb.feedback = 0.5f;
    engine_reverb.wet = 0.5f;
    engine.set_reverb(engine_reverb);
    const auto handle = engine.add_source(source);
    REQUIRE(engine.set_bus_muted(bus, true));
    auto muted = engine.render(8);
    for (float sample : muted.samples) REQUIRE(sample == 0.0f);

    REQUIRE(engine.set_bus_muted(bus, false));
    auto first = engine.render(1);
    REQUIRE(first.peak > 0.0f);
    auto tail = engine.render(20);
    REQUIRE(tail.peak > 0.0f); // the one-shot is over; this is the reverb tail
    REQUIRE_FALSE(engine.get_source(handle)->enabled);

    neon::physics::PhysicsWorld world;
    neon::physics::SphereBody occluder;
    occluder.position = neon::math::Vec3(1.0f, 0.0f, 0.0f);
    occluder.radius = 0.2f;
    world.add_body(occluder);
    neon::audio::AudioEngine occluded_engine;
    occluded_engine.set_physics_world(&world);
    neon::audio::SoundSource distant_source;
    distant_source.position = neon::math::Vec3(3.0f, 0.0f, 0.0f);
    REQUIRE(occluded_engine.compute_spatial(distant_source).occlusion == 0.35f);
    REQUIRE(occluded_engine.telemetry().occlusion_rays == 1);

    neon::audio::AudioEngine reverb_engine(1000);
    neon::audio::ReverbSettings reverb;
    reverb.enabled = true;
    reverb.delay_seconds = 0.01f;
    reverb.feedback = 0.5f;
    reverb.wet = 0.5f;
    reverb_engine.set_reverb(reverb);
    neon::audio::SoundSource short_source;
    short_source.waveform = neon::audio::Waveform::Square;
    short_source.loop = false;
    short_source.duration_seconds = 0.001f;
    reverb_engine.add_source(short_source);
    reverb_engine.render(1);
    const auto reverb_tail = reverb_engine.render(20);
    REQUIRE(reverb_tail.peak > 0.0f);
}
