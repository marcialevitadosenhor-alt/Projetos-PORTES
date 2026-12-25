# Importacao do mod Vs Fanon Chara V3 (Xbox 360)

## Biblioteca organizada para expansao
A pasta `mods/` separa os conteudos por categoria e por mod: `fnf/active/vs-fanon-chara-v3/` reserva o mod atual; `fnf/future/` recebe futuros mods FNF; `other/future/` recebe outras categorias; e `_inbox/` serve apenas para arquivos ainda nao classificados. Nada em `future/` ou `_inbox/` entra automaticamente no build. Consulte `mods/README.md` antes de adicionar conteudo.

## Escopo
A integracao ativa inclui somente **Vs Fanon Chara V3**. Vs Sonic.EXE foi cancelado por problemas no arquivo recebido e nao deve ser incluido no build, catalogo ou pacote do jogo.

## Conversao implementada
`tools/import_fnf_mods.py`:
- Converte charts padrao Kade/Psych para CHR1 com registros de 12 bytes.
- Separa nome exibido e ID do chart, gerando IDs unicos curtos para o catalogo do Xbox.
- Extrai Inst.ogg e Voices.ogg quando disponivel, mistura as vozes com a instrumental e converte para WAV IMA ADPCM estereo 48 kHz, bloco de 256 bytes, formato lido pelo runtime.
- Gera `fnf-*.chr`, `fnf-*.wav`, `songs.txt` e `mods_manifest.json` diretamente em `mods/fnf/active/vs-fanon-chara-v3/`.
- Hurt Note, Suicide, Muddle e Majin sao mapeados para tipos nativos. GF Sing e preservado como evento CHR1 e aciona a animacao da GF. No Animation/No Anim Note e preservado como evento CHR1 e suprime a animacao de canto do jogador ao acertar a nota. Static, StaticAlt, Alt Anim Note, NOTE_karma, NOTE_hate e mini knife continuam identificados no manifesto para reimplementacao.

## Validacao local do Fanon Chara
- 13 charts e 28.192 notas convertidos.
- 12 charts passaram na simulacao automatica sem erros.
- Musophobia (impossible) gerou 190 notas nao acertadas na simulacao de 16 ms por causa de densidade/empilhamento; fica como aviso de revisao, nao como arquivo corrompido.
- As 13 faixas OGG foram convertidas em teste local para WAV IMA ADPCM; tamanho agregado aproximado de 135 MB.
- Uma faixa com vozes foi decodificada e o WAV resultante confirmou formato IMA ADPCM, 2 canais, 48 kHz e bloco de 256 bytes.

## Integracao no runtime
O scanner do XEX procura `mods/<categoria>/active/<id>/songs.txt`. O importador grava o manifesto de quatro campos (nome exibido, base do audio, numero da cena e ID do chart), mais WAV e CHR no mesmo diretorio ativo. O build copia a estrutura de pastas e, quando o ZIP local e fornecido, preenche `mods/fnf/active/vs-fanon-chara-v3/`. As musicas usam o palco padrao (`scene=-1`) enquanto os stages especificos nao forem convertidos.

Para incluir somente o Fanon Chara no build:
```sh
GABS_FNF_CHARA_ZIP="/caminho/Vs Fanon Chara V3.zip" ./build.sh "/caminho/Game original" "/caminho/xsdk"
```

## Ainda pendente
- Personagens, spritesheets/XML, cenarios/stages, videos, shaders, cutscenes e eventos customizados ainda nao foram portados.
- Scripts Lua/HScript nao sao executados; suas mecanicas precisam ser auditadas e reimplementadas em C.
- GF Sing tem acionamento de animacao da GF implementado. No Animation/No Anim Note impede a animacao de canto do jogador ao acertar a nota. Isso nao reproduz todos os efeitos originais do mod; os demais tipos customizados listados no manifesto ainda nao possuem comportamento equivalente.
- Musophobia (impossible) precisa de revisao da simulacao de notas densas.
- Nao houve teste fisico no Xbox 360. Compilacao e simulacao nao substituem esse teste.

Os arquivos binarios do mod sao fornecidos ao build pelo ZIP local; o repositorio conserva o importador e a documentacao, nao o ZIP original.
