# mc-world

A C++20 program that generates a fantasy capital and builds it in Minecraft Java Edition through a small Paper
plugin. The full specification is in [SPEC.md](SPEC.md), the byte format in [PROTOCOL.md](PROTOCOL.md), and the
current state in [PROGRESS.md](PROGRESS.md).

## Pinned versions

| Part | Version |
|------|---------|
| Minecraft client and server | 26.3 |
| Paper | 26.3 build 278 (stable), SHA-256 checked by `scripts/setup-server.sh` |
| Paper API | `io.papermc.paper:paper-api:26.3.build.278-stable` |
| Java | 25 |
| Gradle | 9.9.4, through the wrapper |
| C++ | C++20, GCC 16, CMake 3.28 or newer |

## Use

    scripts/setup-server.sh              # download Paper, build and install the plugin
    cmake -S . -B build && cmake --build build -j
    ctest --test-dir build               # C++ tests (the default Debug build has sanitizers on)
    scripts/e2e.sh                       # stage 1 check on the real server
    scripts/run-server.sh                # play: join localhost with a 26.3 client
    build/set_block 0 -50 0 minecraft:gold_block

You must accept the Minecraft EULA yourself in `server/eula.txt` before the server will start. The world in
`server/` is disposable; do not build anything there that you want to keep.
