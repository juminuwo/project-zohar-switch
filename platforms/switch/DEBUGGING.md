# Debugging Episode II JP on Switch

## Known working build

The original-resolution interactive build is at /switch/zohar-test/episode2.nro
on the SD card. Launch Episode II JP in Sphaira with full application memory.
Keep the four packs in /switch/zohar-test/packs/. No PC is needed for play.

Hardware testing confirmed Japanese voices, battle, saving and loading. Explosions
sometimes slow down. Earlier tests showed intermittent startup and shutdown
errors. The cause is still open. The campaign and disc transition are untested.
The default play build uses the original resolution and game timing.

Before rebuilding, keep a private copy of x2-play.nro, x2-play.elf,
x2-play.map and the source revision together. Record their checksums.

## When a problem happens

1. Note the area, enemy, action or cutscene, approximate time, and how to
   reproduce it. For a slowdown, note whether repeating the effect helps.
   For a crash, photograph the message and note whether it occurred at
   launch, during play, or on exit.
2. Keep a separate in-game save immediately before the problem if possible.
   After the game closes, copy /switch/zohar-test/data/x2/saves-SLPS-25368/
   and /switch/zohar-test/data/logs/ from the SD card to a private folder
   on the PC. Preserve the originals and any .bak files. Avoid writing
   to the card from a PC while the Switch is using it.
3. The latest log is zohar.log. At launch the game rotates up to three
   older logs, zohar.1.log through zohar.3.log. Collect them before
   repeated restarts. A hard crash may leave the last messages unwritten.
   For a crash, also check /atmosphere/crash_reports/ for the matching time.
   Match the reported module ID against the build ID in the saved ELF.
   Keep game data, logs and saves private.

## Developer workflow

The interactive executable has no network logging. The local test logs in
build/nx/console-*.log cover previous diagnostics only. For a new incident
reproduce with a copy of the save in an isolated data directory on desktop
first. Compare against the Switch before changing rendering or game code.
The existing platforms/switch/reference script uses the reference data directory,
so inspect it before any save-based run.

For a timed battle run on hardware, return to Sphaira and enable NXlink.
From the repository root run the following in the existing build environment.

```sh
platforms/switch/compile
platforms/switch/link sd-battle
platforms/switch/send sd-battle
node platforms/switch/timing.cjs "$(ls -t build/nx/console-*.log | head -1)"
```

This launches a scripted encounter and replaces /switch/zohar-test/x2.nro.
It shares the game data directory, so back up saves before hardware testing.
The pilot does not reproduce arbitrary encounters. Use sd-start for the
recorded New Game path and sd-field for the opening. Diagnostic logs travel
from the Switch on TCP 28773 over a connection initiated by the PC.
Check the IPs in the README if the network changes.

Only send play when intentionally replacing the interactive build.
To roll back, close the game, back up current saves, then copy the archived
x2-play.nro to /switch/zohar-test/episode2.nro without touching the packs
or save directory. Do not use a newer ELF to interpret an older crash.
