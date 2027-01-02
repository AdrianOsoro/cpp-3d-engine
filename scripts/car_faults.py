# What may not be wrong with a car that is ready to drive. Only numbers go in, so that it can be tried without Blender: python3 scripts/car_faults.py
LORRY = 3500  # kilos: who weighs more is one by law, and may be longer
LENGTHS = {False: (3.0, 6.5), True: (5.0, 12.0)}  # metres
TYRES = {False: (0.5, 0.95), True: (0.75, 1.5)}   # from top to bottom
OFF_ROAD = 0.02   # metres that a wheel may stand above the road or in it
CLEARANCE = 0.7   # and that the lowest of the body may be above it, for a car


def bare_metal(colour, metal):
    """Grey or white and mostly metal: it shows only what is around it, like chrome or steel. Paint is varnish on a colour, with some flakes of metal at most. If `colour` is None a picture says it."""
    return colour is not None and metal > 0.5 and min(colour) > 0.1 and max(colour) - min(colour) < 0.05


def faults(length, mass, wheels, body_low, surfaces):
    """`wheels`: for each how large it is from top to bottom, and the height of its lowest corner. `surfaces`: name, share of the outside, colour or None, metal."""
    lorry, out = mass > LORRY, []
    kind = "lorry" if lorry else "car"
    low, high = LENGTHS[lorry]
    if not low <= length <= high:
        out.append(f"it is {length:.2f} m long; a {kind} has {low} to {high} m")
    if len(wheels) != 4:
        out.append(f"it has {len(wheels)} wheels")
    low, high = TYRES[lorry]
    for k, (size, lowest) in enumerate(wheels):
        if not low <= size <= high:
            out.append(f"wheel {k} is {size:.2f} m high; that of a {kind} has {low} to {high} m, so the length in cars.txt is wrong, or no wheel was found")
        if not abs(lowest) <= OFF_ROAD:
            out.append(f"wheel {k} stands {abs(lowest) * 100:.1f} cm {'above' if lowest > 0 else 'in'} the road")
    if body_low < -OFF_ROAD:
        out.append(f"its body reaches {-body_low * 100:.1f} cm into the road")
    if not lorry and body_low > CLEARANCE:
        out.append(f"its body begins {body_low:.2f} m above the road")
    if surfaces:  # a tray of aluminium is metal and may be large, but most of a car is paint
        name, share, colour, metal = max(surfaces, key=lambda one: one[1])
        if bare_metal(colour, metal):
            out.append(f"most of its outside, {share:.0%}, is '{name}', metal without a colour: that is no paint")
    return out


def try_it():
    good = dict(length=4.9, mass=1550, wheels=[(0.66, 0.0)] * 4, body_low=0.12, surfaces=[("paint", 0.6, (0.8, 0.8, 0.8), 0), ("aluminium", 0.3, (0.5, 0.5, 0.5), 1), ("black metal", 0.3, (0.02, 0.02, 0.02), 1), ("grey with flakes", 0.3, (0.2, 0.2, 0.2), 0.4), ("blue", 0.3, (0.6, 0.6, 0.9), 1), ("of a picture", 0.3, None, 1)])
    lorry = dict(good, length=7.0, mass=9000, wheels=[(1.2, 0.0)] * 4, body_low=0.9)
    assert faults(**good) == [] and faults(**lorry) == []
    for wrong, says in ((dict(length=490.0), "490.00 m long"), (dict(length=0.049), "0.05 m long"), (dict(length=float("nan")), "nan m long"), (dict(length=7.0), "7.00 m long"),
                        (dict(wheels=[(0.66, 0.0)] * 3 + [(0.66, 0.06)]), "wheel 3 stands 6.0 cm above"), (dict(wheels=[(0.66, -0.03)] + [(0.66, 0.0)] * 3), "wheel 0 stands 3.0 cm in"),
                        (dict(wheels=[(1.1, 0.0)] + [(0.66, 0.0)] * 3), "wheel 0 is 1.10 m high"), (dict(wheels=[(0.66, 0.0)] * 3), "3 wheels"),
                        (dict(body_low=-0.1), "10.0 cm into the road"), (dict(body_low=0.9), "begins 0.90 m above"), (dict(surfaces=[("Paint_Color", 0.6, (1, 1, 1), 1)]), "'Paint_Color', metal"), (dict(surfaces=[("Car_Paint", 0.5, (0.21, 0.21, 0.21), 1)]), "'Car_Paint', metal")):
        found = faults(**dict(good, **wrong))
        assert len(found) == 1 and says in found[0], (wrong, found)
    assert len(faults(**dict(good, length=490.0, body_low=-10.0))) == 2


if __name__ == "__main__":
    try_it()
    print("the faults of a car are all found")
