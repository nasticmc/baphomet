"""Draw original two-bit animal tiles. Run with Pillow after editing the catalogue."""
from pathlib import Path
import json
import re
from PIL import Image, ImageDraw

root = Path(__file__).resolve().parents[1]
sets = [
    'Tropical fish|Blowfish|Shark|Dolphin|Whale|Seal|Shrimp|Squid|Lobster|Crab|Octopus|Jellyfish|Shell-dweller|Sea star|Anglerfish',
    'Eagle|Bird|Owl|Duck|Swan|Penguin|Parrot|Flamingo|Peacock|Turkey|Rooster|Dove|Bat|Honeybee|Butterfly|Fly|Worm|Bug',
    'Dog|Cat|Horse|Cow|Elephant|Pig|Ram|Sheep|Goat|Giraffe|Kangaroo|Llama|Deer|Mouse|Hamster|Rabbit|Hedgehog|Koala|Panda|Sloth|Otter|Skunk|Badger|Hippo|Rhino|Camel|Bactrian camel|Bison|Frog|Crocodile|Lizard|Turtle|Snake|Unicorn|Dragon|Griffin|Phoenix|Sauropod|T-Rex|Wolf|Fox|Bear|Kitsune'
]
sets = [group.split('|') for group in sets]


def tile(animal):
    # 0 transparent, 1 body colour, 2 inherited markings, 3 eyes.
    im = Image.new('L', (16,16))
    d = ImageDraw.Draw(im)
    def oval(x,y,r,s,c=1):
        d.ellipse((x-r,y-s,x+r,y+s), c)
    def line(*points,c=1,w=1):
        d.line(points,c,width=w)
    def poly(*points,c=1):
        d.polygon(points,c)
    def eye(x,y):
        d.point((x,y),3)
    if animal in sets[0]:
        if animal in ('Tropical fish', 'Blowfish', 'Shark', 'Dolphin', 'Whale', 'Anglerfish'):
            poly(0,5, 5,8, 0,11)
            oval(9,8,6,{'Blowfish':5, 'Shark':2, 'Dolphin':3}.get(animal,4))
            if animal == 'Tropical fish':
                line(6,5,6,11,c=2)
                line(9,4,9,12,c=2)
            if animal == 'Blowfish':
                for x in (6,9,12):
                    line(x,2,x,4,c=2)
                    line(x,12,x,14,c=2)
                oval(8,8,2,2,2)
            if animal in ('Shark', 'Dolphin'):
                poly(5,7,7,2,10,7)
                poly(6,9,7,12,10,9,c=2)
                if animal == 'Dolphin':
                    line(14,7,15,7,c=0)
                    line(9,10,14,10,c=2)
            if animal == 'Whale':
                line(10,5,10,1,7,0,c=2)
                line(10,2,13,1,c=2)
                line(8,11,13,11,c=2)
            if animal == 'Anglerfish':
                line(8,5,8,1,13,1,14,3)
                oval(14,3,1,1,2)
                line(12,10,15,10,c=0)
            eye(12,7)
        elif animal == 'Seal':
            oval(7,10,6,2)
            oval(11,6,3,4)
            poly(3,11,0,6,4,9)
            line(8,10,6,13,c=2,w=2)
            eye(12,5)
            oval(13,7,2,1,2)
        elif animal in ('Shrimp', 'Lobster', 'Crab'):
            oval(8,8,4,3)
            for x in (4,6,9,11):
                line(x,9,x+(1 if x>7 else -1),12)
            if animal == 'Shrimp':
                line(5,8,2,10,3,13,5,13,w=2)
                line(9,5,11,2,15,2,c=2)
            else:
                for x in (2,13):
                    oval(x,4,2,2,2)
                    line(x,2,x,3,c=0)
                    line(x,6,7,9)
                if animal == 'Lobster':
                    line(8,11,8,14,w=3)
                    line(5,15,10,15,c=2)
            eye(10,7)
            eye(6,7)
        elif animal in ('Squid', 'Octopus', 'Jellyfish'):
            for x in range(3,14,3):
                line(x,8,x-1,11,x+1,13,x,14,c=2 if x%2 else 1)
            if animal == 'Squid':
                poly(2,9,8,0,13,9)
            else:
                oval(8,6,7 if animal == 'Jellyfish' else 5,4 if animal == 'Jellyfish' else 5)
                if animal == 'Jellyfish':
                    line(2,9,14,9,c=2)
            eye(6,7)
            eye(10,7)
        elif animal == 'Shell-dweller':
            oval(6,8,5,5,2)
            line(6,8,7,8,7,6,4,6,4,10,9,10,9,5)
            line(2,13,13,13,13,7,w=2)
            eye(13,6)
        else:
            poly(8,0,10,6,15,6,11,9,13,15,8,11,2,15,4,9,0,6,6,6,c=2)
            eye(7,8)
            eye(9,8)
    elif animal in sets[1][:13] or animal in ('Griffin', 'Phoenix'):
        if animal in ('Peacock', 'Turkey'):
            for x in range(1,12,2):
                line(7,11,x,abs(x-6)//2+1,c=2,w=2)
                eye(x,abs(x-6)//2+1)
        if animal == 'Bat':
            poly(0,2,6,6,9,6,15,2,14,10,11,8,9,12,6,12,4,8,1,10)
            poly(5,3,8,6,10,3,10,9,5,9,c=2)
            eye(6,6)
            eye(9,6)
        elif animal in ('Owl', 'Penguin'):
            oval(8,8,5,6)
            oval(8,10,3,3,2)
            if animal == 'Owl':
                poly(3,1,8,4,13,1,12,6,4,6)
                for x in (6,10):
                    oval(x,6,1,1,2)
                    eye(x,6)
            else:
                line(4,8,1,11,w=2)
                eye(9,5)
                line(11,6,14,6,c=2)
            line(5,14,10,14,c=2)
        else:
            tall=animal in ('Swan', 'Flamingo')
            y=4 if tall else 6
            if animal in ('Flamingo', 'Peacock', 'Turkey', 'Rooster'):
                line(6,10,6,14,8,14,c=2)
                line(9,10,10,14,c=2)
            oval(7,9,5,2 if animal == 'Flamingo' else 3)
            line(9,9,10,y+1,w=3)
            oval(11,y,2,2,2 if animal == 'Eagle' else 1)
            line(13,y+1,15,y+1,c=2,w=2 if animal == 'Duck' else 1)
            eye(12,y)
            if animal in ('Eagle', 'Bird', 'Parrot', 'Dove', 'Griffin', 'Phoenix'):
                poly(8,9,0,1,5,2,9,6,c=2)
                poly(6,10,0,12,0,9)
            else:
                line(3,8,6,10,8,9,c=2)
            if animal in ('Parrot', 'Rooster', 'Phoenix'):
                line(10,4,8,2,12,3,c=2,w=2)
                line(3,10,0,14,w=2)
            if animal == 'Turkey':
                line(12,7,13,10,c=2)
            if animal == 'Dove':
                line(14,7,15,10,c=2)
            if animal == 'Swan':
                poly(2,10,0,6,6,10,c=2)
            if animal == 'Griffin':
                line(6,11,5,14,7,14)
                line(10,11,11,14)
            if animal == 'Phoenix':
                line(6,11,1,15,1,13,c=2)
                line(7,11,5,15,c=2)
    elif animal in sets[1]:
        if animal == 'Worm':
            line(0,12,4,6,8,12,12,7,w=3)
            oval(12,6,2,2)
        elif animal == 'Butterfly':
            for x in (3,12):
                oval(x,5,3,4)
                oval(x,11,2,2,2)
                oval(x,5,1,1,2)
            line(7,4,7,12,c=3,w=2)
            line(5,1,7,4,10,1)
        else:
            for x in (4,7,10):
                line(x,9,x-2,12)
            if animal != 'Bug':
                oval(5,4,3,2,2)
                oval(9,4,2,3,2)
            oval(7,8,6,3)
            oval(12,7,2,2)
            if animal == 'Bug':
                oval(6,6,4,3,2)
                eye(6,5)
                eye(4,7)
                line(12,6,14,3)
            else:
                line(5,6,5,10,c=2,w=2)
                if animal == 'Honeybee':
                    line(8,5,8,11,c=2,w=2)
                    line(0,8,2,8)
            eye(12,6)
    elif animal in ('Frog', 'Crocodile', 'Lizard', 'Turtle', 'Snake'):
        if animal == 'Frog':
            oval(8,9,5,3)
            for x in (5,11):
                oval(x,6,2,2)
                eye(x,6)
                line(x,10,x-2,13,x+1,13,c=2,w=2)
        elif animal == 'Snake':
            oval(6,12,6,2)
            line(6,12,10,9,7,5,11,4,w=2)
            oval(11,4,3,2)
            eye(12,4)
            line(14,5,15,6,c=2)
        else:
            oval(7,9,5,4 if animal == 'Turtle' else 2)
            oval(12,8,2,2)
            line(4,10,3,13,w=2)
            line(9,10,10,13,w=2)
            if animal == 'Turtle':
                oval(6,8,3,2,2)
            else:
                line(4,9,0,6,w=2)
                for x in (4,7,10):
                    line(x,6,x,7,c=2)
                if animal == 'Crocodile':
                    line(12,9,15,9,w=2)
            eye(13,8)
    else:
        # Side profiles. Tail, ears, muzzle and markings distinguish related mammals.
        long=animal in ('Giraffe', 'Llama', 'Sauropod')
        y=3 if long else 6
        low=animal in ('Mouse', 'Hamster', 'Rabbit', 'Hedgehog', 'Panda', 'Otter', 'Skunk', 'Badger', 'Hippo', 'Rhino')
        oval(7,10,5,3 if low or animal in ('Elephant', 'Hippo', 'Bactrian camel', 'Bison') else 2)
        for x in (4,9):
            line(x,10,x,13 if low else 14,w=2)
        if animal in ('Cat', 'Mouse', 'Sloth', 'Otter', 'Skunk', 'Badger', 'Wolf', 'Fox', 'Kitsune'):
            line(4,10,1,8,1,4,w=2 if animal != 'Mouse' else 1)
        elif animal in ('Kangaroo', 'Griffin', 'Crocodile', 'Dragon', 'Sauropod', 'T-Rex'):
            poly(6,12,0,7,7,9)
        else:
            line(3,9,1,10,1,12)
        line(10,10,11,y,w=3 if long else 2)
        oval(12,y,3,2 if long else 3)
        if animal in ('Dog', 'Cat', 'Horse', 'Pig', 'Goat', 'Kangaroo', 'Llama', 'Deer', 'Unicorn', 'Dragon', 'Wolf', 'T-Rex', 'Bear', 'Kitsune'):
            poly(9,y,9,y-5,12,y-2)
            poly(12,y-2,14,y-4,14,y)
        if animal in ('Mouse', 'Hamster', 'Koala', 'Panda', 'Rhino', 'Bear'):
            oval(9,4,2,2,2 if animal != 'Panda' else 1)
            oval(13,3,1,1)
        if animal in ('Horse', 'Cow', 'Pig', 'Goat', 'Hippo', 'Rhino', 'Camel', 'Bactrian camel', 'Unicorn', 'T-Rex'):
            oval(13,y+2,2,1,2)
        if animal in ('Cow', 'Goat', 'Giraffe', 'Deer', 'Bison'):
            line(10,y-1,8,y-3,8,y-4,c=2)
            line(13,y-1,14,y-4,c=2)
        if animal in ('Horse', 'Unicorn'):
            line(8,8,9,4,c=2,w=2)
        if animal == 'Dog':
            oval(10,6,1,3,2)
        if animal == 'Cat':
            line(11,7,8,7,c=2)
            line(12,8,9,9,c=2)
        if animal in ('Cow', 'Giraffe'):
            for x,b in ((5,10),(8,9),(10,6)):
                oval(x,b,1,1,2)
        if animal == 'Elephant':
            oval(9,6,2,3,2)
            line(14,7,14,12,12,12,w=2)
        if animal == 'Pig':
            line(1,9,0,7,3,7,2,8,c=2)
        if animal in ('Ram', 'Sheep', 'Llama'):
            for x in (4,6,8):
                oval(x,8,2,2,2)
            if animal == 'Ram':
                oval(10,5,2,2,2)
                eye(10,5)
        if animal == 'Goat':
            line(13,8,12,11,c=2)
        if animal == 'Kangaroo':
            oval(6,10,2,4)
            line(10,9,14,10,c=2)
        if animal == 'Deer':
            line(7,1,8,3,10,1,c=2)
            line(12,2,14,3,15,1,c=2)
        if animal == 'Hamster':
            oval(6,10,2,2,2)
        if animal == 'Rabbit':
            oval(9,3,1,3,2)
            oval(12,3,1,3)
            oval(2,10,1,1,2)
        if animal == 'Hedgehog':
            for x in (2,4,6,8):
                poly(x,9,x-1,4,x+3,8,c=2)
        if animal == 'Koala':
            oval(14,8,1,1,3)
        if animal == 'Panda':
            oval(13,6,1,1,2)
            line(8,8,8,12,c=2,w=2)
        if animal in ('Sloth', 'Skunk', 'Badger'):
            line(2,6 if animal == 'Skunk' else 9,9,8,15,5,c=2,w=2)
            if animal == 'Sloth':
                oval(12,6,2,2,2)
            if animal == 'Badger':
                line(9,6,14,8,c=3)
        if animal == 'Otter':
            line(11,8,5,11,c=2)
        if animal == 'Hippo':
            oval(12,8,3,2,2)
        if animal == 'Rhino':
            poly(13,7,15,2,15,7,c=2)
        if animal in ('Camel', 'Bactrian camel', 'Bison'):
            oval(5,7,2,3)
            if animal == 'Bactrian camel':
                oval(9,7,1,3)
            if animal == 'Bison':
                oval(8,8,3,4,2)
        if animal == 'Unicorn':
            poly(12,4,15,0,14,5,c=2)
        if animal == 'Dragon':
            poly(2,1,8,7,7,10,4,7,2,8,c=2)
            line(13,8,15,9,c=2)
        if animal == 'Sauropod':
            line(7,8,10,2,c=2)
        if animal == 'T-Rex':
            oval(11,5,4,2)
            line(10,10,13,11)
        if animal in ('Wolf', 'Fox', 'Kitsune'):
            line(9,7,13,9,15,7,c=2)
            if animal == 'Wolf':
                line(3,8,1,6,2,3,c=2)
            else:
                oval(2,6,2,3)
                line(1,4,3,4,c=2)
            if animal == 'Kitsune':
                line(4,9,4,3,6,5,6,8,c=2,w=2)
        eye(13,y)
    pixels = im.tobytes()
    return bytes(sum(pixels[i+j] << (j*2) for j in range(4)) for i in range(0,256,4))


out = ['// Generated by tools/build-animals.py', '#pragma once', 'namespace animals {']
seen = {}
for group, names in enumerate(sets):
    out.append(f'#if BAPHOMET_PET_SET == 0 || BAPHOMET_PET_SET == {group+1}')
    out.append(f'static const char *const names{group}[] = '+json.dumps(names).replace('[','{').replace(']','}')+';')
    out.append(f'static const uint8_t tiles{group}[][64] = {{')
    for name in names:
        data = tile(name)
        assert data not in seen, (name,seen.get(data))
        seen[data] = name
        out.append('  {' + ','.join(map(str,data)) + '}, // '+name)
    out.extend(['};','#endif'])
out.append('}')
(root/'src/helpers/ui/AnimalTiles.h').write_text('\n'.join(out)+'\n')
web = root/'src/helpers/web/companion/app.html'
web.write_text(re.sub(r'  var animalNames = .*;', '  var animalNames = '+json.dumps(sets)+';', web.read_text()))
