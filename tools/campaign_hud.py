"""Read the console Quick Equip comparison arrows from a 1080p Metal capture."""
from pathlib import Path
import struct
import subprocess
import tempfile
import time


def pixels(path, top, left, width, height):
    with tempfile.TemporaryDirectory() as tmp:
        bmp = Path(tmp) / 'hud.bmp'
        subprocess.run(['sips', '-c', str(height), str(width), '--cropOffset', str(top), str(left),
                        '-s', 'format', 'bmp', str(path), '--out', str(bmp)],
                       check=True, stdout=subprocess.DEVNULL, timeout=3)
        data = bmp.read_bytes()
    offset, _, w, h, planes, depth = struct.unpack_from('<IIIiHH', data, 10)
    if (w, h, planes, depth) != (width, -height, 1, 24):
        return None

    def count(x, y, width, height, match):
        return sum(match(*data[i:i+3]) for row in range(y,y+height)
                   for i in range(offset+(row*w+x)*3, offset+(row*w+x+width)*3, 3))

    return count


def armor_offer(path):
    # First shop listing, English UI. Require Vendor header, defense gain,
    # and no damage or recovery penalty.
    count = pixels(path, 160, 770, 820, 244)
    return bool(count and count(184,8,70,18,lambda b,g,r:r>180 and g>105 and b<70)>90
                and count(232,177,43,19,lambda b,g,r:g>175 and r<155 and b<80)>20
                and not count(140,177,220,19,lambda b,g,r:r>165 and g<55 and b<50))


def comparison(path):
    count = pixels(path, 640, 0, 512, 200)
    if not count:
        return None
    # Circle, square, triangle. Ignore skill/rune assignments and notifications.
    red = lambda b,g,r: r>145 and g<65 and b<80
    green = lambda b,g,r: b<80 and g>155 and r<180
    if (count(317,161,18,18,lambda b,g,r: b>130 and r<80)<10 or count(27,161,18,18,red)<12 or count(131,162,16,16,lambda b,g,r: b>140 and r>130 and g<135)<10
            or count(224,161,18,18,lambda b,g,r: g>120 and r<85)<8):
        return None
    def arrows(x):
        return sum(int(count(x+13*i,117,11,15,green)>16) -
                   int(count(x+13*i,117,11,15,red)>16) for i in range(3))
    return tuple(arrows(x) for x in (110,174,239))


def upgrade_score(scores):
    damage, toughness, recovery = scores
    # Keep the shield unless a trade is clearly favorable. A big gain
    # in both primary stats can outweigh losing some regeneration.
    if damage < 0 or toughness < 0:
        return 0
    if recovery < 0 and damage + toughness < 3:
        return 0
    return max(0, 4*damage + 3*toughness + recovery)


def weapon_row(path, burst=False):
    # Main Hand category highlight and title, before entering the list.
    count = pixels(path, 0, 0, 1920, 1080)
    gold = lambda b,g,r: r > 190 and g > 110 and b < 80
    if not count or count(1105, 131, 184, 25, gold) < 65 or count(
            306, 315, 52, 66, gold) < 130:
        return None
    return best_row(count, weapon=True, burst=burst)


def best_row(count, weapon=False, burst=False):
    options = []
    for row, y in enumerate((346, 519, 692, 865)):
        green = lambda b,g,r: g > 155 and r < 180 and b < 80
        red = lambda b,g,r: r > 165 and g < 55 and b < 50
        def stat(start):
            return sum(int(count(x, y-9, 12, 18, green) > 20) -
                       int(count(x, y-9, 12, 18, red) > 20)
                       for x in (start, start+15, start+30))
        scores = tuple(stat(start) for start in (914, 1001, 1088))
        if weapon and burst and scores[0]==3 and scores[1]>=-2 and scores[2]>=-1:
            # A high damage two-hander can shorten a long boss fight.
            options.append((30 + 3*scores[1] + scores[2], -row))
        elif weapon and scores == (3, -3, 3):
            # Maximum offense and recovery gains. Review off-hand immediately.
            options.append((1, -row))
        elif (not weapon or scores[0] > 0) and upgrade_score(scores):
            options.append((upgrade_score(scores), -row))
    return -max(options)[1] if options else None


def inspect_loot(folder, shop=False, weapon=False):
    return capture(folder, weapon_row if weapon else armor_offer if shop else comparison)


def capture(folder, reader):
    buttons = folder / 'buttons'
    before = set(folder.glob('buttons-*.png'))
    with buttons.open('a') as out:
        print('SHOT', file=out)
    end = time.monotonic()+1.5
    while time.monotonic()<end:
        time.sleep(.08)
        files = set(folder.glob('buttons-*.png')) - before
        if len(files)==1:
            time.sleep(.1)
            try:
                return reader(files.pop())
            except (OSError, subprocess.SubprocessError):
                break
    return None
