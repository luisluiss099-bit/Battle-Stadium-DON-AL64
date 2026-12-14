#!/usr/bin/env python3
"""Gera as skins de botões "Xbox" e "Nintendo" da launcher DON (arte original, só formas e letras).

Saída: launcher/overlay/assets/controller_skins/don_<estilo>/ic_controller_<botão>_button.png
no formato de skin do ARMSX2 (ControllerSkinStore). Botões sem imagem usam a arte padrão.

Posições no PS2: cross = baixo, circle = direita, square = esquerda, triangle = cima.
"""
import math
import pathlib
import sys

import cairocffi as cairo

OUT = pathlib.Path(__file__).resolve().parent.parent / "overlay/assets/controller_skins"
FONT = "DejaVu Sans"

STYLES = {
    # Xbox: A baixo (verde), B direita (vermelho), X esquerda (azul), Y cima (amarelo)
    "don_xbox": {
        "cross": ("A", (0.36, 0.78, 0.30)),
        "circle": ("B", (0.92, 0.27, 0.24)),
        "square": ("X", (0.20, 0.52, 0.95)),
        "triangle": ("Y", (0.98, 0.80, 0.18)),
        "start": "menu",
        "select": "view",
    },
    # Nintendo: B baixo, A direita, Y esquerda, X cima (letras claras sobre botão escuro)
    "don_nintendo": {
        "cross": ("B", (0.92, 0.92, 0.92)),
        "circle": ("A", (0.92, 0.92, 0.92)),
        "square": ("Y", (0.92, 0.92, 0.92)),
        "triangle": ("X", (0.92, 0.92, 0.92)),
        "start": "plus",
        "select": "minus",
    },
}


def face(path, letter, rgb):
    s = cairo.ImageSurface(cairo.FORMAT_ARGB32, 512, 512)
    c = cairo.Context(s)
    # corpo do botão: disco escuro com leve gradiente e aro colorido
    g = cairo.RadialGradient(220, 200, 40, 256, 256, 250)
    g.add_color_stop_rgba(0, 0.22, 0.22, 0.24, 0.92)
    g.add_color_stop_rgba(1, 0.07, 0.07, 0.08, 0.92)
    c.arc(256, 256, 244, 0, 2 * math.pi)
    c.set_source(g)
    c.fill_preserve()
    c.set_line_width(10)
    c.set_source_rgba(*rgb, 0.55)
    c.stroke()
    # letra
    c.select_font_face(FONT, cairo.FONT_SLANT_NORMAL, cairo.FONT_WEIGHT_BOLD)
    c.set_font_size(300)
    xb, yb, w, h, *_ = c.text_extents(letter)
    c.move_to(256 - w / 2 - xb, 256 - h / 2 - yb)
    c.set_source_rgba(*rgb, 1)
    c.show_text(letter)
    s.write_to_png(str(path))


def pill(path, icon):
    s = cairo.ImageSurface(cairo.FORMAT_ARGB32, 512, 256)
    c = cairo.Context(s)
    r = 118
    c.new_sub_path()
    c.arc(10 + r, 128, r, math.pi / 2, 3 * math.pi / 2)
    c.arc(502 - r, 128, r, -math.pi / 2, math.pi / 2)
    c.close_path()
    c.set_source_rgba(0.12, 0.12, 0.13, 0.9)
    c.fill_preserve()
    c.set_line_width(6)
    c.set_source_rgba(1, 1, 1, 0.35)
    c.stroke()
    c.set_source_rgba(0.95, 0.95, 0.95, 1)
    c.set_line_cap(cairo.LINE_CAP_ROUND)
    c.set_line_width(22)
    if icon == "menu":  # três linhas
        for y in (88, 128, 168):
            c.move_to(196, y)
            c.line_to(316, y)
        c.stroke()
    elif icon == "view":  # dois retângulos sobrepostos
        c.set_line_width(16)
        c.rectangle(186, 78, 96, 72)
        c.stroke()
        c.rectangle(230, 112, 96, 72)
        c.set_source_rgba(0.12, 0.12, 0.13, 1)
        c.fill_preserve()
        c.set_source_rgba(0.95, 0.95, 0.95, 1)
        c.stroke()
    elif icon == "plus":
        c.set_line_width(28)
        c.move_to(196, 128)
        c.line_to(316, 128)
        c.move_to(256, 68)
        c.line_to(256, 188)
        c.stroke()
    elif icon == "minus":
        c.set_line_width(28)
        c.move_to(196, 128)
        c.line_to(316, 128)
        c.stroke()
    s.write_to_png(str(path))


def main():
    for style, spec in STYLES.items():
        d = OUT / style
        d.mkdir(parents=True, exist_ok=True)
        for key, value in spec.items():
            p = d / f"ic_controller_{key}_button.png"
            if isinstance(value, tuple):
                face(p, *value)
            else:
                pill(p, value)
            print(p.relative_to(OUT.parent.parent.parent))


if __name__ == "__main__":
    sys.exit(main())
