#!/usr/bin/env python3
"""Arte original da launcher DON: ícone (camadas adaptativas) e fundo da tela inicial.

Inspirada no clima do jogo (arena de luta, explosão de energia, linhas de velocidade de mangá),
sem capa, logotipo ou personagens do jogo.
Inclui a marca Android Legacy (logo AL e cores do site do autor). Saída em launcher/overlay/res/drawable-nodpi/.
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


# ---- Android Legacy (marca do autor; logo "AL" do site android-legacy-site) ----
AL_CYAN = (0x64 / 255, 0xE4 / 255, 0xDC / 255)
AL_PURPLE = (0xAD / 255, 0x8A / 255, 0xFF / 255)
AL_PANEL = (0x14 / 255, 0x21 / 255, 0x2C / 255)


def al_logo(c, x, y, size):
    """Desenha o hexágono AL (viewBox 60x60 do site) em (x, y) com lado [size]."""
    c.save()
    c.translate(x, y)
    c.scale(size / 60.0, size / 60.0)
    hexp = [(30, 2), (55, 16), (55, 44), (30, 58), (5, 44), (5, 16)]
    c.new_path()
    for i, (px, py) in enumerate(hexp):
        (c.move_to if i == 0 else c.line_to)(px, py)
    c.close_path()
    c.set_source_rgb(*AL_PANEL)
    c.fill_preserve()
    g = cairo.LinearGradient(0, 0, 60, 60)
    g.add_color_stop_rgb(0, *AL_CYAN)
    g.add_color_stop_rgb(1, *AL_PURPLE)
    c.set_source(g)
    c.set_line_width(2.4)
    c.stroke()
    # "A": M14 42 25 17h6l10 25h-7l-2-6H22l-3 6z  (furo: M24 30h6l-3-8z)
    c.new_path()
    for i, (px, py) in enumerate([(14, 42), (25, 17), (31, 17), (41, 42), (34, 42), (32, 36), (22, 36), (19, 42)]):
        (c.move_to if i == 0 else c.line_to)(px, py)
    c.close_path()
    c.move_to(24, 30); c.line_to(30, 30); c.line_to(27, 22); c.close_path()
    c.set_fill_rule(cairo.FILL_RULE_EVEN_ODD)
    c.set_source_rgb(*AL_CYAN)
    c.fill()
    # "L": M39 17h6v19h7v6H39z
    c.new_path()
    for i, (px, py) in enumerate([(39, 17), (45, 17), (45, 36), (52, 36), (52, 42), (39, 42)]):
        (c.move_to if i == 0 else c.line_to)(px, py)
    c.close_path()
    c.set_source_rgb(*AL_PURPLE)
    c.fill()
    c.restore()


def al_wordmark(c, x, y, size):
    """Logo + "ANDROID LEGACY" em gradiente ciano→roxo, alinhado à esquerda em (x, y)."""
    al_logo(c, x, y, size)
    c.save()
    c.select_font_face(FONT, cairo.FONT_SLANT_NORMAL, cairo.FONT_WEIGHT_BOLD)
    c.set_font_size(size * 0.42)
    tx = x + size * 1.12
    xb, yb, w, h, *_ = c.text_extents("ANDROID LEGACY")
    ty = y + size / 2 - h / 2 - yb
    g = cairo.LinearGradient(tx, 0, tx + w, 0)
    g.add_color_stop_rgb(0, *AL_CYAN)
    g.add_color_stop_rgb(1, *AL_PURPLE)
    c.move_to(tx, ty)
    c.text_path("ANDROID LEGACY")
    c.set_source_rgba(0, 0, 0, 0.6)
    c.set_line_width(size * 0.05)
    c.stroke_preserve()
    c.set_source(g)
    c.fill()
    c.restore()


def logo_png():
    s = cairo.ImageSurface(cairo.FORMAT_ARGB32, 256, 256)
    al_logo(cairo.Context(s), 8, 8, 240)
    s.write_to_png(str(OUT / "don_al_logo.png"))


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
    al_logo(c, S / 2 - 24, S / 2 + 62, 48)  # selo Android Legacy, dentro da zona segura
    s.write_to_png(str(OUT / "don_icon_fg.png"))


def splash():
    W, H = 1920, 1080
    s = cairo.ImageSurface(cairo.FORMAT_ARGB32, W, H)
    c = cairo.Context(s)
    horizon = H * 0.62
    arena(c, W, H, horizon)
    cx, cy = W * 0.30, H * 0.50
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
    title(c, "BATTLE STADIUM", cx, cy - 160, 80, outline=6,
          fill=[(0, (1, 1, 1)), (1, (0.75, 0.85, 1))])
    title(c, "D.O.N", cx, cy + 30, 250, outline=12)
    # escurece a faixa da direita, onde ficam os botões
    g = cairo.LinearGradient(W * 0.55, 0, W * 0.75, 0)
    g.add_color_stop_rgba(0, 0, 0, 0, 0)
    g.add_color_stop_rgba(1, 0.02, 0.01, 0.03, 0.82)
    c.set_source(g)
    c.rectangle(W * 0.55, 0, W * 0.45, H)
    c.fill()
    al_wordmark(c, 48, 40, 92)
    s.write_to_png(str(OUT / "don_splash.png"))


if __name__ == "__main__":
    OUT.mkdir(parents=True, exist_ok=True)
    icon()
    splash()
    logo_png()
    print("ok:", *sorted(p.name for p in OUT.glob("don_*.png")))
