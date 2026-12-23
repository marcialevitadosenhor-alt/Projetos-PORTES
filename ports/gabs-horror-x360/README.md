# Gabs Horror 3D (2.4.0) - Xbox 360 RGH

Original: GDevelop (JavaScript, PixiJS/Three.js) em Electron. Nao ha codigo nativo para recompilar: o runtime precisa ser reescrito.

## Estado
- `main.c`: lista de 32 musicas, audio, notas, pontos, vida, pausa. **Ainda nao testado em console.**
- No PC: audio decodificado identico ao ffmpeg, quadro de jogo conferido, robo completa os 32 charts.
- Personagens (jogador, oponente, plateia) e cenarios 2D originais via `tools/convert_scenes.py`.
- Falta: cenas 3D, eventos de camera, efeitos Suicide/Muddle/Majin.
- Controles: direcional ou X/A/Y/B = notas; Start pausa; Back volta/sai.

## Compilar
    tools/toolchain.sh <xsdk>          # git clone https://github.com/xenosworks/xsdk
    ./build.sh <pasta Game> <xsdk>     # ou baixe o artefato GabsHorror360 do GitHub Actions

## Rodar
Copie out/GabsHorror360 (gabs.xex + data/) para o console e abra gabs.xex. O log sai em gabs.log.
