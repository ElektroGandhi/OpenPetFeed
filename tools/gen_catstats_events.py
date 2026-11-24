# Test events for tools/test_catstats.sh: a simulated feeder, oldest first, one line per event:
#   t big chip action secs l_from l_to r_from r_to   (grams*10; chip 0 = none, 1 = own cat, 2 = another cat)
# Refills by hand (action 5), meals by the cat (1), intruders (2), scale noise, a few wild readings,
# some entries without time (t = 0, before NTP), a stretch in big-bowl mode and, from the middle on,
# chip numbers (old records have none) with now and then a strange cat.
import random
import sys

random.seed(int(sys.argv[1]) if len(sys.argv) > 1 else 7)
seed = int(sys.argv[1]) if len(sys.argv) > 1 else 7
fast = seed % 2   # odd seeds: the cat prefers the right bowl (empties it faster)
lv = [random.randint(0, 600), random.randint(0, 600)]
t = 1764000000
for i in range(3000):
    t += random.randint(60, 9000)
    big = 1 if 1200 <= i < 1700 else 0
    a = random.choice([1, 1, 1, 1, 1, 2, 5, 5])
    fr = list(lv)
    if a == 5:
        for b in (0, 1):
            if random.random() < .7:
                lv[b] = random.randint(150, 900)
    else:
        for b in (0, 1):
            lv[b] = max(0, lv[b] - random.choice([0, 0, 3, 8, 15, 40, 60, 120, 250, 900]) * (3 if b == fast else 1))
    to = [max(0, v + random.choice([0, 0, 0, -1, 1, -15])) for v in lv]
    if random.random() < .03:
        to = [random.randint(-30, 800), random.randint(-30, 800)]
    tt = 0 if random.random() < .02 else t
    chip = 0 if i < 1500 or a == 5 else (2 if random.random() < .15 else 1)
    print(f"{tt} {big} {chip} {a} {random.randint(0, 900)} {fr[0]} {to[0]} {fr[1]} {to[1]}")
