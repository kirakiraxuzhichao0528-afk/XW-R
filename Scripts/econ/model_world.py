# -*- coding: utf-8 -*-
"""
World model, person by person (2026-11-07, C0-20). One turn is one year.

Built from the world-construction decisions (DevDocs/5-Flow/Plans/方案草稿/世界模拟/世界构造.md,
sections 4 to 15, and the content files next to it). It only calculates; it changes no game data.
Every number marked PLACEHOLDER is a guess to be calibrated; the rest is read from the data or the docs.

Six steps, all in one run (user chose "all at once"):
  M1 people and reason      M2 faith, leaves, promotion      M3 Old Ones and quasi-gods
  M4 money and divinity     M5 war and outer gods            M6 performance

Usage:
  py -3 Scripts/econ/model_world.py                 20 seeds, base and effort, prints a report
  py -3 Scripts/econ/model_world.py --seeds 5 --years 1300
"""
import argparse
import math
import random
import statistics
from multiprocessing import Pool

# ---------------------------------------------------------------- map and cities
LAND_TILES = 2080            # 80 x 52 = 4160 tiles; user 2026-11-07: the map will be retuned to about 50% sea (now about 70%)
COVER_TARGET = 0.5           # user 2026-11-07: late cities cover about half the land, sea excluded
TERRITORY_START = 7          # a new city owns 1 ring
TERRITORY_MAX = 30           # grows by culture toward the 3-ring work range (37), minus water and peaks
TERRITORY_PER_YEAR = 0.15    # PLACEHOLDER
HOUSING_BASE = 12            # Params CityGrowth: city center housing 12
HOUSING_GROWTH = 0.12        # PLACEHOLDER: granary, improvements, lines; about +18 over 150 years
HOUSING_CAP = 30             # user: a city twenty or thirty people
CAPITAL_EXTRA = 6            # capital about 30 (palace)
SETTLE_GAP = 8               # PLACEHOLDER: years between new cities of one civ
SETTLERS = 5

# ---------------------------------------------------------------- people
ADULT = 12                   # works from 12
LOVE_AGE = 18                # romance and birth from 18 (hard floor)
MOTHER_MAX = 45              # Params Family.FertileMotherMax
BIRTH_P = 0.16               # PLACEHOLDER: chance a fertile woman in a city with room bears a child this year
ADAM_PER_CITY = 2            # PLACEHOLDER: adults Adam bears per city per year until the first child
REASON_MEDIAN = 700          # 2.0: spindle distribution, median 700
LIFESPAN = [60, 160, 300, 600, 2000, None]   # Sequences.csv: mortal, believer, priest, bishop, angel, quasi
MORTAL_VARIANCE = 50         # Params Aging.MortalVariance (two-uniform average)

# ---------------------------------------------------------------- reason
REASON_TOTAL = 2_000_000     # Params Reason.Total (tuning group 2, user 2026-11-13: game shortened to about 600 years; was 3.3M)
SANITY_LINE = 100_000        # Params Reason.SanityLine (2026-11-15 Q55: 150k -> 100k; tuning group 2 had 150k)
SOUL_TO_GOD = 0.5            # Params Reason.SoulToGodShare (tuning group 2, 2026-11-13; was 0.3)
TIER_REASON = [10, 20, 40, 80, 160, 320]     # Params Promotion.TierStoredReason
TIERS_BY_DIFF = [            # AppeasementTiers.csv: weights of the six grades by difficulty 1..4
    [100, 40, 8, 0, 0, 0],
    [60, 60, 25, 6, 0, 0],
    [30, 50, 40, 15, 4, 1],
    [10, 30, 40, 30, 12, 4],
]

# ---------------------------------------------------------------- faith and promotion
FAITH_LINE = 40
FAITH_SPREAD = 12.0          # bonds: people around you, about 12 a year at full share
FAITH_PREACH = 4.0           # PLACEHOLDER: extra a year once preaching is unlocked
NEED_GRADE = [0, 1, 2, 3, 5] # to believer: common; priest: fine; bishop: flawless; angel: perfect; quasi: mythic (user 11-07)
QUOTA = [None, None, 27, 9, 3, 1]   # Sequences.csv Quota per path (priest 27, bishop 9, angel 3, quasi 1)
SERVE_YEARS = 3              # PLACEHOLDER: priest needs serving at a shrine (was 10 turns)
P_GAZE = 0.01                # PLACEHOLDER: a priest gets gazed this year (the gaze chain: deeds the god loves)
RESEARCH_GROWTH_YEARS = 1e9  # tuning 11-13: research per person grows (1 + year / this); the game's big civs finish the tree by ~300 (a4v)
GAZE_DEAD = 0                # tuning group 1 A4: civs 1..K whose god has no working gaze route (g1f: Cthulhu, Hastur, Ithaqua gaze almost nobody)
WONDER_GAP = 60              # PLACEHOLDER: years between a civ's wonders after the angel fruit (WONDER_MODE 'gap' only)
WONDER_BUILD_YEARS = 5       # a wonder built on demand takes about this many years (cost 180-450, a big city ~100 production a year)
LEAF_SITES = 12              # Params Exploration.LeafPerYear (tuning group 1, 2026-11-12)
PIECES = 2                   # Params FallenLeaf.AppeasementsPerSite
CALL_LEAF_P = 0.5            # PLACEHOLDER: summoning altar calls one site a year once a civ has bishops
RESEARCH_PER_POP = 1.0       # PLACEHOLDER
ERA_ENTRY = 3                # Params Era.EntryCount: bishops and above in the world for the classical era
FRUIT_COST = [42, 1050, 8400, 32200, 88270]   # cumulative research for fruits believer..quasi; tuning group 1 (2026-11-12): old x 0.7; quasi-only 15 stars x 0.7 again (2026-11-15 Q40: 79100 -> 55370)
STEAM_RESEARCH = 9000        # PLACEHOLDER: research where the steam trunk starts (for wonder and gear timing only)
GEAR_SHARE = 0.9             # PLACEHOLDER: share of legendary and mythic leaves the civ spends on mythic gear instead
EFFORT_RESEARCH = 1.3        # PLACEHOLDER: the player's help to the Old Ones' civs (teaching stars, aid) as a research multiplier

# ---------------------------------------------------------------- money and divinity (rough, M4)
GOLD_PER_POP = 9.5           # b10a (2026-11-10, years 600-1000): city gold 6635 a year / about 700 people
GOLD_SCALE = 1.25             # user 11-11 chose 甲: city gold output x about 1.2 so full salaries fit the treasury (final value from this model)
DIV_PER_POP = 7.3            # b10a: city divinity 5110 a year / about 700 people (was 1.5, user 11-07)
TAX_SHARE = 0.2              # cities hand 20% to the treasury
WAGE = 0.37                  # Revenue.CitizenWage, now paid by the city
OFFICIALS_BY_STAGE = [2, 6, 8, 15, 27, 30, 37, 41]   # D7-2b model: officials as institutions open
SALARY_GOLD = 16.0           # D7-2b table per year (one turn = one year, B0 x4): 8 ~ 28, average about 16; user 11-11: no multiplier
SALARY_DIV = SALARY_GOLD * 0.4   # divinity salary = gold x 0.4 (D7-2b; user 11-11)
CAPITAL_GOLD_SHARE = 0.12    # b10a (years 600-1000): a 12-city civ's capital makes about 1/8 of its gold
CAPITAL_MAINT = 100          # b10a: capital maintenance a year, paid by the treasury (the capital's purse is the treasury)
CONDENSE = [0, 0.75, 3, 6, 6, 6]   # rank divinity condensing a year (old per-turn numbers, kept as a shape)

# ---------------------------------------------------------------- war and outer gods (rough, M5)
MEET_AFTER_CITIES = 2
P_WAR = 0.004                # PLACEHOLDER base chance a met pair starts a war this year
WAR_DEATH = 0.02             # adults lost a war year
NYAR_GAP = (15, 30)           # years between possessions
INNER_BARRIER_YEAR = 600     # Params Reason.InnerBarrierLiftYear (tuning group 2, 2026-11-13; was 1000)
OUTER_GAP = 25               # PLACEHOLDER years between outer gods
OUTER_GODS = 6
OUTER_STRENGTH = 5.0         # PLACEHOLDER, in "angels"
QUASI_STRENGTH = 4.0         # PLACEHOLDER, a quasi-god counts as this many angels

GAZE_DEEP = 0                # game (Sequence.cpp TickGodPick): an elder god picks its most-gazed angel at once; was 150 here
# ---- condition chain to angels / quasi-gods / the gods era (tuning 2026-11-13: user asked for the chain before more code)
ANGEL_REASON = 1500          # Sequences.csv Angel DivinityThreshold: reason capacity + the 2 perfect leaves' stored reason must reach it
BISHOP_REASON = 800          # Sequences.csv Bishop
ANGEL_DIV_YEARS = 20         # held divinity 800 -> 1500 while a bishop: serve 12 + gaze gift 20 + aura ~3 a year (Params DivinityFlow)
WONDER_MODE = 'status'       # status: wonders come at WONDER_RATE into a random city, at most WONDER_CAP a civ (a4v/awg)
                             # build: plus 'build one in the bishop's city' (Rules.cpp OrderWonderForAngel), only while the path has < 3
                             # move: the bishop who only lacks a wonder moves to the civ's city with a free one
WONDER_RATE = 0.007          # awg: about 1.4 wonders a big civ by year 300 (wonder stars from ~year 100)
WONDER_FROM = 100
WONDER_CAP = 2               # awh: years 300-500 almost none more (the path's last one rarely fits a bishop's city)
ADAM_MODE = 'never'          # never: nobody clears Adam's site in the long runs (coverage AdamFreed never); angels: the old model rule
NYAR_BLOCK = 0.6             # PLACEHOLDER: a possession aimed at the next quasi-god succeeds (the angel is killed or ruined)
NYAR_BLOCK_EFFORT = 0.25     # the player watches (omniscience, the Embroidered Guard) and foils most of them
WAR_ANGEL_DEATH = 0.01       # PLACEHOLDER: an angel of a civ at war dies this year
OLD_ONES = 6                 # civ 1..6 believe one Old One each; civ 0 is Yog (the protagonist's)


class Person:
    __slots__ = ('civ', 'city', 'age', 'female', 'life', 'reason', 'bound', 'faith', 'rank', 'serve', 'gazed', 'alive', 'gaze_year', 'rank_year')

    def __init__(self, civ, city, age, female, life, reason, faith):
        self.civ = civ
        self.city = city
        self.age = age
        self.female = female
        self.life = life
        self.reason = reason
        self.bound = 0.0
        self.faith = faith
        self.rank = 0
        self.serve = 0
        self.gazed = False
        self.alive = True
        self.gaze_year = None
        self.rank_year = None


class City:
    __slots__ = ('civ', 'founded', 'capital', 'people', 'territory')

    def __init__(self, civ, founded, capital):
        self.civ = civ
        self.founded = founded
        self.capital = capital
        self.people = []
        self.territory = TERRITORY_START

    def housing(self, year):
        cap = min(HOUSING_CAP, HOUSING_BASE + HOUSING_GROWTH * (year - self.founded))
        return cap + (CAPITAL_EXTRA if self.capital else 0)


def mortal_life(rng):
    return max(14, int((rng.uniform(60 - MORTAL_VARIANCE, 60 + MORTAL_VARIANCE) + rng.uniform(60 - MORTAL_VARIANCE, 60 + MORTAL_VARIANCE)) / 2))


def innate_reason(rng):
    # spindle around the median
    return REASON_MEDIAN * (0.55 + 0.3 * sum(rng.random() for _ in range(3)))


def grade_of(rng, diff):
    w = TIERS_BY_DIFF[diff - 1]
    x = rng.random() * sum(w)
    for g, v in enumerate(w):
        x -= v
        if x < 0:
            return g
    return 5


def simulate(seed, years=1300, effort=False, leaf_sites=LEAF_SITES, reason_total=REASON_TOTAL, p_gaze=P_GAZE):
    rng = random.Random(seed)
    civs = list(range(OLD_ONES + 1))
    near = [rng.random() for _ in civs]                  # how close each civ sits to the tree (0 far, 1 near)
    budget_cities = max(2, int(COVER_TARGET * LAND_TILES / len(civs) / (0.75 * TERRITORY_MAX)))
    cities = []
    people = []
    pool = float(reason_total)
    god_reason = [0.0] * (OLD_ONES + 1)                  # index by civ; civ 0 = Yog, the pool itself
    elder = [False] * (OLD_ONES + 1)
    research = [0.0] * len(civs)
    fruits = [0] * len(civs)
    stock = [[0] * 6 for _ in civs]
    wonders = [0] * len(civs)
    wonder_next = [None] * len(civs)
    wonder_cities = [[] for _ in civs]       # one entry per wonder: the city it stands in; an angel binds one
    fruit_year = [[None] * 5 for _ in civs]
    last_settle = [-99] * len(civs)
    adam_on = True
    min_pool = (pool, 0)
    events = {'classical': None, 'steam': None, 'gods': None, 'first_believer': None, 'first_priest': None,
              'first_bishop': None, 'first_angel': None, 'first_quasi': None, 'adam_freed': None, 'unsealed': None, 'wonders_300': None, 'wonders_500': None,
              'woke': None, 'woke_cause': None, 'elders_1000': None, 'nyar_blocks': None}
    rank_count = [[0] * 6 for _ in civs]
    peak = (0, 0)
    met = set()
    hatred = {}
    wars_started = [0] * len(civs)
    at_war = {}
    nyar_next = rng.randint(*NYAR_GAP) + 50
    stats = {'gold_ratio': [], 'div_ratio': [], 'treasury_ratio': [], 'cover': 0.0}
    outer_on_earth = 0
    outer_arrived = 0
    old_ones_down = 0
    leaves_eaten_reason = 0.0

    def new_person(civ, city, age, female, faith):
        nonlocal pool
        r = min(innate_reason(rng), max(0.0, pool))
        pool -= r
        p = Person(civ, city, age, female, mortal_life(rng), r, faith)
        people.append(p)
        city.people.append(p)
        return p

    def kill(p, year):
        nonlocal pool
        if not p.alive:
            return
        p.alive = False
        total = p.reason + p.bound
        if p.civ != 0 and p.faith >= FAITH_LINE:
            god_reason[p.civ] += total * SOUL_TO_GOD
            pool += total * (1 - SOUL_TO_GOD)
        else:
            pool += total                                  # Yog believers and the faithless go back to the tree
        rank_count[p.civ][p.rank] -= 1
        if p in p.city.people:
            p.city.people.remove(p)

    # year 0: protagonist's capital and six founders (each Old One's founder believes deeply)
    for c in civs:
        city = City(c, 0, True)
        cities.append(city)
        p = new_person(c, city, 30, rng.random() < 0.5, 100.0 if c != 0 else 100.0)
        rank_count[c][0] += 1
    # the protagonist himself is not modelled as a person (ageless, outside the counts)

    for year in range(1, years + 1):
        # ---- cities grow territory; Adam bears until the first child
        for city in cities:
            city.territory = min(TERRITORY_MAX, city.territory + TERRITORY_PER_YEAR)
        births_this_year = 0
        for city in cities:
            alive = city.people
            room = int(city.housing(year)) - len(alive)
            if room <= 0:
                continue
            women = [p for p in alive if p.female and LOVE_AGE <= p.age <= MOTHER_MAX]
            men = any((not p.female) and p.age >= LOVE_AGE for p in alive)
            if women and men:
                n = sum(1 for _ in women if rng.random() < BIRTH_P)
                for _ in range(min(n, room)):
                    mother = rng.choice(women)
                    ch = new_person(city.civ, city, 0, rng.random() < 0.5, mother.faith * 0.5)
                    rank_count[city.civ][0] += 1
                    births_this_year += 1
            if adam_on:
                for _ in range(min(ADAM_PER_CITY, room)):
                    q = new_person(city.civ, city, rng.randint(18, 24), rng.random() < 0.5, 0.0)
                    rank_count[city.civ][0] += 1
        if adam_on and births_this_year > 0:
            adam_on = False

        # ---- aging and death
        for p in people:
            if not p.alive:
                continue
            p.age += 1
            if p.life is not None and p.age >= p.life:
                kill(p, year)
        if year % 20 == 0:
            people[:] = [p for p in people if p.alive]

        # ---- moving and new cities (a city full: young adults move to a civ city with room, else found one)
        by_civ = {c: [x for x in cities if x.civ == c] for c in civs}
        for c in civs:
            mine = by_civ[c]
            full = [x for x in mine if len(x.people) >= int(x.housing(year))]
            if not full:
                continue
            roomy = [x for x in mine if len(x.people) < int(x.housing(year)) - 2]
            if roomy:
                src = full[0]
                movers = [p for p in src.people if 18 <= p.age <= 35][:2]
                dst = roomy[0]
                for p in movers:
                    src.people.remove(p)
                    dst.people.append(p)
                    p.city = dst
            elif len(mine) < budget_cities and year - last_settle[c] >= SETTLE_GAP:
                src = full[0]
                movers = [p for p in src.people if 18 <= p.age <= 40][:SETTLERS]
                if len(movers) >= 3:
                    nc = City(c, year, False)
                    cities.append(nc)
                    for p in movers:
                        src.people.remove(p)
                        nc.people.append(p)
                        p.city = nc
                    last_settle[c] = year

        # ---- faith: people around you, preaching
        for city in cities:
            alive = city.people
            if not alive:
                continue
            share = sum(1 for p in alive if p.faith >= FAITH_LINE) / len(alive)
            preach = FAITH_PREACH if fruits[city.civ] >= 1 else 0.0
            for p in alive:
                if p.age >= ADULT:
                    p.faith = min(100.0, p.faith + FAITH_SPREAD * share * (1 - p.faith / 100) + preach * (1 - p.faith / 100))

        # ---- research and fruits
        alive_by_civ = [0] * len(civs)
        for city in cities:
            alive_by_civ[city.civ] += len(city.people)
        for c in civs:
            research[c] += alive_by_civ[c] * RESEARCH_PER_POP * (1.0 + year / RESEARCH_GROWTH_YEARS) * (EFFORT_RESEARCH if (effort and c != 0) else 1.0)
            while fruits[c] < len(FRUIT_COST) and research[c] >= FRUIT_COST[fruits[c]]:
                fruit_year[c][fruits[c]] = year
                fruits[c] += 1
                if fruits[c] == 4:
                    wonder_next[c] = year + WONDER_GAP // 2
        for c in civs:
            if WONDER_MODE in ('status', 'build', 'move'):
                if year >= WONDER_FROM and wonders[c] < WONDER_CAP and by_civ[c] and rng.random() < WONDER_RATE:
                    wonders[c] += 1
                    wonder_cities[c].append(rng.choice(by_civ[c]))
            elif wonder_next[c] is not None and year >= wonder_next[c] and wonders[c] < 3:
                wonders[c] += 1
                wonder_cities[c].append(by_civ[c][0] if by_civ[c] else None)
                wonder_next[c] = year + WONDER_GAP
        if year == 300:
            events['wonders_300'] = sum(wonders)
        if year == 500:
            events['wonders_500'] = sum(wonders)

        # ---- leaves: fixed sites a year, shared by civs that can scout (believer fruit); summoning altar later
        scouts = [c for c in civs if fruits[c] >= 1]
        if scouts:
            weights = [len(by_civ[c]) for c in scouts]
            for _ in range(leaf_sites):
                c = rng.choices(scouts, weights=weights)[0]
                diff = 1 + min(3, int(near[c] * 3 + rng.random() * 1.5))
                for _ in range(PIECES + (1 if fruits[c] >= 4 else 0)):
                    g = grade_of(rng, diff)
                    if pool > TIER_REASON[g]:
                        pool -= TIER_REASON[g]
                        if g >= 4 and rng.random() < GEAR_SHARE:
                            continue          # made into mythic gear: the reason stays bound in the item
                        stock[c][g] += 1
            for c in civs:
                if fruits[c] >= 3 and rank_count[c][3] > 0 and rng.random() < CALL_LEAF_P:
                    diff = 2 + min(2, int(near[c] * 2.5))
                    for _ in range(PIECES):
                        g = grade_of(rng, diff)
                        if pool > TIER_REASON[g]:
                            pool -= TIER_REASON[g]
                            stock[c][g] += 1
        if effort:
            # the player funnels Yog's leaves to the Old Ones' civs (gifts) and keeps gaze flowing there
            for g in range(6):
                give = stock[0][g] // 2
                if give:
                    stock[0][g] -= give
                    for _ in range(give):
                        stock[rng.randint(1, OLD_ONES)][g] += 1

        # ---- serving and gaze
        for city in cities:
            c = city.civ
            if fruits[c] >= 2:
                slots = 1 + (1 if fruits[c] >= 3 else 0)
                servants = sorted([p for p in city.people if p.rank == 1], key=lambda q: -q.serve)[:slots]
                for p in servants:
                    p.serve += 1
            if fruits[c] >= 3 and not (1 <= c <= GAZE_DEAD):
                pg = p_gaze * (1.5 if (effort and c != 0) else 1.0)
                for p in city.people:
                    if p.rank == 2 and not p.gazed and rng.random() < pg:
                        p.gazed = True
                        p.gaze_year = year

        # ---- promotion: at most one person per civ per year; highest step first
        world_rank = [sum(rank_count[c][r] for c in civs) for r in range(6)]
        path_rank = rank_count                               # per path == per civ here (main god = civ god)

        def take(c, need):
            for g in range(need, 6):
                if stock[c][g] >= 2:
                    stock[c][g] -= 2
                    return TIER_REASON[g] * 2
            return None

        for c in civs:
            alive_people = [p for city in by_civ[c] for p in city.people]
            done = False
            for step in (4, 3, 2, 1, 0):                      # from rank `step` to step+1
                if done:
                    break
                if fruits[c] < step + 1:
                    continue
                quota = QUOTA[step + 1]
                if quota is not None and path_rank[c][step + 1] >= quota:
                    continue
                if step == 4:
                    if c == 0 or elder[c]:   # the game does not need the god to be past the sanity line to pick and contain (2026-11-15 Q54)
                        continue
                cands = [p for p in alive_people if p.rank == step and p.age >= ADULT]
                if step == 2:
                    cands = [p for p in cands if p.reason + p.bound + TIER_REASON[2] * 2 >= BISHOP_REASON]
                if step == 3:
                    cands = [p for p in cands if p.reason + p.bound + TIER_REASON[3] * 2 >= ANGEL_REASON and p.rank_year is not None and year - p.rank_year >= ANGEL_DIV_YEARS]
                    bound_angels = path_rank[c][4] + path_rank[c][5]
                    free_cities = wonder_cities[c][bound_angels:] if WONDER_MODE in ('status', 'build', 'move') else ([None] if wonders[c] > path_rank[c][4] else [])
                    if WONDER_MODE in ('status', 'build'):
                        here = [p for p in cands if p.city in free_cities]
                        if not here and cands and WONDER_MODE == 'build' and wonders[c] < 3:
                            if rng.random() < 1.0 / WONDER_BUILD_YEARS:   # a few years of production in the bishop's city
                                wonders[c] += 1
                                wonder_cities[c].append(cands[0].city)
                            here = []
                        cands = here
                    elif WONDER_MODE == 'move':
                        if not free_cities:
                            cands = []
                    elif not free_cities:
                        cands = []
                if step == 0:
                    cands = [p for p in cands if p.faith >= FAITH_LINE]
                if step == 1:
                    cands = [p for p in cands if p.serve >= SERVE_YEARS]
                if step == 2:
                    cands = [p for p in cands if p.gazed]
                if step == 4:
                    cands = [p for p in cands if p.gaze_year is not None and year - p.gaze_year >= GAZE_DEEP]
                    cands = sorted(cands, key=lambda q: q.gaze_year)[:1]
                if not cands:
                    continue
                cost = take(c, NEED_GRADE[step])
                if cost is None:
                    continue
                p = max(cands, key=lambda q: q.reason + q.bound)
                p.bound += cost
                rank_count[c][step] -= 1
                rank_count[c][step + 1] += 1
                p.rank = step + 1
                p.rank_year = year
                new_life = LIFESPAN[step + 1]
                p.life = None if new_life is None else max(p.life or 0, new_life)
                if step == 4:
                    elder[c] = True                           # Old One differentiates as the angel contains the trait
                done = True
                key = ['first_believer', 'first_priest', 'first_bishop', 'first_angel', 'first_quasi'][step]
                if events[key] is None:
                    events[key] = year

        # ---- eras, Adam, the seal
        world_rank = [sum(rank_count[c][r] for c in civs) for r in range(6)]
        if events['classical'] is None and world_rank[3] + world_rank[4] + world_rank[5] >= ERA_ENTRY:
            events['classical'] = year
        if events['steam'] is None and world_rank[4] + world_rank[5] >= 3:
            events['steam'] = year
        if ADAM_MODE == 'angels' and events['adam_freed'] is None and rank_count[0][4] >= 2:
            events['adam_freed'] = year
        foreign_quasi = sum(rank_count[c][5] for c in civs if c != 0)
        if events['unsealed'] is None and events['adam_freed'] and foreign_quasi >= 1:
            events['unsealed'] = year
        # game (Era.cpp CountLiveQuasiGods): the protagonist counts once unsealed (Adam freed + another civ's quasi-god), Adam once freed
        if events['gods'] is None and foreign_quasi + (1 if events['unsealed'] else 0) + (1 if events['adam_freed'] else 0) >= 3:
            events['gods'] = year

        # ---- war (rough) and Nyarlathotep
        for a in civs:
            for b in civs:
                if a < b and (a, b) not in met and len(by_civ[a]) >= MEET_AFTER_CITIES and len(by_civ[b]) >= MEET_AFTER_CITIES:
                    if rng.random() < 0.05:
                        met.add((a, b))
                        hatred[(a, b)] = rng.random() * 2
        if met:
            for pair in list(met):
                if pair in at_war:
                    at_war[pair] -= 1
                    if at_war[pair] <= 0:
                        del at_war[pair]
                    continue
                grab = 1.5 if events['classical'] else 1.0
                if rng.random() < P_WAR * (1 + hatred[pair]) * grab:
                    at_war[pair] = rng.randint(1, 4)
                    wars_started[pair[0]] += 1
                    wars_started[pair[1]] += 1
            if year >= nyar_next and rng.random() < 0.5:
                targets = [p for c in range(1, OLD_ONES + 1) if not elder[c] and god_reason[c] >= SANITY_LINE
                           for city in by_civ[c] for p in city.people if p.rank == 4]
                if targets:
                    victim = min(targets, key=lambda q: q.gaze_year if q.gaze_year is not None else 10 ** 9)
                    if rng.random() < (NYAR_BLOCK_EFFORT if effort else NYAR_BLOCK):
                        kill(victim, year)
                        events['nyar_blocks'] = (events.get('nyar_blocks') or 0) + 1
                    nyar_next = year + rng.randint(*NYAR_GAP)
            if year >= nyar_next:
                pair = rng.choice(sorted(met))
                if pair not in at_war:
                    at_war[pair] = rng.randint(1, 4)
                    wars_started[pair[0]] += 1
                    wars_started[pair[1]] += 1
                nyar_next = year + rng.randint(*NYAR_GAP)
            for (a, b) in at_war:
                for c in (a, b):
                    adults = [p for city in by_civ[c] for p in city.people if p.age >= LOVE_AGE and p.rank == 0]
                    for p in rng.sample(adults, int(len(adults) * WAR_DEATH)):
                        kill(p, year)
                    for p in [q for city in by_civ[c] for q in city.people if q.rank == 4]:
                        if rng.random() < WAR_ANGEL_DEATH:
                            kill(p, year)

        # ---- money and divinity (rough ratios: spending / production)
        if year % 10 == 0:
            for c in civs:
                pop = alive_by_civ[c]
                if pop == 0:
                    continue
                stage = min(len(OFFICIALS_BY_STAGE) - 1, int(research[c] / 3000))
                officials = min(OFFICIALS_BY_STAGE[stage], max(1, pop // 6))
                gold_out = pop * WAGE + officials * SALARY_GOLD
                gold_in = pop * GOLD_PER_POP * GOLD_SCALE
                div_out = officials * SALARY_DIV + sum(rank_count[c][r] * CONDENSE[r] for r in range(6))
                div_in = pop * DIV_PER_POP
                stats['gold_ratio'].append(gold_out / gold_in)
                # B7-6 (2.0 B10): salaries come from the treasury, which gets the capital's gold + TAX_SHARE of the other cities
                treasury_in = pop * GOLD_PER_POP * GOLD_SCALE * (CAPITAL_GOLD_SHARE + TAX_SHARE * (1 - CAPITAL_GOLD_SHARE)) - CAPITAL_MAINT
                stats['treasury_ratio'].append(officials * SALARY_GOLD / max(1.0, treasury_in))
                stats['div_ratio'].append(div_out / max(0.1, div_in))

        # ---- the barrier, outer gods, the two deaths of the world
        if pool < min_pool[0]:
            min_pool = (pool, year)
        if pool < SANITY_LINE and events['woke'] is None:
            events['woke'], events['woke_cause'] = year, 'Yog lost reason'
            break
        if year == INNER_BARRIER_YEAR:
            g = sum(1 for c in range(1, OLD_ONES + 1) if elder[c])
            events['elders_1000'] = g
            remain = OLD_ONES - g
            old_ones_down = max(0, remain - g)
            outer_on_earth = old_ones_down
            if outer_on_earth >= 4:
                events['woke'], events['woke_cause'] = year, 'inner barrier: too few elder gods'
                break
        if year > INNER_BARRIER_YEAR:
            if outer_arrived < OUTER_GODS and (year - INNER_BARRIER_YEAR) % OUTER_GAP == 0:
                outer_arrived += 1
                outer_on_earth += 1
            if outer_on_earth > 0:
                might = sum(rank_count[c][4] for c in civs) + QUASI_STRENGTH * (sum(rank_count[c][5] for c in civs) + 1 + (1 if events['adam_freed'] else 0))
                if rng.random() < might / (might + OUTER_STRENGTH * 3):
                    outer_on_earth -= 1
                for city in rng.sample(cities, min(outer_on_earth, len(cities))):
                    for p in city.people[: len(city.people) // 3]:
                        kill(p, year)
            if outer_on_earth >= 4:
                events['woke'], events['woke_cause'] = year, 'four outer gods on earth'
                break

        alive_total = sum(alive_by_civ)
        if alive_total > peak[0]:
            peak = (alive_total, year)
            stats['cover'] = sum(x.territory for x in cities) / LAND_TILES

    ripe = lambda k: sorted(fruit_year[c][k] for c in civs if fruit_year[c][k] is not None)
    events['fruit_angel_first'] = (ripe(3) or [None])[0]
    events['fruit_quasi_first'] = (ripe(4) or [None])[0]
    events['fruit_quasi_third'] = ripe(4)[2] if len(ripe(4)) >= 3 else None
    return {
        'fruit_angel_first': events['fruit_angel_first'], 'fruit_quasi_first': events['fruit_quasi_first'], 'fruit_quasi_third': events['fruit_quasi_third'],
        'wonders_300': events['wonders_300'], 'wonders_500': events['wonders_500'],
        'peak_pop': peak[0], 'peak_year': peak[1], 'cities': len(cities), 'cover': stats['cover'],
        'min_pool': min_pool[0], 'min_pool_year': min_pool[1], 'reason_needed': reason_total - min_pool[0] + SANITY_LINE,
        'elders': events.get('elders_1000', 0), 'elders_end': sum(1 for c in range(1, OLD_ONES + 1) if elder[c]), 'old_ones_reason': sorted(god_reason[1:]),
        'wars_per_civ_century': statistics.mean(wars_started) / (min(years, events['woke'] or years) / 100),
        'gold_ratio': statistics.median(stats['gold_ratio']) if stats['gold_ratio'] else None,
        'div_ratio': statistics.median(stats['div_ratio']) if stats['div_ratio'] else None,
        'treasury_ratio': statistics.median(stats['treasury_ratio']) if stats['treasury_ratio'] else None,
        'ranks_end': [sum(rank_count[c][r] for c in civs) for r in range(6)],
        **events,
    }


def summarize(rows, key):
    vals = [r[key] for r in rows if r[key] is not None]
    if not vals:
        return 'never'
    vals.sort()
    med = statistics.median(vals)
    miss = len(rows) - len(vals)
    s = f'{med:.0f} ({vals[0]:.0f} ~ {vals[-1]:.0f})' if isinstance(med, (int, float)) and med > 3 else f'{med:.2f} ({vals[0]:.2f} ~ {vals[-1]:.2f})'
    return s + (f', never in {miss}' if miss else '')


def _run(args):
    return simulate(*args)


def _set_globals(over):
    # numeric tuning group 1 (2026-11-12): overrides reach the worker processes (Windows spawns them fresh)
    g = globals()
    for k, v in over.items():
        g[k] = v


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('--seeds', type=int, default=20)
    ap.add_argument('--years', type=int, default=1300)
    ap.add_argument('--leaves', type=int, default=LEAF_SITES)
    ap.add_argument('--reason', type=float, default=REASON_TOTAL)
    ap.add_argument('--gaze', type=float, default=P_GAZE)
    # numeric tuning group 1 (2026-11-12): calibrate against the three-seed runs, then try values
    ap.add_argument('--rpp', type=float, default=RESEARCH_PER_POP, help='research a person makes a year toward the fruits')
    ap.add_argument('--serve', type=int, default=SERVE_YEARS, help='years a believer serves at a shrine before priest')
    ap.add_argument('--fruit-scale', type=float, default=1.0, help='multiply FRUIT_COST')
    ap.add_argument('--entry', type=int, default=3, help='bishops (and above) in the world to enter the classical era')
    ap.add_argument('--rpp-growth', type=float, default=RESEARCH_GROWTH_YEARS, help='research per person x (1 + year / this)')
    ap.add_argument('--gaze-dead', type=int, default=GAZE_DEAD, help='civs 1..K whose god never gazes (no working route)')
    ap.add_argument('--wonder-gap', type=int, default=WONDER_GAP, help='years between wonders of a civ after the angel fruit (tuning: build one when a bishop is ready for angel, about 5)')
    ap.add_argument('--wonder-mode', default=WONDER_MODE, help='status | build | move | gap (the old every-WONDER_GAP rule)')
    ap.add_argument('--adam', default=ADAM_MODE, help='never | angels')
    ap.add_argument('--angel-reason', type=float, default=ANGEL_REASON)
    ap.add_argument('--angel-div-years', type=int, default=ANGEL_DIV_YEARS)
    ap.add_argument('--base-only', action='store_true')
    a = ap.parse_args()
    over = {'RESEARCH_PER_POP': a.rpp, 'SERVE_YEARS': a.serve, 'FRUIT_COST': [c * a.fruit_scale for c in FRUIT_COST], 'ERA_ENTRY': a.entry, 'GAZE_DEAD': a.gaze_dead, 'WONDER_GAP': a.wonder_gap, 'RESEARCH_GROWTH_YEARS': a.rpp_growth, 'WONDER_MODE': a.wonder_mode, 'ADAM_MODE': a.adam, 'ANGEL_REASON': a.angel_reason, 'ANGEL_DIV_YEARS': a.angel_div_years}
    for effort in (False, True):
        jobs = [(s, a.years, effort, a.leaves, a.reason, a.gaze) for s in range(1, a.seeds + 1)]
        if effort and a.base_only:
            break
        with Pool(initializer=_set_globals, initargs=(over,)) as pool:
            rows = pool.map(_run, jobs)
        print(f'=== {"effort (player helps the Old Ones civs)" if effort else "base (left alone)"}: {a.seeds} seeds, leaves {a.leaves}/yr, reason {a.reason:.0f}')
        for k in ['fruit_angel_first', 'fruit_quasi_first', 'fruit_quasi_third', 'wonders_300', 'wonders_500', 'peak_pop', 'peak_year', 'cities', 'cover', 'first_believer', 'first_priest', 'first_bishop', 'classical',
                  'first_angel', 'steam', 'adam_freed', 'first_quasi', 'unsealed', 'gods', 'elders', 'min_pool', 'min_pool_year', 'reason_needed',
                  'wars_per_civ_century', 'nyar_blocks', 'gold_ratio', 'div_ratio', 'treasury_ratio', 'woke']:
            print(f'  {k:22s} {summarize(rows, k)}')
        causes = {}
        for r in rows:
            causes[r['woke_cause']] = causes.get(r['woke_cause'], 0) + 1
        print('  woke causes            ', causes)
        print('  ranks at end (median)  ', [statistics.median(r['ranks_end'][i] for r in rows) for i in range(6)])


if __name__ == '__main__':
    main()
