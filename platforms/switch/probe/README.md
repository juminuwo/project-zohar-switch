# Switch Vulkan probe

On a fresh checkout, run `./compile-shaders fetch` to download locked Rust dependencies. Build with `./build`. The script runs the local switch-dev
container offline, validates the SPIR-V, builds the NRO and tests the same
compute kernel on the Linux host GPU. Host timings include queue submission
and fence waiting. They do not predict console frame rates.

For a console run, open Sphaira in full application mode with NXlink enabled.
Export SWITCH_IP with the IPv4 address of the Switch. Run `./send` on the workstation.
This replaces /switch/gpu-probe/gpu-probe.nro on the SD and launches it.
Logs go to out/switch-*.log and append to sdmc:/gpu-probe.log.
If the log connection fails, the SD copy is the fallback. An orange marker orbiting a teal disc
is expected before returning to Sphaira. No controller input is needed.

The test uses seven input bindings and one output binding in a coherent
host-visible buffer, with 64 invocations per workgroup. Each size runs once
to warm up and ten times for timing. It checks the final output against a CPU
formula. The Switch build also checks a Vulkan VI surface and presents a
sequence of 361 frames via a swapchain. A failure may reflect probe requirements such as a
coherent allocation or transfer-destination surface support. This is not a
wgpu or gameplay benchmark.

## Exit diagnostics

On the Mariko test console v0.2 completed compute, displayed teal and
returned from Vulkan teardown before a system error. The PASS label covers
the GPU test only. v0.3 calls __libnx_exit directly after explicit Vulkan
cleanup, bypassing the standard C exit callbacks as a diagnostic experiment.
It wraps libnx window shutdown to keep logging until the native window closes.
A complete hardware pass requires a clean return to Sphaira as well.

The v0.3 run on Mariko returned cleanly to Sphaira after a visible teal frame.
The saved binaries, source and log are in out/v03. Both logging order and
exit handling changed, so this does not identify a single root cause.

## v0.4 graphics check

Naga 29 compiles card.wgsl to SPIR-V on the workstation. Desktop and Switch
draw frames 0 and 60 offscreen and verify the marker changed sides using
pixel readback. In handheld mode the Switch copies 960x720 frames into the
center of its 1280x720 surface, using the RGBA8 format observed in v0.3.
The diagnostic serializes GPU work. Its reported intervals measure the CPU
loop through presentation, not physical scanout or game performance.
It exercises Vulkan directly and does not yet run wgpu-native.

## v0.5 wgpu-native

Run `./bridge/setup`, `./bridge/build`, `./bridge/link`, then `./bridge/test`.
The test uses Xvfb and the upstream Linux wgpu-native release. For Switch,
use `./send wgpu` in handheld application mode. The separate v0.4 Vulkan
control remains available via `./send`. Both write the same SD log.

The Switch experiment uses gfx-rs/wgpu-native v29.0.1.1 with wgpu-core,
wgpu-hal and Horizon support from JohnUzoka/bevy-horizon (29.0.4). See
out/bevy/CREDITS.md, its patches and licenses, and the upstream native
licenses. The extra FFI entry point in bridge/surface.rs wraps libnx NWindow.
bridge/link isolates NVK's Rust symbols following bevy-horizon's
scripts/localize_nvk.sh. This local test build is for hardware evaluation.
The C program sends the WGSL source to the device and draws a 960x720
viewport, using a different submission path from v0.4. It checks reported
adapter limits and render errors. It does not read back pixels in v0.5.

## v0.6 storage test

The current wgpu test checks eight storage bindings, reads back 691,200
results and draws a 960 by 720 viewport on the handheld screen. On the
HAC-001(-01), 360 presentation intervals averaged 60.19 per second, with
a longest interval of 30.08 ms. This measures only the synthetic workload.
