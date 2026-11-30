# v0.1 — Pong jogável feito com a engine

Primeira versão publicada. O que ela prova: um jogo completo — física simples, placar,
IA, telas de início e fim — rodando em cima de uma engine escrita do zero em C++20 e
OpenGL 4.6.

## O que está aqui

- **Pong (P1)**: partida até 5 pontos, AABB, placar em 7 segmentos, IA com atraso de
  reação, modos janela e `--headless`, resultado determinístico.
- **Engine**: sprite batch 2D, malhas 3D com sombra, glTF com skin e animação, PBR
  metallic-roughness com GGX, pipeline linear com ACES e gama exata, editor ImGui com
  cena JSON, gizmo e undo/redo.
- **Demo 3D** jogável (`demo`) e o **editor** (`editor`).

## Números medidos (Intel UHD 630, Mesa 26.0.8)

| Medida | Valor |
|---|---|
| Partida do Pong | 5x0 em **5049 ticks** (~84 s a 60 Hz) |
| Pong | **1 draw call** e **237 sprites** por quadro |
| Loop de lógica, Release, sem GPU | 5049 ticks em **66 ms** |
| Suítes | **561** verificações de lógica e **208** de GL |
| Binário jogável (Release, GL + editor) | **2.194.008 B** |
| Binário do CI (Release, sem SDL3, headless) | **783.048 B** |

## Artefato anexado

`engine-linux-x86_64-release.tar.gz` — build de Release feito pelo CI. **É o binário
headless**: o runner do GitHub não tem SDL3, então não há janela, OpenGL nem Pong com
render nesse artefato. Ele roda `--headless` (suítes, bench lógico, partidas
determinísticas) e serve como prova de que o repositório compila limpo fora desta máquina.

Para jogar com janela, compile localmente (instruções no README) — o binário jogável não é
publicado aqui.

## Como rodar o artefato

```sh
tar -xzf engine-linux-x86_64-release.tar.gz
./engine_tests          # 561/561
./engine game --headless 20000 --to-end   # 5x0 em 5049 ticks
```

## Limites conhecidos

Sem IBL, bloom, MSAA ou áudio; uma luz com sombra e sem cascatas; física só de AABB num
plano; janela e OpenGL só são verificados em máquina com display. A lista completa está em
[`PORTFOLIO.md`](../PORTFOLIO.md).
