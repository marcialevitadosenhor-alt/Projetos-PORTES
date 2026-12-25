# Importacao dos mods FNF (Xbox 360)

## Estado real dos arquivos
- Vs Fanon Chara V3: ZIP recebido, integridade validada e conteudo extraido.
- Vs Sonic.Exe Final: houve um novo envio, mas a copia acessivel nesta sessao continua sem o diretorio central ZIP (nao abre como ZIP valido). Nenhum chart/audio foi extraido deste novo envio; nao registrar as faixas como integradas. O arquivo binario original tambem nao foi enviado ao GitHub: o conector disponivel so grava arquivos de texto e nao suporta upload binario/LFS.
- O importador aceita cada mod separadamente, para permitir avancar com o Fanon enquanto o Sonic.EXE e recuperado.

## Conversao implementada
`tools/import_fnf_mods.py`:
- Converte charts padrao Kade/Psych para CHR1 com registros de 12 bytes.
- Separa nome exibido e ID do chart, gerando IDs unicos curtos para o catalogo do Xbox.
- Extrai Inst.ogg e Voices.ogg quando disponivel, mistura as vozes com a instrumental e converte para WAV IMA ADPCM estereo 48 kHz, bloco de 256 bytes, formato lido pelo runtime.
- Gera `fnf-*.chr`, `fnf-*.wav`, `mods_songs.txt` e `mods_manifest.json`.
- Tipos conhecidos Hurt Note, Suicide, Muddle e Majin sao mapeados para os tipos nativos correspondentes. Tipos proprios como Static, GF Sing, StaticAlt, Alt Anim Note, NOTE_karma, NOTE_hate e mini knife ficam identificados no manifesto para reimplementacao.

## Validacao local do Fanon Chara
- 13 charts e 28.192 notas convertidos.
- 12 charts passaram na simulacao automatica sem erros.
- Musophobia (impossible) gerou 190 notas nao acertadas na simulacao de 16 ms por causa de densidade/empilhamento; fica como aviso de revisao, nao como arquivo corrompido.
- As 13 faixas OGG foram convertidas em teste local para WAV IMA ADPCM; tamanho agregado aproximado de 135 MB.
- Uma faixa com vozes foi decodificada e o WAV resultante confirmou formato IMA ADPCM, 2 canais, 48 kHz e bloco de 256 bytes.

## Integracao no runtime
- O catalogo de musicas aceita quatro campos: nome exibido, base do audio, numero da cena e ID do chart. Linhas antigas de tres campos continuam compativeis.
- O build acrescenta as faixas importadas a `songs.txt`; as musicas usam o palco padrao enquanto o stage especifico nao for convertido.
- Passe um ou ambos os ZIPs ao build:
```sh
GABS_FNF_CHARA_ZIP="/caminho/Vs Fanon Chara V3.zip" ./build.sh "/caminho/Game original" "/caminho/xsdk"
GABS_FNF_SONIC_ZIP="/caminho/Vs Sonic.Exe Final.zip" ./build.sh "/caminho/Game original" "/caminho/xsdk"
```

## Ainda pendente
- O ZIP Sonic.EXE precisa ser disponibilizado novamente em um arquivo ZIP valido antes da conversao. O upload atual nao pode ser arquivado no repositorio por esta via.
- Personagens, spritesheets/XML, cenarios/stages, videos, shaders, cutscenes e eventos customizados ainda nao foram portados.
- Scripts Lua/HScript nao sao executados; suas mecanicas precisam ser auditadas e reimplementadas em C.
- Tipos customizados listados no manifesto ainda nao possuem comportamento visual ou gameplay equivalente.
- Nao houve teste fisico no Xbox 360. Compilacao e simulacao nao substituem esse teste.

Os ZIPs originais nao sao adicionados automaticamente ao repositorio nem substituem assets do Gabs Horror 3D. O repositorio conserva o importador e este registro de estado; os binarios originais ainda precisam ser adicionados por um canal de upload binario.
