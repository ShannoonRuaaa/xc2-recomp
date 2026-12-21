# Audio output routing

The Sound tab selects an SDL playback device by name. The renderer and
the separate PCM AudioOut path both honor this setting. Default follows
the system output. A named device that disappears can fall back to the
system output and reconnect when its name reappears. Names can be shared
by several devices. XC2 keeps the selected ID while it remains available
and can choose a different matching ID after disconnection.

AudioOut checks for a different selection when the game appends PCM data.
It opens replacements on a worker and rebinds the existing stream so the
queued bytes, current gain and guest buffer release order survive a switch.
Already submitted device audio may still be cut short. A stopped stream
stays stopped. The default-only path does not create a worker.

If no output opens at startup, PCM AudioOut retains timed silent playback
until the game reopens it. The renderer has its own background startup
retry. Setting XC2_AUDIO=none disables both outputs. Speaker layout is
selected at startup. Changing devices does not renegotiate guest channels.

## Validation and remaining gaps

Compared with reaZelda TotK 27f82be5, runtime/audio_mixer.c, live
AUDIO_DEVICE selection. XC2 implements its own PCM queue in
runtime/ov_audio_out.c alongside runtime/audio_mixer.c.

The SDL dummy driver tests in tests/audio_output.c ran on Windows and
Linux in stereo, auto and 5.1 configurations. They simulate disconnection,
reconnection, duplicate endpoint names and a failed replacement binding.
The PCM fixture uses stereo samples in each run and checks queue retention,
paused and running switches, buffer release and shutdown with a pending
switch. It also checks disabled playback. The renderer fixture checks the
speaker mappings. The Linux suite also ran with trapping undefined behavior
checks. No physical playback, USB unplug or in-game transition was verified.

Music, effects and dialogue levels still require independent identification
of XC2 sound categories. Device routing does not provide that isolation.
