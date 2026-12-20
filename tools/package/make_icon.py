# Draws K2XPC's icon: the launcher's dark tile and warm sweep, with the stencil letters of the GitHub title (title.svg).
import sys
from PIL import Image, ImageDraw, ImageFilter
out_png, out_ico = sys.argv[1], sys.argv[2]
G = { # 100 units tall, as in title.svg
 'K': ([[(0,0),(24,0),(24,100),(0,100)], [(31,46),(60,0),(88,0),(55,50),(88,100),(60,100),(31,54)]], 88),
 '2': ([[(0,0),(70,0),(80,10),(80,48),(30,78),(80,78),(80,100),(0,100),(0,74),(56,40),(56,22),(0,22)]], 80),
 'X': ([[(0,0),(26,0),(88,100),(62,100)], [(62,0),(88,0),(26,100),(0,100)]], 88),
 'P': ([[(0,0),(22,0),(22,100),(0,100)], [(28,0),(68,0),(78,10),(78,48),(68,58),(28,58),(28,38),(56,38),(56,20),(28,20)]], 78),
 'C': ([[(10,0),(76,0),(76,22),(24,22),(24,78),(76,78),(76,100),(10,100),(0,90),(0,10)]], 76)}
GAP = 16
def width(t): return sum(G[c][1] for c in t) + GAP * (len(t) - 1)
def letters(d, t, x0, y0, s, fill):
    x = x0
    for c in t:
        for poly in G[c][0]: d.polygon([(x + px * s, y0 + py * s) for px, py in poly], fill=fill)
        x += (G[c][1] + GAP) * s
def tile(S, rows):
    big = S * 4; im = Image.new('RGBA', (big, big), (0, 0, 0, 0)); r = big * 0.18
    mask = Image.new('L', (big, big), 0); ImageDraw.Draw(mask).rounded_rectangle((big*.02, big*.02, big*.98, big*.98), r, fill=255)
    bg = Image.new('RGBA', (big, big)); d = ImageDraw.Draw(bg)
    for y in range(big): t = y / big; d.line([(0, y), (big, y)], fill=(int(19 + 14*t), int(19 + 7*t), int(23 - 2*t), 255))
    sweep = Image.new('RGBA', (big, big), (0, 0, 0, 0)); ds = ImageDraw.Draw(sweep)
    ds.line([(0, big*.70), (big*.35, big*.64), (big*.7, big*.55), (big, big*.40)], fill=(226, 96, 40, 200), width=int(big*.07), joint='curve')
    bg = Image.alpha_composite(bg, sweep.filter(ImageFilter.GaussianBlur(big*.03)))
    d = ImageDraw.Draw(bg); s_rows = len(rows)
    s = min(big * .78 / max(width(t) for t in rows), big * (.62 if s_rows > 1 else .5) / (100 * s_rows + 14 * (s_rows - 1)))
    total = (100 * s_rows + 14 * (s_rows - 1)) * s; y = (big - total) / 2 - big * .03
    for t in rows:
        x = (big - width(t) * s) / 2
        letters(d, t, x + big*.008, y + big*.012, s, (0, 0, 0, 150)); letters(d, t, x, y, s, (240, 236, 229, 255))
        d.rectangle((x, y + 62*s, x + width(t)*s, y + 65.5*s), fill=(20, 18, 20, 255)) # the stencil slit
        y += 114 * s
    line_y = y - 14*s + big * .045; d.rounded_rectangle((big*.30, line_y, big*.70, line_y + big*.018), big*.01, fill=(255, 122, 53, 255))
    im.paste(bg, (0, 0), mask); return im.resize((S, S), Image.LANCZOS)
tile(1024, ['K2', 'XPC']).save(out_png)
sizes = [256, 128, 64, 48, 32, 24, 16]
imgs = [tile(n, ['K2', 'XPC'] if n >= 32 else ['K2']) for n in sizes]
imgs[0].save(out_ico, format='ICO', sizes=[(n, n) for n in sizes], append_images=imgs[1:])
for n, im in zip(sizes, imgs): im.save(out_png.replace('.png', f'_{n}.png'))
