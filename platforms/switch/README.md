# Episode II Japanese hardware tests

This is a local development build for a Switch in full application mode.
The boot, field and battle test NROs embed a subset of privately converted disc data. Keep the NRO,
traces and packs private. The embedded subset cannot play the whole game.
Never use the trace output to replace a full pack.

Run commands from the project root. The local setup uses a Release build
in build/dev with compile_commands.json, generated Episode II code and
resources, and the bundled [graphics probe](probe/README.md) with the Linux wgpu
headers and the Horizon wgpu-native static library built by bridge/build.
The desktop build here uses the system FFmpeg option. The Switch build
uses the portlibs in the container.

For Linux development use Bash, Docker, Node.js with zstd support, Ninja,
the desktop build prerequisites and a Vulkan device. Prepare the bridge
before configuring the desktop build.

```sh
platforms/switch/probe/bridge/setup
platforms/switch/probe/bridge/build
cmake --preset dev -DCMAKE_BUILD_TYPE=Release -DZOHAR_SYSTEM_FFMPEG=ON -DCMAKE_EXPORT_COMPILE_COMMANDS=ON -DZOHAR_WGPU_ROOT="$PWD/platforms/switch/probe/out/linux"
ninja -C build/dev zohar test_game_convert test_x2_step
```

For diagnostic builds and transfers, export SWITCH_IP for the console
and HOST_IP for the build machine. Use actual IPv4 addresses on a trusted
LAN. You can put the two export lines in the ignored file
platforms/switch/local.env and run `source platforms/switch/environment`
before direct Node commands. Rebuild diagnostics if these addresses change.
Offline play builds need neither address. The optional SWITCH_PROBE_ROOT
selects another existing probe build.

1. Build the desktop application and run test_game_convert and test_x2_step.
2. Use the desktop converter to prepare build/reference/data/x2. Verify
   the program is SLPS-25368. The Premium Box IDs are 25366 and 25367.
3. Clone https://github.com/nx-mod/sdl3-nx into build/sdl3-nx at
   07ea26a3ca7b60bac414823f0f45e8738c61c217. Run platforms/switch/sdl.
4. Trace a desktop run with the full packs. The local diagnostic commands
   below assume the existing platforms/switch/reference helper.
5. Check a second desktop run with the compact pack against the full run
   before linking. Compare frame captures, memory and audio where applicable.

```sh
umask 077
strace -f -y -s 0 -e trace=pread64 -o build/reference/boot.trace platforms/switch/reference boot --frames 700 --capture-frames 80,410,660
node platforms/switch/trace-packs.cjs build/reference/boot.trace
platforms/switch/reference compact --pack "$PWD/build/nx/romfs/main.zpk" --frames 700 --capture-frames 80,410,660
platforms/switch/compile
platforms/switch/link
```

With NXlink active in Sphaira, platforms/switch/send replaces
sdmc:/switch/zohar-test/x2.nro on the console and connects from the build PC to
TCP 28773 on the Switch. Console logs are in build/nx. Check the program ID, font errors,
frame timings, game updates per interval and return to Sphaira. A line
saying the window closed alone does not establish a successful exit.

For the first field test, build a separate fixture covering scene 7001.
Use platforms/switch/send field to send x2-field.nro. Omit the field
argument to send the boot test.

```sh
strace -f -y -s 0 -e trace=pread64 -o build/reference/field.trace platforms/switch/reference fieldtrace --game-arg scene=7001 --frames 3600 --capture-frames 180,400,640,1250,1850 --audio-out build/reference/check/fieldtrace.wav
node platforms/switch/trace-packs.cjs --field build/reference/boot.trace build/reference/field.trace
platforms/switch/reference fieldcompact --pack "$PWD/build/nx/field-romfs/main.zpk" --game-arg scene=7001 --frames 3600 --capture-frames 180,400,640,1250,1850 --audio-out build/reference/check/fieldcompact.wav
platforms/switch/link field
```

The Switch field diagnostic runs 2,100 frames. Map 7001 starts with the
opening movie. A successful movie run tells us little about the cost of a
controllable 3D scene. One phase of the title runs at 20 logic ticks per
second by design. See docs/x2/start-up-and-code-overlays.md.

For the battle fixture, the desktop pilot can win and exit before the
requested maximum. Check the outcome, script faults, frame count and
graphics errors in the report even if the process returns status 2.

```sh
strace -f -y -s 0 -e trace=pread64 -o build/reference/fight.trace platforms/switch/reference fight --no-input --game-arg scene=6313 --game-arg battle=6309,pilot=1,quit=1 --set video.vertex_stage=very_fast --frames 2600 --capture-frames 240,700,1100,1480,1800,2150
node platforms/switch/trace-packs.cjs --battle build/reference/boot.trace build/reference/fight.trace
platforms/switch/link battle
```

Use platforms/switch/send battle after checking the compact data on
desktop. The pilot controls this encounter. Input from a player is disabled.

## Full SD installation

Keep both machines on a trusted private LAN. Each staging
run generates new random identifiers for both ends. The connection is
unencrypted. No additional inbound firewall rule on the PC is needed.

```sh
umask 077
sha256sum build/reference/data/x2/{main,render,disc1,disc2}.zpk >build/nx/full.sha256
source platforms/switch/environment
node platforms/switch/stage.cjs
```

This launches the small stage.nro in the test folder. The PC connects to
port 28772 on the Switch. Data stays under sdmc:/switch/zohar-test/packs/.
The receiver uses fixed filenames, checks free space, resumes .part files
and reads back each completed file for SHA-256 verification before renaming
it. Existing final packs must have the expected size and hash. If a partial
file is damaged, keep it separate for diagnosis before attempting a fresh
transfer. The four files together use 7,732,160,998 bytes.

Run platforms/switch/link MODE then platforms/switch/send MODE. The SD builds
embed only the project resources, interface translations and, for sd-start,
a test input recording. All SD modes open the real packs.

| Mode | What runs |
| --- | --- |
| sd-boot | Three writes and reads of a new temporary test slot, movie boundary checks on both discs, then a timed title test |
| sd-start | Recorded New Game input including declining the Episode I clear-data check |
| sd-field | First 2,100 frames of the opening movie |
| sd-battle | Automated encounter at original resolution |
| sd-480 | Same encounter at 640 by 480 |
| sd-hd | Same encounter at 960 by 720 |
| play | Interactive build at original resolution |
| play-480 | Interactive build at 640 by 480 |
| play-hd | Interactive build at 960 by 720 |

The interactive modes all install as /switch/zohar-test/episode2.nro.
They run offline and have no automatic frame limit. Use Sphaira in full
application mode. Hold Plus and Minus together for two seconds to request
a normal exit. Save in-game first. User data is rooted at
/switch/zohar-test/data/ and the Japanese save store is x2/saves-SLPS-25368.
The diagnostics and game use default settings on each boot. Menu settings
are not persisted by these builds. The game uses the Japanese discs and
the port's shared English program text. See docs/x2/releases.md.

## Interpreting results

Use node platforms/switch/timing.cjs build/nx/console-*.log for the
two-second sample windows. Compare the same part of each run. A weighted
average across field and battle results combines 30 and 60 Hz targets.
Slow loads count toward the total. The statistics do not include the final
partial sample. The first battle of the pilot is scripted by map 6313. The
requested group 6309 starts later, after control returns.

The frontend translation is built into the Switch port. The game still
selects its Japanese code path from the main pack manifest. Hardware
diagnostics report SDL buffer counts at shutdown. Speaker volume, audible
glitches and input feel still need human assessment. The separate SD save
test checks the container format and filesystem. A round trip through the
game's own save menu requires a separate play test.
