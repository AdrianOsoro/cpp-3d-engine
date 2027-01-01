"""All that the rounder ute's successor has behind its cab."""
from tub import inner_tub
from ute_8_skin import AXLES
from ute_9_back import bumper
from ute_9_bar import bar
from ute_9_tail import OUTLINE, ROUND, lamps
from ute_9_tub import EDGE, FLOOR, FRONT_END, sides, tailgate


def tray():
    sides(OUTLINE, ROUND)
    inner_tub(FRONT_END, 4.17, FLOOR, EDGE - 0.004, AXLES)
    for build in (tailgate, lamps, bumper, bar):
        build()
