# Host processing mode (real-time or offline)

The plugin uses the Offline oversampling setting while the host renders, and the Online setting otherwise. All formats end in one JUCE call, `AudioProcessor::isNonRealtime()`, read at the start of every audio block.

Sources below were checked in the JUCE 9.0.5 source (`modules/juce_audio_plugin_client`).

| Format | Signal the host gives | Where |
|---|---|---|
| VST3 | `processMode == Vst::kOffline`, set in setupProcessing and on every process call. `kPrefetch` (Cubase/Nuendo ASIO-Guard) counts as real-time. | VST3.cpp:3530, 3779 |
| CLAP | `render` extension. `renderSetMode` calls `setNonRealtime(mode != CLAP_RENDER_REALTIME)`. Runs on the main thread and may happen while the plugin is active. | third_party/clap-juce-extensions/src/wrapper/clap-juce-wrapper.cpp:1592-1594 |
| AU | `kAudioUnitProperty_OfflineRender`. AUv3 has its own path. | AU_1.mm:799-811; AUv3.mm:441 |
| AAX | `AAX_eNotificationEvent_EnteringOfflineMode` / `ExitingOfflineMode`, and AudioSuite processing-state notifications. | AAX.cpp:1314-1324 |
| LV2 | `lv2:freeWheeling` port, read on each run. | LV2.cpp:522, 637 |

## Limitation

Some hosts render without reporting offline mode: Ableton Live export, Reaper when "online render" is chosen, and any real-time bounce. The plugin then sees real-time and uses the Online setting. These per-DAW behaviours come from experience, not from source: to be confirmed in DAW tests.

Fallback: the diagnostic panel shows the mode actually used and the last offline pass. For such hosts, set Online equal to Offline before exporting.

## Latency

The reported latency follows the setting in use: the Online factor during playback, the Offline factor during render, plus the phase mode. At 1x it is zero. It is re-reported when the Online factor or phase mode changes and when the host flips between real-time and render.

- **VST3:** the host reads latency at `setupProcessing` / prepare, which happens when the mode flips.
- **CLAP:** the plugin must ask the host to restart at render start so it re-reads latency.
- **Risk:** a host that does not re-read latency at render start offsets the render by the difference between the two latencies.
