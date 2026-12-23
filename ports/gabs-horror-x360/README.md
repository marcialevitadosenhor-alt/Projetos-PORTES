# Gabs Horror 3D (2.4.0) - Xbox 360 RGH

Original: GDevelop (JavaScript, PixiJS/Three.js) em Electron. Nao ha codigo nativo para recompilar: o runtime precisa ser reescrito.

## Estado
- Feito: XEX nativo (xsdk 9e6de98, GCC 14.2) que mostra o fundo e os botoes originais do launcher; direcional troca, Back sai.
- Testado: composicao da imagem no PC. **XEX compilado, NAO testado em console nem em emulador.**
- Falta: texto, audio, acoes dos botoes, 47 cenas, eventos, 3D (735 GLB), compressao de texturas (~1,9 GB em DXT5; o console tem 512 MB, exige carga por cena).

## Compilar
    tools/toolchain.sh <xsdk>          # git clone https://github.com/xenosworks/xsdk
    ./build.sh <pasta Game> <xsdk>

## Rodar
Copie dist/GabsHorror360 (gabs.xex + data/) para o console e abra gabs.xex. O log sai em gabs.log.

## Jogo de ritmo (em andamento)
- `tools/convert_songs.py`: converte 31 charts para `.chr` e as musicas `.aac` para IMA ADPCM.
- `src/rhythm.h`: notas, pontuacao e vida. `src/host_test.c`: robo completou os 31 charts no PC (0 erros).
- **Ainda nao ligado ao XEX**: `main.c` continua sendo so o menu. Falta audio no console, desenho das notas e selecao de musica.
- Notas Suicide/Muddle/Majin ainda se comportam como normais.
