"""What tools/card_clock.cpp has printed for each camera of render-check.sh, as one table: milliseconds of a usual picture, and of the 99th in a hundred."""
import re
import sys
from pathlib import Path

LINE = re.compile(r"card clock\s+(.+?)\s+(\d+) times,\s+([\d.]+) ms, 99 % under\s+([\d.]+)")
START_ONLY = ("send ", "draw the clouds", "soften the clouds", "clouds to mirror", "no clouds", "corners of", "triangles of", "materials")

WHOLE = ("a whole picture", "a picture until hand-in")  # sums, each once a picture: see card_clock.cpp


def passes(file):
    """For each pass: its milliseconds in one picture. A pass that runs several times in a picture counts that often."""
    found = {name: (int(times), float(usual), float(most)) for name, times, usual, most in LINE.findall(file.read_text())}
    pictures = found.get("light to colours", (0,))[0]
    if not pictures:
        return {}
    return {name: (usual if name in WHOLE or times < 1.5 * pictures else usual * times / pictures, most) for name, (times, usual, most) in found.items() if not name.startswith(START_ONLY)}


def main():
    now, before = Path(sys.argv[1]), Path(sys.argv[2]) if len(sys.argv) > 2 else None
    for file in sorted(now.glob("*.times")):
        old = passes(before / file.name) if before and (before / file.name).exists() else {}
        new = passes(file)
        print(f"\n{file.stem}" if new else f"\n{file.stem}: nothing was timed, see {file}")
        for name, (usual, most) in sorted(new.items(), key=lambda one: -one[1][0]):
            if usual >= 0.01 or name.startswith("shadow"):
                was = f"   was {old[name][0]:6.2f}" if name in old else ""
                print(f"  {name:28} {usual:6.2f} ms   99 % under {most:6.2f}{was}")


main()
