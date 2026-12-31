"""Who they are: body, age, skin, hair and clothes of each, the outermost piece first. What is named is a folder of MakeHuman's asset packs.

`tall`: metres without shoes. `race`: shares of asian, african, caucasian, as MakeHuman calls them. `tint`: what a picture's colours are multiplied by;
three numbers, or ("grey", three numbers), which takes the picture's own colours out first."""

WHITE, BLACK = (1, 1, 1), ("grey", (0.10, 0.10, 0.11))

FOLK = [
    dict(name="anna", gender=0.0, age=0.56, muscle=0.5, weight=0.5, tall=1.67, race=(0, 0, 1), skin="young_caucasian_female", skin_tint=(0.93, 0.80, 0.72), brow="eyebrow001",
         hair=("ponytail01", WHITE), wear=[("toigo_fisherman_sweater", ("grey", (0.62, 0.55, 0.42))), ("toigo_wool_pants", ("grey", (0.16, 0.19, 0.27))), ("toigo_ankle_boots_female", ("grey", (0.20, 0.12, 0.07)))]),
    dict(name="tom", gender=1.0, age=0.60, muscle=0.56, weight=0.52, tall=1.81, race=(0, 0, 1), skin="young_caucasian_male", brow="eyebrow009",
         hair=("short02", WHITE), wear=[("male_casualsuit05", WHITE), ("shoes01", WHITE)]),
    dict(name="kofi", gender=1.0, age=0.55, muscle=0.6, weight=0.5, tall=1.83, race=(0, 1, 0), skin="young_african_male", brow="eyebrow010",
         hair=("short01", BLACK), wear=[("namuhekam_male_polo_shirt", ("grey", (0.95, 0.93, 0.88))), ("cortu_cargo_pants", ("grey", (1.5, 1.2, 0.8))), ("shoes05", WHITE)]),
    dict(name="mei", gender=0.0, age=0.54, muscle=0.48, weight=0.46, tall=1.62, race=(1, 0, 0), skin="young_asian_female", skin_tint=(0.90, 0.76, 0.64), brow="eyebrow002",
         hair=("toigo_inverted_bob_with_bangs", WHITE), wear=[("female_elegantsuit01", WHITE), ("cortu_t-bar", WHITE)]),
    dict(name="ravi", gender=1.0, age=0.68, muscle=0.5, weight=0.58, tall=1.74, race=(0.3, 0.25, 0.45), skin="middleage_asian_male", skin_tint=(0.62, 0.50, 0.42), brow="eyebrow010",
         hair=("short04", WHITE), wear=[("male_casualsuit01", WHITE), ("shoes03", WHITE)]),
    dict(name="john", gender=1.0, age=0.93, muscle=0.42, weight=0.6, tall=1.73, race=(0, 0, 1), skin="old_caucasian_male", brow="eyebrow009", brow_tint=("grey", (3.0, 3.0, 2.9)),
         hair=("short04", ("grey", (3.2, 3.2, 3.1))), wear=[("toigo_fisherman_sweater", ("grey", (0.13, 0.22, 0.17))), ("toigo_wool_pants", ("grey", (0.62, 0.52, 0.38))), ("shoes04", WHITE)]),
]
