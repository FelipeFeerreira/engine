#pragma once
// Texto numérico com 7 segmentos desenhados em quads. Sem fonte TTF, sem atlas de
// glifos: é o mínimo para ter placar na tela e cabe no critério do M2.
//
// A geometria roda em unidades normalizadas (largura 1, altura 2, de -1 a 1) e é
// multiplicada pela altura pedida, então o mesmo código serve para qualquer tamanho.
#include "render/IRenderer.h"
#include "render/camera2d.h"

namespace eng {

// Máscara de 7 bits: bit0=a (topo), 1=b (dir. cima), 2=c (dir. baixo), 3=d (base),
// 4=e (esq. baixo), 5=f (esq. cima), 6=g (meio). Fora de 0..9 devolve 0 (nada).
int digit_segments(int digit);

// Desenha um dígito e devolve quantos quads emitiu (0 para dígito inválido).
int draw_digit(IRenderer& r, int digit, Vec2 center, float height, Color c, TextureId tex,
               UvRect quadra_branca);

// Desenha um inteiro (0..9999) alinhado pelo centro. Devolve os quads emitidos.
int draw_number(IRenderer& r, int value, Vec2 center, float height, Color c, TextureId tex,
                UvRect quadra_branca, float spacing = 0.35f);

}  // namespace eng
