#pragma once

// Single source of truth for all APVTS parameter ID strings.
namespace ParamId
{
    // Volume (8 channels)
    inline const char* vol(int ch)
    {
        static const char* ids[] = {
            "vol_0","vol_1","vol_2","vol_3","vol_4","vol_5","vol_6","vol_7"
        };
        if (ch < 0 || ch > 7) return ids[0];
        return ids[ch];
    }

    // Pan (8 channels) — 0.0 = hard left, 0.5 = centre, 1.0 = hard right
    inline const char* pan(int ch)
    {
        static const char* ids[] = {
            "pan_0","pan_1","pan_2","pan_3","pan_4","pan_5","pan_6","pan_7"
        };
        if (ch < 0 || ch > 7) return ids[0];
        return ids[ch];
    }

    // Kick (7 params)
    constexpr const char* KICK_TUNE     = "kick_tune";
    constexpr const char* KICK_DECAY    = "kick_decay";
    constexpr const char* KICK_PUNCH    = "kick_punch";
    constexpr const char* KICK_PITCHENV = "kick_pitchenv";
    constexpr const char* KICK_DRIVE    = "kick_drive";
    constexpr const char* KICK_SUB      = "kick_sub";
    constexpr const char* KICK_RUMBLE   = "kick_rumble";

    // Snare
    constexpr const char* SNARE_TUNE  = "snare_tune";
    constexpr const char* SNARE_DECAY = "snare_decay";
    constexpr const char* SNARE_SNAP  = "snare_snap";
    constexpr const char* SNARE_NOISE = "snare_noise";

    // Hats
    constexpr const char* HATS_DECAY = "hats_decay";
    constexpr const char* HATS_TONE  = "hats_tone";
    constexpr const char* HATS_BODY  = "hats_body";

    // Tom
    constexpr const char* TOM_TUNE     = "tom_tune";
    constexpr const char* TOM_DECAY    = "tom_decay";
    constexpr const char* TOM_PITCHENV = "tom_pitchenv";
    constexpr const char* TOM_ATTACK   = "tom_attack";

    // Perc1
    constexpr const char* PERC1_TUNE   = "perc1_tune";
    constexpr const char* PERC1_DECAY  = "perc1_decay";
    constexpr const char* PERC1_DETUNE = "perc1_detune";
    constexpr const char* PERC1_DRIVE  = "perc1_drive";

    // Perc2
    constexpr const char* PERC2_TUNE  = "perc2_tune";
    constexpr const char* PERC2_DECAY = "perc2_decay";
    constexpr const char* PERC2_NOISE = "perc2_noise";
    constexpr const char* PERC2_PITCH = "perc2_pitch";

    // Bass1 (round offbeat) — same param names as Bass2 but indexed
    constexpr const char* BASS1_CUTOFF = "bass1_cutoff";
    constexpr const char* BASS1_RESO   = "bass1_reso";
    constexpr const char* BASS1_ENVMOD = "bass1_envmod";
    constexpr const char* BASS1_DECAY  = "bass1_decay";
    constexpr const char* BASS1_ACCENT = "bass1_accent";

    // Bass2 (acid 303)
    constexpr const char* BASS2_CUTOFF = "bass2_cutoff";
    constexpr const char* BASS2_RESO   = "bass2_reso";
    constexpr const char* BASS2_ENVMOD = "bass2_envmod";
    constexpr const char* BASS2_DECAY  = "bass2_decay";
    constexpr const char* BASS2_ACCENT = "bass2_accent";

    // Sidechain (kick → bass/FX/sampler/tom ducking)
    constexpr const char* SC_BASS1         = "sc_bass1";
    constexpr const char* SC_BASS2         = "sc_bass2";
    constexpr const char* SC_RELEASE       = "sc_release";
    constexpr const char* SC_HOLD          = "sc_hold";          // 0..80 ms peak hold before recovery
    constexpr const char* SC_CURVE         = "sc_curve";         // 0=EXP, 1=LIN, 2=S-CURVE, 3=CONVEX
    constexpr const char* SC_SYNC          = "sc_sync";          // 0=FREE, 1=1/16, 2=1/8, 3=1/8d, 4=1/4, 5=1/2
    constexpr const char* SC_GHOST         = "sc_ghost";         // true=ghost kick ducks even when muted
    constexpr const char* SC_BASS1_LOWBAND = "sc_bass1_lowband"; // true=low-band shelf, false=full-band
    constexpr const char* SC_BASS2_LOWBAND = "sc_bass2_lowband"; // true=low-band shelf, false=full-band
    constexpr const char* SC_SHELF_HZ      = "sc_shelf_hz";      // 80..320 Hz low-band duck shelf
    constexpr const char* SC_FX_DEPTH      = "sc_fx_depth";      // Master Reverb/Delay/Spiral wet duck depth
    constexpr const char* SC_SAMPLER_DEPTH = "sc_sampler_depth"; // Sampler A/B kick duck depth
    constexpr const char* SC_TOM_DEPTH     = "sc_tom_depth";     // Tom/Perc1/Perc2 kick duck depth

    // Global
    constexpr const char* SWING = "swing";

    // Master FX
    constexpr const char* MASTER_DRIVE = "master_drive";
    constexpr const char* DELAY_TIME   = "delay_time";
    constexpr const char* DELAY_FB     = "delay_fb";
    constexpr const char* DELAY_MIX    = "delay_mix";
    constexpr const char* DELAY_SYNC   = "delay_sync"; // 0=off, 1=1/4, 2=1/8, 3=1/8d, 4=1/16, 5=1/16d, 6=1/32

    // Master Reverb + Compressor
    constexpr const char* REVERB_SIZE = "reverb_size";
    constexpr const char* REVERB_MIX  = "reverb_mix";
    constexpr const char* COMP_AMOUNT = "comp_amount";

    // MIDI output toggle
    constexpr const char* MIDI_OUT    = "midi_out";

    // Master "TIGHT" toggle — Elektron-style bass tightener (lower mono fold + low-shelf cut)
    constexpr const char* TIGHT       = "tight";

    // AUTO mode — heuristic cruise control (mutates patterns each bar)
    constexpr const char* AUTO_ENABLE   = "auto_enable";
    constexpr const char* AUTO_MUTATION = "auto_mutation";
    constexpr const char* AUTO_DRIFT    = "auto_drift";

    // CHAOS // UNDERGROUND SAMPLE BUS A & B
    constexpr const char* CHAOS_ENABLE  = "chaos_enable";
    constexpr const char* CHAOS_BANK    = "chaos_bank";   // 0..7 factory, 8=custom WAV
    constexpr const char* CHAOS_DENSITY = "chaos_density";
    constexpr const char* CHAOS_GATE    = "chaos_gate";
    constexpr const char* CHAOS_GRIT    = "chaos_grit";
    constexpr const char* CHAOS_PITCH   = "chaos_pitch";
    constexpr const char* CHAOS_VOL     = "chaos_vol";
    constexpr const char* CHAOS_CLEAN   = "chaos_clean";  // true=bypass 400 Hz HPF + megaphone BP (full-range hi-fi)
    constexpr const char* CHAOS_DUCK    = "chaos_duck";   // true=kick sidechain ducking active on Sampler A

    constexpr const char* CHAOS_B_ENABLE  = "chaos_b_enable";
    constexpr const char* CHAOS_B_BANK    = "chaos_b_bank";
    constexpr const char* CHAOS_B_DENSITY = "chaos_b_density";
    constexpr const char* CHAOS_B_GATE    = "chaos_b_gate";
    constexpr const char* CHAOS_B_GRIT    = "chaos_b_grit";
    constexpr const char* CHAOS_B_PITCH   = "chaos_b_pitch";
    constexpr const char* CHAOS_B_VOL     = "chaos_b_vol";
    constexpr const char* CHAOS_B_CLEAN   = "chaos_b_clean";
    constexpr const char* CHAOS_B_DUCK    = "chaos_b_duck";

    // Chaosillator XY Pad (DAW-automatable & MIDI-learnable)
    constexpr const char* XY_X            = "xy_x";
    constexpr const char* XY_Y            = "xy_y";
    constexpr const char* XY_MIX          = "xy_mix";
    constexpr const char* XY_MODE         = "xy_mode";
    constexpr const char* XY_TARGET       = "xy_target";
    constexpr const char* XY_HOLD         = "xy_hold";

    // Live FX & Master Sound System controls
    constexpr const char* DUB_THROW     = "dub_throw";    // momentary delay feedback throw
    constexpr const char* SPIRAL_DRIVE  = "spiral_drive"; // Spiral FX distortion/grit range (0..1)
    constexpr const char* MONO_SUB      = "mono_sub";     // M/S mono-maker < 120 Hz
    constexpr const char* DJ_FILTER     = "dj_filter";    // bipolar DJ isolator (-1 LP .. 0 bypass .. +1 HP)
    constexpr const char* ISO_KILL_LOW  = "iso_kill_low"; // 3-band DJ isolator LOW kill (< 250 Hz)
    constexpr const char* ISO_KILL_MID  = "iso_kill_mid"; // 3-band DJ isolator MID kill (250..2500 Hz)
    constexpr const char* ISO_KILL_HIGH    = "iso_kill_high";// 3-band DJ isolator HIGH kill (> 2500 Hz)
    constexpr const char* MASTER_VOL       = "master_vol";   // Master output fader (0..1.25, 1.0 = 0 dB unity)
    constexpr const char* MASTER_CLIP      = "master_clip";      // Pre-limiter 2x oversampled transient clipper (0..1)
    constexpr const char* MASTER_LIM_ON    = "master_lim_on";    // Master true-peak limiter enable (latency-preserving bypass)
    constexpr const char* MASTER_LIM_CEIL  = "master_lim_ceil";  // Master limiter ceiling (-3.0..-0.3 dBTP)
    constexpr const char* MASTER_LIM_TRIM  = "master_lim_trim";  // Master limiter input trim (-6.0..+6.0 dB around -1.5 dB nominal headroom)
    constexpr const char* MASTER_COMP_MIX  = "master_comp_mix";  // Glue compressor NY parallel mix (0..1)
    constexpr const char* MASTER_DRIVE_POST = "master_drive_post";// false=Drive pre-FX, true=Drive post-Reverb/Delay
    constexpr const char* MASTER_FX_BYPASS = "master_fx_bypass"; // Latency-compensated Master FX A/B bypass
    constexpr const char* MASTER_MONO_CHECK = "master_mono_check";// Full-band post-limiter mono monitor check
    constexpr const char* MASTER_DIM       = "master_dim";       // -18 dB studio/live monitor dim
}
