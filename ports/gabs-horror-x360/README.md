# Gabs Horror 3D (2.4.0) - Xbox 360 RGH

Original: GDevelop (JavaScript, PixiJS/Three.js) em Electron. Nao ha codigo nativo para recompilar: o runtime precisa ser reescrito.

## Mega Update 2.0
- Notas coloridas com brilho, explosao no acerto, notas longas com borda, especiais animadas, aviso de erro.
- Menu: X graficos (ALTO/ULTRA/EXTREMO), esquerda/direita otimizacao (4 niveis), R3 atraso do audio. Salvo em config.txt.
- Fundo do menu animado (assets/menu.mp4). Cada cenario de musica carregado do seu proprio arquivo e enquadrado.
- 3D: malhas de colisao deixam de ser desenhadas e passam a ser colisao (andar; Y alterna camera livre); descarte por camera/distancia.

## Estado
- `main.c`: lista de 32 musicas, audio, notas, pontos, vida, pausa. **Ainda nao testado em console.**
- No PC: audio decodificado identico ao ffmpeg, quadro de jogo conferido, robo completa os 32 charts.
- Personagens (jogador, oponente, plateia) e cenarios 2D originais via `tools/convert_scenes.py`.
- 3D: `tools/convert_3d.py` converte os `.glb` e as posicoes do `data.js` em `wN.scn`; o XEX desenha na GPU com camera livre (Y no menu). **Nao testado em console.**
- Animacoes: so as que ja vem nos proprios `.glb` (assadas por quadro).
- Falta: logica das cenas 3D (colisao, eventos, objetos criados em tempo de execucao, luzes, sprites 3D), camera/eventos das musicas, efeitos das notas especiais.
- Menu: X alterna graficos 3D ALTO (anisotropico 2x) e ULTRA (16x, mais nitido); os dois com mipmaps. Sem antisserrilhado.
- Musicas: contagem regressiva, pausa (continuar/reiniciar/sair), tela de resultado, recordes em recordes.txt, START no menu liga o treino, LB/RB pulam pagina.
- Controles no 3D: analogicos movem/olham, LT/RT descem/sobem, A acelera, Back volta.
- Controles: direcional ou X/A/Y/B = notas; Start pausa; Back volta/sai.

## Compilar
    tools/toolchain.sh <xsdk>          # git clone https://github.com/xenosworks/xsdk
    ./build.sh <pasta Game> <xsdk>     # ou baixe o artefato GabsHorror360 do GitHub Actions

## Rodar
Copie out/GabsHorror360 (gabs.xex + data/) para o console e abra gabs.xex. O log sai em gabs.log.
