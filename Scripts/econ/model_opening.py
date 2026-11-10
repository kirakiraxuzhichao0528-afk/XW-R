"""
Opening and long-clock model (2026-11-07, C0-20). One turn is one year; the barrier holds about 1000 years.

User design: on turn 1 the protagonist holds one city and each Old One's founder settles nearby.
Whenever a city's food fills, Adam bears one adult with no faith; once the first child is born, Adam stops.
This only calculates; it changes no game data.

What it mirrors (read from the data, 2026-11-06):
  - Params.csv CityGrowth: food to grow = 15 + 1.5 * (pop - 1) ^ 1.5; everyone eats 1 food per turn.
  - Buildings.csv Palace: 8 food, housing 9; a city center gives housing 12, so the cap is 21.
  - TerrainYields.csv: grassland 4 food, plains 3 food. The first ring has 6 tiles; beyond it `outer` is lower.
  - Bonds: Lust gains 15 * greed a year, decays 20% a year.
  - Reason: 30% of a believer's capacity goes to the god at death (Reason.SoulToGodShare).

What it does NOT know: who actually pairs up, culture border growth, monsters, starvation,
ranks holding more reason, items. All food and growth numbers were tuned for 4 turns a year and are
kept here only to show the shape: per-turn yields will be rescaled when the clock changes.

Usage: py -3 Scripts/econ/model_opening.py
"""

CIVS = 7            # 6 Old Ones plus the protagonist (user 2026-11-06: two gods removed; which two is open)
PALACE_FOOD = 8
HOUSING = 21
INNER_TILES = 6
LUST_LINE = 30      # Romance.ChildLustLine, placeholder


def food_to_grow(pop):
    return 15 + 1.5 * (pop - 1) ** 1.5


def lust_after(years, greed=1.0):
    value = 0.0
    for _ in range(years):
        value = value * 0.8 + 15 * greed
    return value


def run(turns, inner, outer, ruler_works, delay=0, start=1):
    """Return the population of one capital at the end of each turn."""
    pop, store, out = start, 0.0, []
    for turn in range(1, turns + 1):
        if turn > delay:
            workers = pop if ruler_works else pop - 1
            tiles = [inner] * min(workers, INNER_TILES) + [outer] * max(0, workers - INNER_TILES)
            store += PALACE_FOOD + sum(tiles) - pop
            if pop < HOUSING and store >= food_to_grow(pop):
                store -= food_to_grow(pop)
                pop += 1
        out.append(pop)
    return out


def years_to_line(total, people, avg=717.0, life=60.0, share=0.3, foreign=0.5, line=500000.0):
    """Years until the tree falls to the line with a steady population; returns (flow per year, years)."""
    free = total - people * avg - line
    flow = people / life * avg * share * foreign
    return flow, free / flow


def total_for(years, people, avg=717.0, life=60.0, share=0.3, foreign=0.5, line=500000.0):
    return people * avg + line + people / life * avg * share * foreign * years


if __name__ == "__main__":
    turns = [1, 2, 3, 4, 6, 8, 10, 15, 20, 30]
    print("One turn = one year. Population at the end of turn N (old per-turn food numbers)")
    capital = run(30, 3, 2, False, 0, 2)
    founder = run(30, 3, 2, True, 2, 1)
    print(f"{'turn':>5s}{'capital':>9s}{'founder city':>14s}{'world':>7s}{'Adam bore':>11s}")
    for t in turns:
        cap, fnd = capital[t - 1], founder[t - 1]
        world = cap + (CIVS - 1) * fnd
        print(f"{t:5d}{cap:9d}{fnd:14d}{world:7d}{world - CIVS:11d}")

    print()
    print(f"Lust of one attracted same-city pair by year; a child needs both at {LUST_LINE}")
    print(f"{'greed':>6s}" + "".join(f"{'Y' + str(y):>6s}" for y in range(1, 7)))
    for greed in (0.7, 1.0, 1.3):
        print(f"{greed:6.1f}" + "".join(f"{lust_after(y, greed):6.1f}" for y in range(1, 7)))

    print()
    print("Reason budget with a steady population (avg capacity 717, life 60, 30% to gods, half believe others)")
    print(f"{'people':>7s}{'total':>10s}{'to gods/yr':>12s}{'years to line':>19s}{'each old one to line':>21s}")
    for people, total in ((700, 1010000), (1000, 1010000), (1300, 1010000), (700, 2000000), (1000, 2000000), (1000, 3000000)):
        flow, yrs = years_to_line(total, people)
        print(f"{people:7d}{total:10d}{flow:12.0f}{yrs:19.0f}{500000.0 / (flow / 6):21.0f}")
    print()
    print("Total needed to last 1000 years")
    for people in (700, 1000, 1300):
        print(f"  {people} people: {total_for(1000, people):.0f}; at 10% to gods instead of 30%: {total_for(1000, people, share=0.1):.0f}")
