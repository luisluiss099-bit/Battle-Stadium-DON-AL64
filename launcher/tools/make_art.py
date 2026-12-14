#!/usr/bin/env python3
"""Arte original da launcher DON: ícone (camadas adaptativas) e fundo da tela inicial.

Inspirada no clima do jogo (arena de luta, explosão de energia, linhas de velocidade de mangá),
sem capa, logotipo ou personagens. Saída em launcher/overlay/res/drawable-nodpi/.
"""
import math
import pathlib
import random

import cairocffi as cairo

OUT = pathlib.Path(__file__).resolve().parent.parent / "overlay/res/drawable-nodpi"
FONT = "DejaVu Sans"


def burst(c, cx, cy, r_in, r_out, points, rot=0.0, jitter=0.0, seed=1):
    rnd = random.Random(seed)
    c.new_path()
    for i in range(points * 2):
        a = rot + math.pi * i / points
        r = (r_out if i % 2 == 0 else r_in) * (1 + rnd.uniform(-jitter, jitter))
        x, y = cx + r * math.cos(a), cy + r * math.sin(a)
        (c.move_to if i == 0 else c.line_to)(x, y)
    c.close_path()


def speed_lines(c, cx, cy, r0, r1, n, rgba, width, seed=7):
    rnd = random.Random(seed)
    c.set_source_rgba(*rgba)
    for _ in range(n):
        a = rnd.uniform(0, 2 * math.pi)
        w = rnd.uniform(0.2, 1.0) * width
        ra, rb = r0 * rnd.uniform(0.9, 1.3), r1
        c.new_path()
        c.move_to(cx + ra * math.cos(a), cy + ra * math.sin(a))
        c.line_to(cx + rb * math.cos(a + w), cy + rb * math.sin(a + w))
        c.line_to(cx + rb * math.cos(a - w), cy + rb * math.sin(a - w))
        c.close_path()
        c.fill()


def energy(c, cx, cy, r_out, scale=1.0):
    # camadas da explosão: vermelho → laranja → amarelo → branco
    layers = [
        (1.00, (0.85, 0.12, 0.08, 1), 14, 0.18, 3),
        (0.80, (1.00, 0.45, 0.05, 1), 12, 0.20, 5),
        (0.60, (1.00, 0.80, 0.15, 1), 10, 0.22, 9),
        (0.38, (1.00, 0.97, 0.80, 1), 9, 0.15, 11),
    ]
    for k, rgba, pts, jit, seed in layers:
        burst(c, cx, cy, r_out * k * 0.55, r_out * k, pts, rot=seed * 0.37, jitter=jit, seed=seed)
        c.set_source_rgba(*rgba)
        c.fill()


def title(c, text, cx, cy, size, skew=-0.18, fill=None, outline=12):
    c.save()
    c.select_font_face(FONT, cairo.FONT_SLANT_NORMAL, cairo.FONT_WEIGHT_BOLD)
    c.set_font_size(size)
    xb, yb, w, h, *_ = c.text_extents(text)
    m = cairo.Matrix(1, 0, skew, 1, cx, cy)
    c.transform(m)
    c.move_to(-w / 2 - xb + h * 0.1, -h / 2 - yb)
    c.text_path(text)
    path = c.copy_path()
    # contorno preto grosso + contorno branco interno (estilo título de mangá)
    c.set_line_join(cairo.LINE_JOIN_ROUND)
    c.set_source_rgba(0.05, 0.02, 0.02, 1)
    c.set_line_width(outline * 2.2)
    c.stroke_preserve()
    c.set_source_rgba(1, 1, 1, 1)
    c.set_line_width(outline)
    c.stroke_preserve()
    g = cairo.LinearGradient(0, -h / 2, 0, h / 2)
    for stop, rgb in fill or [(0, (1.0, 0.95, 0.35)), (0.55, (1.0, 0.62, 0.05)), (1, (0.85, 0.18, 0.05))]:
        g.add_color_stop_rgb(stop, *rgb)
    c.new_path()
    c.append_path(path)
    c.set_source(g)
    c.fill()
    c.restore()


def arena(c, w, h, horizon):
    # céu noturno do estádio
    sky = cairo.LinearGradient(0, 0, 0, horizon)
    sky.add_color_stop_rgb(0, 0.03, 0.04, 0.14)
    sky.add_color_stop_rgb(1, 0.10, 0.16, 0.42)
    c.set_source(sky)
    c.rectangle(0, 0, w, horizon)
    c.fill()
    # holofotes
    for x, a in ((w * 0.12, 0.35), (w * 0.88, -0.35)):
        g = cairo.LinearGradient(x, 0, x + a * h, horizon)
        g.add_color_stop_rgba(0, 1, 1, 0.9, 0.35)
        g.add_color_stop_rgba(1, 1, 1, 0.9, 0.0)
        c.new_path()
        c.move_to(x - 20, 0)
        c.line_to(x + 20, 0)
        c.line_to(x + a * h + w * 0.16, horizon)
        c.line_to(x + a * h - w * 0.16, horizon)
        c.close_path()
        c.set_source(g)
        c.fill()
    # arquibancada (silhuetas)
    rnd = random.Random(3)
    c.set_source_rgba(0.02, 0.03, 0.08, 1)
    c.new_path()
    c.move_to(0, horizon)
    x = 0
    while x < w:
        c.line_to(x, horizon - h * 0.06 - rnd.uniform(0, h * 0.03))
        x += rnd.uniform(6, 16)
    c.line_to(w, horizon)
    c.close_path()
    c.fill()
    # piso da arena em perspectiva
    floor = cairo.LinearGradient(0, horizon, 0, h)
    floor.add_color_stop_rgb(0, 0.30, 0.18, 0.10)
    floor.add_color_stop_rgb(1, 0.10, 0.05, 0.03)
    c.set_source(floor)
    c.rectangle(0, horizon, w, h - horizon)
    c.fill()
    c.set_source_rgba(1, 0.85, 0.5, 0.10)
    c.set_line_width(2)
    vx = w / 2
    for i in range(-14, 15):
        c.move_to(vx + i * w * 0.012, horizon)
        c.line_to(vx + i * w * 0.16, h)
    for j in range(1, 9):
        y = horizon + (h - horizon) * (j / 8) ** 1.8
        c.move_to(0, y)
        c.line_to(w, y)
    c.stroke()


def icon():
    S = 432  # 108dp a 4x
    # fundo
    s = cairo.ImageSurface(cairo.FORMAT_ARGB32, S, S)
    c = cairo.Context(s)
    g = cairo.RadialGradient(S / 2, S / 2, 10, S / 2, S / 2, S * 0.75)
    g.add_color_stop_rgb(0, 0.20, 0.32, 0.85)
    g.add_color_stop_rgb(1, 0.03, 0.05, 0.20)
    c.set_source(g)
    c.paint()
    speed_lines(c, S / 2, S / 2, S * 0.18, S, 70, (1, 1, 1, 0.16), 0.022)
    s.write_to_png(str(OUT / "don_icon_bg.png"))
    # frente (zona segura: círculo de 66dp → raio 132 px)
    s = cairo.ImageSurface(cairo.FORMAT_ARGB32, S, S)
    c = cairo.Context(s)
    energy(c, S / 2, S / 2 - 4, 138)
    title(c, "D.O.N", S / 2, S / 2 + 4, 66, outline=5)
    s.write_to_png(str(OUT / "don_icon_fg.png"))


def splash():
    W, H = 1920, 1080
    s = cairo.ImageSurface(cairo.FORMAT_ARGB32, W, H)
    c = cairo.Context(s)
    horizon = H * 0.62
    arena(c, W, H, horizon)
    cx, cy = W * 0.36, H * 0.50
    speed_lines(c, cx, cy, 160, W * 1.2, 140, (1, 0.95, 0.8, 0.10), 0.012)
    energy(c, cx, cy, 380)
    # anel de choque
    c.set_source_rgba(1, 1, 1, 0.55)
    c.set_line_width(10)
    c.save()
    c.translate(cx, cy + 210)
    c.scale(1, 0.22)
    c.arc(0, 0, 520, 0, 2 * math.pi)
    c.restore()
    c.stroke()
    title(c, "BATTLE STADIUM", cx, cy - 175, 92, outline=6,
          fill=[(0, (1, 1, 1)), (1, (0.75, 0.85, 1))])
    title(c, "D.O.N", cx, cy + 30, 300, outline=14)
    # escurece a faixa da direita, onde ficam os botões
    g = cairo.LinearGradient(W * 0.55, 0, W * 0.75, 0)
    g.add_color_stop_rgba(0, 0, 0, 0, 0)
    g.add_color_stop_rgba(1, 0.02, 0.01, 0.03, 0.82)
    c.set_source(g)
    c.rectangle(W * 0.55, 0, W * 0.45, H)
    c.fill()
    s.write_to_png(str(OUT / "don_splash.png"))


if __name__ == "__main__":
    OUT.mkdir(parents=True, exist_ok=True)
    icon()
    splash()
    print("ok:", *sorted(p.name for p in OUT.glob("don_*.png")))
