#!/usr/bin/env python3
"""How long a picture takes, compared with a fixed baseline: the median, and what 99 of 100 pictures stay under (p99).

  scripts/card-times.py quiet [--build build] [--before OTHER_BUILD] [--runs 5] [--save]
  scripts/card-times.py play  [the same]

quiet  compares code. Nothing else may keep the computer busy: the processor and the graphics chip share their power, and two busy threads alone make a
       picture a third slower. A run in which other programs take more than OTHERS of the processor, or OTHERS_DRAW of the graphics chip, is thrown away and done again.
play   the game itself, with its simulation and all its threads: somebody runs up the street among 200 who walk, and two lab scenes, one with people of sixteen jointed bones each who fall.
       This one is held against the 14 ms that docs/RENDERING.md gives all passes of the card together. It makes one step a picture and draws as fast as it
       can, so more often than 60 times a second. "apart" is the time from one picture to the next as the game measures it, for which engine/OBJECTIVES.md
       has 16.67 ms; without a screen several pictures wait in line, so it comes in bursts. There is no traffic: the city's life is not part of the engine.
engine_card_look is not used: with it the chip stayed at 800 MHz in many runs and not in others, so the same program took from 10 to 17 ms. The game and the lab
do not have that. Why is not known.
Neither measures while the battery is being charged: that takes a changing share of the power, and what it does to the chip is not known well enough.
The battery and the mains have a baseline each.
--before  a build of the step before; its runs and those of --build take turns. --save writes engine/baseline/card_times.json, which stays as it is from
       then on: it holds the commit it was measured at. For a small difference build that commit too and give it as --before, for drivers change as well.
"median" and "p99" are of the sum that the baseline was measured by, "a whole picture" in engine/tools/card_clock.cpp: letters and enlarging count for the
picture that follows. "median_handed_in" and "p99_handed_in" are of the picture's own parts up to its hand-in, and it is these that are held against the 14 ms.
It stops with 1 if a median or a 99 % has grown by more than 1 ms since the baseline.
"""
import argparse, glob, json, os, pathlib, re, resource, statistics, subprocess, sys, tempfile, time

ROOT = pathlib.Path(__file__).resolve().parent.parent
BASELINE = ROOT / "engine/baseline/card_times.json"
REGIONS = ROOT / "build/card-times-regions"
WANTED = ["0,0", "0,-1", "0,-2", "-1,0", "-1,-1", "-1,-2", "1,0", "1,-1"]
OTHERS = 0.025      # of the whole processor; two busy threads of sixteen, 12 %, make a picture a third slower
MOST_MORE = 1.0      # ms
OTHERS_DRAW = 0.02   # of the time, by other programs on the graphics chip: the desktop, a browser
TARGET = 14.0        # ms, for 99 of 100 pictures
FIRST = 5            # pictures at the start that only fill the card's memory
CHIP = next(iter(glob.glob("/sys/class/drm/card*/device/hwmon/hwmon*/freq1_input")), None)

WALKERS = "200"
STREET, GLASS = "24,13.7,-36,-40,13,10", "41,13.7,-35.5,52,14,-48"
ROUTE = ["--from", "24,13.7,-36,8,13,-60", "--route", "8,-60,-20,-110,-60,-190,-100,-260"]


def scenes(kind, engine, out):
    play = [f"{engine}/engine_play", str(REGIONS), "--test", "12,1920,1200", f"{out}.png", "--creatures", WALKERS, *ROUTE]
    lab = [f"{engine}/engine_lab", "--larger", "3", "--steps", "400", "--picture", f"{out}.ppm", "--smooth", "time", "--sky", "clouds", "--scene"]
    if kind == "quiet":
        alone = [f"{engine}/engine_play", str(REGIONS), "--test", "8,1920,1200", f"{out}.png", "--creatures", "0", "--from"]
        return {
            "city, up the street": (alone + [STREET, "--smooth", "time"], {}),
            "city, up the street, four samples": (alone + [STREET, "--smooth", "4"], {}),
            "city, before much glass": (alone + [GLASS, "--smooth", "time"], {}),
            "street after rain": (lab + ["Street after rain"], {}),
        }
    return {
        "game as it starts today": (play, {}),
        "game, smoothed over time": (play + ["--smooth", "time"], {}),
        "lab, street after rain": (lab + ["Street after rain"], {}),
        "lab, falling people": (lab + ["Falling people"], {}),
    }


def processor():
    spent = [int(n) for n in open("/proc/stat").readline().split()[1:9]]
    return sum(spent) - spent[3] - spent[4], sum(spent)


def power():
    """What the computer runs on."""
    states = [pathlib.Path(p).read_text().strip() for p in glob.glob("/sys/class/power_supply/BAT*/status")]
    return "charging" if "Charging" in states else "battery" if "Discharging" in states else "mains"


def drawn_by():
    """Seconds that the graphics chip has worked so far, for each program that it tells us of."""
    spent = {}
    for process in glob.glob("/proc/[0-9]*"):
        try:
            clients = {}
            for file in os.listdir(f"{process}/fdinfo"):
                if "renderD" in (at := os.readlink(f"{process}/fd/{file}")) or "/dri/card" in at:
                    said = dict(line.split(":", 1) for line in open(f"{process}/fdinfo/{file}").read().splitlines() if ":" in line)
                    clients[said.get("drm-client-id", file)] = int(said.get("drm-engine-gfx", "0").split()[0]) / 1e9
            if clients:
                spent[process] = sum(clients.values())
        except (OSError, ValueError):
            pass  # it has ended, or is somebody else's
    return spent


def number(path):
    try:
        return float(open(path).read())
    except (OSError, ValueError):
        return float("nan")


def middle(numbers):
    return statistics.median(numbers) if numbers else float("nan")


def run(kind, build, name):
    """One run; None if other programs were busy."""
    with tempfile.TemporaryDirectory() as folder:
        engine = pathlib.Path(build).resolve() / "engine"
        command, more = scenes(kind, engine, f"{folder}/picture")[name]
        pictures = pathlib.Path(folder) / "pictures"
        environment = os.environ | more | {"SDL_VULKAN_LIBRARY": f"{engine}/libengine_card_clock.so", "CARD_CLOCK_PICTURES": str(pictures)}
        before, used, own = processor(), resource.getrusage(resource.RUSAGE_CHILDREN), time.monotonic()
        drew = drawn_by()
        with open(f"{folder}/said", "w+") as said:
            program = subprocess.Popen(command, env=environment, stdin=subprocess.DEVNULL, stdout=said, stderr=subprocess.STDOUT)
            chip, cores = [], []
            while program.poll() is None:
                if number(CHIP.split("/hwmon/")[0] + "/gpu_busy_percent" if CHIP else "") > 50:
                    chip.append(number(CHIP) / 1e6)
                    cores.append(statistics.mean(number(p) for p in glob.glob("/sys/devices/system/cpu/cpu[0-9]*/cpufreq/scaling_cur_freq")) / 1e3)
                time.sleep(0.2)
            if program.returncode != 0 or not pictures.exists():
                said.seek(0)
                sys.exit(f"{name}: ended with {program.returncode}\n{said.read()[-2000:]}")
        seconds = time.monotonic() - own
        others_draw = sum(max(0.0, much - drew.get(who, much)) for who, much in drawn_by().items()) / seconds
        after, now = processor(), resource.getrusage(resource.RUSAGE_CHILDREN)
        mine = (now.ru_utime + now.ru_stime - used.ru_utime - used.ru_stime) * os.sysconf("SC_CLK_TCK")
        others = max(0.0, (after[0] - before[0] - mine) / max(1, after[1] - before[1]))
        took = [(float(line.split()[0]), float(line.split()[-1])) for line in pictures.read_text().splitlines()[FIRST:]]  # an older build gives only the first
        told = re.search(r"(\d+) frames of \d+ x \d+, [\d.]+ ms each, one in a hundred longer than ([\d.]+) ms", pathlib.Path(f"{folder}/said").read_text())
        if told:  # the game waits until all the land is there, and only then begins to measure
            took = took[-int(told[1]):]
        whole, handed_in = (sorted(sums) for sums in zip(*took))
        last = int(len(took) * 0.99)
        return {"median": middle(whole), "p99": whole[last], "median_handed_in": middle(handed_in), "p99_handed_in": handed_in[last], "pictures": len(took), "chip_mhz": middle(chip), "processor_mhz": middle(cores), "others": others, "others_draw": others_draw} | ({"apart_p99": float(told[2])} if told else {})


def measure(kind, builds, runs):
    """Every scene so many times, the builds in turn."""
    out = {build: {} for build in builds}
    for name in scenes(kind, pathlib.Path("."), ""):
        for _ in range(runs):
            for build in builds:
                for _ in range(8):
                    one = run(kind, build, name)
                    quiet = one["others"] <= OTHERS and one["others_draw"] <= OTHERS_DRAW
                    print(f"  {name:<42} {one['median']:6.2f} {one['p99']:6.2f} ms  chip {one['chip_mhz']:5.0f} MHz, processor {one['processor_mhz']:5.0f} MHz, others {one['others']:4.0%} and {one['others_draw']:4.1%} of the chip{'' if quiet else '  THROWN AWAY: other programs are busy'}", flush=True)
                    if quiet:
                        break
                    time.sleep(5)
                else:
                    sys.exit("other programs keep the computer busy: close them and try again")
                out[build].setdefault(name, []).append(one)
    return {build: {name: {key: round(middle([r[key] for r in all_runs]), 3) for key in all_runs[0]} | {"runs": len(all_runs), "medians": [round(r["median"], 2) for r in all_runs]} for name, all_runs in of.items()} for build, of in out.items()}


def main():
    words = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    words.add_argument("kind", choices=["quiet", "play"])
    words.add_argument("--build", default=str(ROOT / "build"))
    words.add_argument("--before")
    words.add_argument("--runs", type=int, default=5)
    words.add_argument("--save", action="store_true")
    words.add_argument("--commit", default="HEAD", help="what --build was built from, for --save")
    said = words.parse_args()
    missing = [place for place in WANTED if not (REGIONS / f"{place.replace(',', '_')}.vox").exists()]
    if missing:
        subprocess.run([f"{said.build}/engine/engine_export", str(ROOT / "data/tiles"), str(REGIONS), *missing], check=True)
    source = power()
    if source == "charging":
        sys.exit("the battery is being charged, and the chip shares its power: wait until it is full, or measure on the battery")
    builds = [said.before, said.build] if said.before else [said.build]
    now = measure(said.kind, builds, said.runs)
    if power() != source:
        sys.exit(f"the computer ran on the {source} at first and then no longer: these numbers are of no use")
    kept = json.loads(BASELINE.read_text()) if BASELINE.exists() else {}
    if said.save:
        if said.kind in kept.get(source, {}):
            sys.exit(f"{BASELINE} has a baseline for this already, and it is meant to stay")
        commit = subprocess.run(["git", "rev-parse", "--short=12", said.commit], cwd=ROOT, capture_output=True, text=True, check=True).stdout.strip()
        kept.setdefault(source, {})[said.kind] = {"commit": commit, "date": time.strftime("%Y-%m-%d"), "scenes": now[said.build]}
        BASELINE.write_text(json.dumps(kept, indent=1) + "\n")
    fixed = kept.get(source, {}).get(said.kind, {}).get("scenes", {})
    if not fixed:
        print(f"there is no baseline for this on the {source}")
    grown = False
    for name, one in now[said.build].items():
        print(f"{name}: median {one['median_handed_in']:.2f} ms, 99 % under {one['p99_handed_in']:.2f} ms until hand-in; as the baseline counts {one['median']:.2f} and {one['p99']:.2f} ms, chip at {one['chip_mhz']:.0f} MHz{', pictures apart 99 %% under %.2f ms' % one['apart_p99'] if 'apart_p99' in one else ''}{'  OVER 14 ms' if one['p99_handed_in'] > TARGET else ''}")
        for what, old in (("the step before", now[said.before].get(name) if said.before else None), ("the baseline", fixed.get(name))):
            if old:
                more = one["median"] - old["median"], one["p99"] - old["p99"]
                print(f"    against {what}: median {more[0]:+.2f}, 99 % {more[1]:+.2f} ms")
                if what == "the baseline" and max(more) > MOST_MORE:
                    grown = True
                    print("    MORE THAN 1 ms OVER THE BASELINE: ask before going on")
                if abs(one["chip_mhz"] / old["chip_mhz"] - 1) > 0.1:
                    print(f"    the chip's clock was another: {old['chip_mhz']:.0f} MHz then. This says little about the code")
    return 1 if grown else 0


if __name__ == "__main__":
    sys.exit(main())
