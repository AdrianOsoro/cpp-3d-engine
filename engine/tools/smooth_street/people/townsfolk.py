"""More people for the street than the lab has, made in the same way out of the same free pieces (see scripts/people/folk.py for what each word means):

    WALKS=... blender --background --python engine/tools/smooth_street/people/townsfolk.py -- FOLDER [NAME ...]

make.sh beside this calls it. Nobody of them is a real person."""
import os
import runpy
import sys
import types

WHITE = (1, 1, 1)


def grey(red, green, blue):
    return ("grey", (red, green, blue))


DARK, BROWN, FAIR, RED, SILVER = grey(0.10, 0.10, 0.11), grey(0.34, 0.22, 0.14), grey(1.3, 1.0, 0.62), grey(0.50, 0.23, 0.13), grey(1.39, 1.38, 1.34)
EURO, AFRO, ASIA, INDIA = (0, 0, 1), (0, 1, 0), (1, 0, 0), (0.3, 0.25, 0.45)


def one(name, gender, age, muscle, weight, tall, race, skin, hair, wear, brow="eyebrow001", tint=WHITE, brow_tint=WHITE):
    return dict(name=name, gender=gender, age=age, muscle=muscle, weight=weight, tall=tall, race=race, skin=skin, skin_tint=tint, brow=brow, brow_tint=brow_tint, hair=hair, wear=wear)


PANTS, TEE, JUMPER = "toigo_wool_pants", "toigo_basic_tucked_t-shirt", "toigo_fisherman_sweater"
TOWNSFOLK = [
    one("lena", 0, 0.52, 0.5, 0.48, 1.72, EURO, "young_caucasian_female2", ("long01", FAIR), [("female_casualsuit01", WHITE), ("toigo_flats", grey(0.2, 0.2, 0.2))], "eyebrow003", (0.95, 0.84, 0.77)),
    one("ruth", 0, 0.92, 0.4, 0.62, 1.60, EURO, "old_caucasian_female", ("bob01", SILVER), [("toigo_female_suit", grey(0.42, 0.34, 0.40)), ("toigo_flats", grey(0.15, 0.13, 0.13))], "eyebrow005", (0.96, 0.85, 0.79)),
    one("amara", 0, 0.55, 0.52, 0.52, 1.70, AFRO, "young_african_female", ("afro01", DARK), [("female_casualsuit02", WHITE), ("toigo_ankle_boots_female", grey(0.3, 0.2, 0.13))], "eyebrow004"),
    one("yuki", 0, 0.50, 0.45, 0.42, 1.58, ASIA, "young_asian_female", ("toigo_blunt_bob_with_bangs", DARK), [(JUMPER, grey(0.75, 0.72, 0.70)), (PANTS, grey(0.10, 0.10, 0.11)), ("shoes04", WHITE)], "eyebrow002", (0.95, 0.83, 0.73)),
    one("priya", 0, 0.58, 0.48, 0.55, 1.63, INDIA, "young_asian_female", ("braid01", DARK), [(TEE, grey(0.55, 0.16, 0.14)), (PANTS, grey(0.20, 0.22, 0.28)), ("toigo_ballet_flats", grey(0.2, 0.15, 0.12))], "eyebrow006", (0.66, 0.50, 0.40)),
    one("grace", 0, 0.72, 0.45, 0.66, 1.66, EURO, "middleage_caucasian_female", ("toigo_curled_under_bob", RED), [("toigo_female_double-breasted_suit", grey(0.20, 0.22, 0.27)), ("toigo_ankle_boots_female", grey(0.10, 0.09, 0.09))], "eyebrow007", (0.97, 0.84, 0.77)),
    one("zoe", 0, 0.47, 0.58, 0.45, 1.69, EURO, "young_caucasian_female", ("ponytail01", BROWN), [("female_sportsuit01", WHITE), ("shoes05", WHITE)], "eyebrow008", (0.95, 0.82, 0.72)),
    one("lin", 0, 0.74, 0.44, 0.54, 1.57, ASIA, "middleage_asian_female", ("bob02", DARK), [("toigo_female_suit_2", grey(0.55, 0.50, 0.42)), ("toigo_flats", grey(0.2, 0.2, 0.2))], "eyebrow002", (0.94, 0.82, 0.72)),
    one("noor", 0, 0.62, 0.45, 0.58, 1.65, INDIA, "middleage_asian_female", ("long01", DARK), [(JUMPER, grey(0.20, 0.30, 0.38)), (PANTS, grey(0.45, 0.40, 0.33)), ("toigo_ankle_boots_female", grey(0.3, 0.2, 0.13))], "eyebrow009", (0.70, 0.55, 0.45)),
    one("jack", 1, 0.50, 0.58, 0.46, 1.85, EURO, "young_caucasian_male2", ("short02", FAIR), [("male_casualsuit02", WHITE), ("shoes05", WHITE)], "eyebrow010"),
    one("omar", 1, 0.62, 0.55, 0.62, 1.78, INDIA, "middleage_caucasian_male", ("short01", DARK), [("male_casualsuit03", WHITE), ("shoes02", WHITE)], "eyebrow011", (0.72, 0.58, 0.48)),
    one("wei", 1, 0.54, 0.50, 0.46, 1.73, ASIA, "young_asian_male", ("short03", DARK), [("male_casualsuit04", WHITE), ("shoes04", WHITE)], "eyebrow012"),
    one("pete", 1, 0.78, 0.5, 0.70, 1.77, EURO, "middleage_caucasian_male", ("short03", BROWN), [("male_worksuit01", WHITE), ("toigo_ankle_boots_male", grey(0.35, 0.25, 0.15))], "eyebrow009"),
    one("sam", 1, 0.52, 0.54, 0.44, 1.79, AFRO, "young_african_male", ("short04", DARK), [("male_casualsuit06", WHITE), ("shoes06", WHITE)], "eyebrow010", (1.0, 0.95, 0.92)),
    one("henry", 1, 0.70, 0.5, 0.55, 1.82, EURO, "middleage_caucasian_male", ("short04", BROWN), [("toigo_male_suit_3", grey(0.16, 0.18, 0.24)), ("shoes03", WHITE)], "eyebrow003"),
    one("arjun", 1, 0.57, 0.5, 0.50, 1.76, INDIA, "young_asian_male", ("short02", DARK), [("toigo_male_double-breasted_suit", grey(0.30, 0.29, 0.28)), ("shoes01", WHITE)], "eyebrow010", (0.64, 0.50, 0.41)),
    one("bill", 1, 0.95, 0.42, 0.56, 1.70, EURO, "old_caucasian_male", ("short01", SILVER), [("male_elegantsuit01", WHITE), ("shoes02", WHITE)], "eyebrow005"),
    one("hao", 1, 0.90, 0.42, 0.50, 1.66, ASIA, "old_asian_male", ("short03", SILVER), [(JUMPER, grey(0.33, 0.27, 0.22)), (PANTS, grey(0.14, 0.15, 0.17)), ("shoes04", WHITE)], "eyebrow005"),
]

if __name__ == "__main__":
    workshop = os.path.join(os.path.dirname(os.path.abspath(__file__)), "../../../../scripts/people")
    folk = types.ModuleType("folk")
    folk.FOLK = TOWNSFOLK
    sys.modules["folk"] = folk  # people.py asks for its own list by this name
    sys.path.insert(0, workshop)
    runpy.run_path(os.path.join(workshop, "people.py"), run_name="__main__")
