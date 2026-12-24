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
    def box(x,y,r,b,c=1):
        d.rectangle((x,y,r,b),c)

    def pair(x,y,r,s,c=1):
        for a in (x,15-x):
            oval(a,y,r,s,c)

    def mirror(*points,c=1):
        poly(*points,c=c)
        poly(*(15-a if i%2==0 else a for i,a in enumerate(points)),c=c)

    def face(y=8, x=5):
        # Two-pixel eyes stay open on a one-bit display.
        for a in (x,15-x):
            line(a,y-1,a,y,c=3)

    def smile(y=10):
        line(6,y-1,7,y,8,y,9,y-1,c=3)

    def roundbox(x,y,r,b,radius,c=1):
        d.rounded_rectangle((x,y,r,b),radius,c)

    if animal in sets[2][:24] + ['Bison', 'Frog', 'Wolf', 'Fox', 'Bear', 'Kitsune']:
        # Front-facing cubs. Ears, coats, feet and muzzles share a baseline.
        a=animal
        pair(5,14,2,1,2)
        roundbox(3,9,12,14,2)
        box(6,11,9,14,2)
        if a=='Kangaroo':
            mirror(1,0,4,1,5,6,3,5,c=2)
            box(6,12,9,13)
        elif a in ('Rabbit','Llama'):
            pair(5,4,1,4)
            for x in (5,10):
                line(x,1,x,5,c=2)
        elif a in ('Cat','Wolf','Fox','Kitsune'):
            mirror(1,1,7,5,2,9)
            mirror(2,3,5,5,3,6,c=2)
        elif a in ('Dog','Elephant'):
            pair(2,7,2,4,2)
            if a=='Elephant':
                pair(2,7,1,3)
        elif a in ('Deer','Cow','Goat','Giraffe'):
            mirror(0,4,5,5,4,7,1,6,c=2)
            for x,sign in ((5,-1),(10,1)):
                line(x,5,x+sign,1,c=2,w=2)
                if a=='Deer':
                    line(x,4,x+3*sign,2,x+3*sign,0,c=2)
                if a=='Giraffe':
                    oval(x+sign,1,1,1,2)
        elif a in ('Mouse','Koala','Panda','Bear','Hamster','Otter','Ram'):
            size=3 if a in ('Mouse','Koala','Ram') else 2
            pair(3,5,size,size,2)
            pair(3,5,size-1,size-1,3 if a=='Ram' else 1)
        elif a=='Hedgehog':
            for x,y in ((2,5),(5,3),(8,2),(11,3),(14,5)):
                poly(x,8,x-1,y-2,min(x+2,15),y+2,c=2)
        elif a=='Sheep':
            for x in (2,5,8,11,13):
                oval(x,5 if x in (2,13) else 4,2,2,2)
                oval(x,9,2,2,2)
        elif a=='Frog':
            pair(4,5,3,3)
            pair(4,5,2,2,2)
        elif a in ('Pig','Horse','Kangaroo','Bison','Hippo'):
            mirror(2,2,6,4,4,7,2,5,c=2)
        if a in ('Fox','Kitsune','Skunk'):
            for x in ([0,15] if a=='Kitsune' else [0]):
                b=1 if x==0 else -1
                poly(x,7,x+3*b,10,x+4*b,14,x+b,13,x,11,c=2)
                line(x,10,x+2*b,13,w=2)
        top=5 if a in ('Rabbit','Llama','Deer','Giraffe','Sheep') else 4
        roundbox(2,top,13,12,4)
        if a=='Ram':
            pair(2,6,2,2,2)
            pair(2,6,1,1)
        if a=='Sheep':
            for x in (4,7,10): oval(x,4,2,2,2)
        if a in ('Horse','Giraffe','Goat','Llama'):
            roundbox(2,top,13,12,4,0)
            roundbox(4,top,11,12,3)
            roundbox(5,9,10,13,2,2)
            for x in (6,9): eye(x,11)
            if a=='Goat': poly(6,12,9,12,7,15,c=2)
            if a=='Horse': poly(4,2,10,3,7,6,c=2)
            if a=='Giraffe': box(7,5,8,6,2)
        elif a=='Elephant':
            mirror(4,10,5,13,6,10,c=2)
            box(7,9,8,14,2)
            box(8,13,10,14,2)
            eye(10,13)
        elif a=='Frog':
            pair(4,5,2,2,2)
            smile(10)
            pair(3,9,1,0,2)
        elif a in ('Hippo','Pig','Cow','Bison'):
            if a=='Cow': oval(5,6,2,2,2)
            if a=='Bison':
                mirror(0,4,1,8,4,8,2,6,c=2)
                roundbox(4,3,11,6,2,2)
            width=4 if a=='Hippo' else 2 if a=='Pig' else 3
            roundbox(7-width,9,8+width,12,2,2)
            eye(6,10); eye(9,10)
            if a=='Hippo': pair(5,12,0,1,3)
        else:
            if a in ('Fox','Kitsune','Wolf','Badger','Hedgehog'):
                mirror(2,8,7,10,8,12,5,12,3,11,c=2)
            if a in ('Panda','Sloth','Badger','Dog'):
                oval(5,7,2,2,2)
                if a!='Dog': oval(10,7,2,2,2)
            if a in ('Skunk','Badger','Wolf','Kitsune'):
                poly(6,4,9,4,8,9,7,9,c=2)
            if a in ('Cat','Kitsune'):
                for x in (6,8,10): line(x,4,x,5,c=2)
                mirror(0,9,3,9,1,10,c=2)
            if a=='Otter': mirror(0,10,4,9,4,11,c=2)
            if a in ('Hamster','Otter','Rabbit'):
                pair(4,10,1,1,2)
            roundbox(5,9,10,11,1,2)
            box(7,9,8,9,3)
            if a=='Bear': pair(3,5,1,1,2)
            if a=='Koala': roundbox(7,7,8,10,1,3)
            elif a in ('Rabbit','Mouse'): box(7,11,8,12,1)
            elif a=='Sloth': smile(11)
            else: line(7,10,8,10,c=3)
        face(5 if a=='Frog' else 8,4 if a=='Frog' else 5)
    elif animal in ('Owl','Penguin','Bat','Butterfly','Honeybee','Bug','Fly','Peacock','Turkey','Phoenix','Griffin'):
        a=animal
        if a in ('Butterfly','Bat','Fly','Phoenix','Griffin'):
            mirror(0,2,3,3,7,7,6,12,2,9,0,10)
            if a=='Butterfly':
                pair(3,11,2,2)
                pair(3,11,1,1,2)
            if a in ('Phoenix','Griffin'):
                mirror(0,0,4,5,6,9,1,6,c=2)
                mirror(4,15,7,9,8,13,c=2)
            pair(2,6,1,1,2)
        if a in ('Peacock','Turkey'):
            for x,y in ((2,8),(2,5),(4,3),(7,2),(10,3),(13,5),(13,8)):
                oval(x,y,2,2,2)
                if a=='Peacock': oval(x,y,1,1); eye(x,y)
            roundbox(4,7,11,13,3)
        if a in ('Butterfly','Honeybee','Fly','Bug'):
            mirror(4,1,5,1,7,5,c=2)
            if a=='Honeybee': pair(3,5,2,3,2)
            if a=='Bug':
                for y in (8,10,12): box(2,y,13,y)
            roundbox(4,6,11,13,3)
            if a=='Honeybee':
                for y in (9,12): box(4,y,11,y,2)
            if a=='Bug':
                pair(5,10,1,1,2)
                line(7,8,7,13,c=2)
            roundbox(4,3,11,8,2)
            face(6)
        else:
            pair(5,14,1,1,2)
            if a in ('Owl','Penguin'):
                mirror(1,12,4,6,5,10)
                roundbox(3,2,12,13,4)
            else: roundbox(5,6,10,13,2)
            if a in ('Owl','Bat','Griffin'): mirror(3,1,7,5,4,7)
            roundbox(4,4,11,9,2)
            if a=='Owl': pair(5,6,2,2,2)
            elif a=='Penguin': pair(6,6,2,2,2)
            elif a=='Phoenix': poly(5,5,7,0,8,3,11,1,10,5,c=2)
            roundbox(6,9,9,12,1,2)
            face(7)
            poly(6,8,9,8,8,9,c=3 if a=='Penguin' else 2)
    elif animal in ('Octopus','Jellyfish','Squid','Blowfish','Seal'):
        if animal=='Blowfish':
            for x,y in ((3,4),(7,2),(12,4),(4,12),(11,12)):
                poly(x-1,y+1,x,y-2,x+1,y+1,c=2)
            mirror(0,5,4,8,0,10,c=2)
        elif animal=='Seal':
            mirror(0,13,4,8,6,11,c=2)
        else:
            for x in range(3,14,3):
                line(x,8,x,11,x-1,13,x,14,c=2 if x%2 else 1,w=2)
        if animal=='Squid': poly(1,6,7,0,14,6,c=2)
        roundbox(2,3 if animal=='Squid' else 2,13,12 if animal in ('Seal','Blowfish') else 10,5)
        if animal=='Jellyfish': box(2,8,13,10,2)
        if animal=='Seal': roundbox(5,8,10,11,2,2)
        line(5,4,7,3,c=2,w=2)
        face(7)
        smile(9)
    elif animal in sets[0]:
        if animal in ('Tropical fish', 'Shark', 'Dolphin', 'Whale', 'Anglerfish'):
            poly(0,5, 5,8, 0,11)
            oval(9,8,6,{'Shark':2, 'Dolphin':3}.get(animal,4))
            if animal == 'Tropical fish':
                line(6,5,6,11,c=2)
                line(9,4,9,12,c=2)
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
            line(12,6,12,7,c=3)
            eye(13,9)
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
            face(8)
            smile(10)
        elif animal == 'Shell-dweller':
            oval(6,8,5,5,2)
            line(6,8,7,8,7,6,4,6,4,10,9,10,9,5)
            line(2,13,13,13,13,7,w=2)
            oval(13,7,2,2)
            line(13,5,13,6,c=3)
            line(14,8,15,8,c=2)
        else:
            poly(8,0,10,6,15,6,11,9,13,15,8,11,2,15,4,9,0,6,6,6,c=2)
            face(8,6)
            smile(10)
    elif animal in ('Rhino','Camel','Bactrian camel','Unicorn','Dragon','Sauropod','T-Rex'):
        tall=animal in ('Camel','Bactrian camel','Sauropod')
        y=4 if tall else 6
        line(1,7,2,10,5,11,w=2)
        roundbox(2,8,11,13,2)
        box(3,12,5,15)
        box(9,12,11,15)
        box(5,12,9,13,2)
        line(10,10,11,y,w=3)
        if animal=='Camel': oval(5,8,3,3)
        if animal=='Bactrian camel': pair(5,7,2,2)
        if animal in ('Dragon','T-Rex','Sauropod'):
            poly(0,5,5,12,1,11)
            for x in (3,6,9): oval(x,9,1,1,2)
        if animal in ('Dragon','Unicorn'):
            poly(2,2,8,7,7,10,4,7,2,8,c=2)
            poly(9,5,8,1,12,5)
            poly(12,5,14,0,14,5,c=2)
        if animal=='T-Rex':
            box(9,3,14,6)
            line(11,10,13,10,13,11,c=2)
            box(3,13,5,15,0)
        roundbox(8,y-2,15,y+3,2)
        roundbox(11,y+1,15,y+3,1,2)
        if animal=='Rhino': poly(13,7,15,2,15,7,c=2)
        if animal=='Dragon': line(8,5,6,2,c=2,w=2)
        line(11,y-1,11,y,c=3)
        eye(14,y+2)
    elif animal in ('Turtle','Snake','Lizard','Crocodile'):
        if animal=='Snake':
            oval(6,12,6,2)
            line(5,12,10,9,7,5,11,4,w=3)
            line(3,11,8,11,c=2)
            roundbox(7,2,14,7,2)
            box(10,6,14,7,2)
            line(14,6,15,8,c=3)
            line(11,3,11,4,c=3)
        else:
            oval(6,9,5,4 if animal=='Turtle' else 2)
            box(3,11,4,13)
            box(9,11,10,13)
            if animal=='Turtle':
                oval(6,8,3,2,2)
                oval(6,8,1,1)
                box(1,11,10,11,2)
            else:
                line(4,9,0,5,w=2)
                for x in (3,6,9): box(x,6,x+1,8,2)
            roundbox(9,5,14,10,2)
            box(11,9,15,10,2)
            if animal=='Crocodile':
                box(13,7,15,8)
                eye(14,8)
            line(11,6,11,7,c=3)
    elif animal=='Worm':
        line(1,10,4,6,8,11,12,6,w=4)
        oval(11,5,3,3)
        line(12,4,12,5,c=3)
        line(10,7,13,7,c=2)
        line(6,7,4,9,c=2)
    elif animal in sets[1]:
        tall=animal in ('Swan','Flamingo')
        y=4 if tall else 6
        if animal in ('Flamingo','Rooster'):
            line(6,10,6,14,8,14,c=2)
            line(9,10,11,12,9,13,c=2)
        if animal=='Rooster':
            line(2,11,1,5,4,7,c=2,w=2)
        oval(7,9,5,2 if animal=='Flamingo' else 3)
        line(9,9,10,y+1,w=3)
        oval(10,y,3,3,2 if animal=='Eagle' else 1)
        box(13,y,15,y+1,2)
        if animal in ('Parrot','Eagle'): box(14,y+1,14,y+2,2)
        if animal in ('Eagle','Bird','Dove'):
            poly(0,1,4,2,9,8,6,10,2,6,c=2)
            line(1,5,6,9,c=2,w=2)
        else:
            oval(6,9,2,1,2)
        if animal in ('Parrot','Rooster'):
            line(10,3,8,1,12,2,c=2,w=2)
            line(3,10,0,14,w=2)
        if animal=='Duck': box(13,7,15,8,2)
        if animal=='Dove': line(14,7,15,10,c=2)
        if animal=='Swan': poly(2,10,0,6,6,10,c=2)
        line(11,y-1,11,y,c=3)
    else:
        raise ValueError(animal)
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
html = re.sub(r'  var tropicalTile = .*;', '  var tropicalTile = "'+tile("Tropical fish").hex()+'";', web.read_text())
web.write_text(re.sub(r'  var animalNames = .*;', '  var animalNames = '+json.dumps(sets)+';', html))
