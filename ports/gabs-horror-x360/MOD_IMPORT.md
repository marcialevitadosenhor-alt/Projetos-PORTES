# Importacao dos mods FNF (Xbox 360)

## Fontes recebidas
- Vs Sonic.Exe Final: ZIP validado; 11 charts padrao encontrados.
- Vs Fanon Chara V3: ZIP validado; 13 charts padrao encontrados.

## Conversao adicionada
`tools/import_fnf_mods.py` converte notas padrao de charts Kade/Psych para o formato CHR1 que o porte ja carrega. Os arquivos resultantes ficam em `data/mods/*.chr`, e `data/mods_manifest.json` registra a origem, quantidade de notas e itens que exigem tratamento manual.

No build, passe os dois caminhos por variaveis de ambiente:
```sh
GABS_FNF_SONIC_ZIP="/caminho/Vs Sonic.Exe Final.zip" \
GABS_FNF_CHARA_ZIP="/caminho/Vs Fanon Chara V3.zip" \
./build.sh "/caminho/Game original" "/caminho/xsdk"
```
O build roda o simulador de charts tambem nos CHR1 importados.

## Limites atuais — nao confundir conversao com integracao jogavel
- Esta etapa converteu/automatizou somente a estrutura padrao das notas (tempo, faixa, lado e duracao de hold).
- Os 24 charts identificados foram convertidos em teste local: 11 Sonic.EXE e 13 Fanon Chara.
- As faixas convertidas do Fanon passam a ser adicionadas a `songs.txt` e ao menu de musicas; o runtime separa nome exibido e ID do chart. A cena usa o palco padrao enquanto o stage especifico nao for convertido.
- Audio OGG, vozes, spritesheets/XML, personagens, cenarios, videos, eventos customizados, shaders, cutscenes e scripts Lua/HScript nao foram portados nesta etapa.
- Nenhum script do mod e executado. Mecanicas de Lua/HScript precisam ser reimplementadas em C apos auditoria individual.
- O formato CHR1 tem quatro faixas por lado; charts com formatos especiais, eventos ou notetypes customizados precisam de conversao manual.
- Compilacao e simulacao de charts nao substituem teste real no Xbox 360.

Os ZIPs originais nao sao copiados para o repositorio nem alteram os assets originais do Gabs Horror 3D.
