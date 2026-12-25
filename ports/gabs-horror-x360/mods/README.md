# Biblioteca de mods — Gabs Horror 3D

Esta pasta separa conteudo de mods dos arquivos originais do jogo. Cada mod deve ficar em sua propria pasta; nao misture assets de mods diferentes.

## Estrutura

- `fnf/active/vs-fanon-chara-v3/`: mod FNF atualmente autorizado para integracao.
- `fnf/future/`: mods FNF futuros, ainda desativados.
- `other/future/`: mods de outras categorias, ainda desativados.
- `_inbox/`: recebimento temporario para arquivos ainda nao classificados.

## Regras

1. Um mod por pasta, preservando a estrutura original sempre que possivel.
2. Manter assets, charts, audio, personagens, stages e scripts separados por mod.
3. Nao ativar automaticamente um mod apenas por ele estar nesta biblioteca.
4. A integracao precisa de conversor/manifesto, verificacao de formatos, licencas e testes.
5. O build atual importa somente Vs Fanon Chara V3 por meio de `GABS_FNF_CHARA_ZIP`.
6. Mods em `future/` e `_inbox/` nao entram no jogo nem no pacote final.
7. Nao guardar ZIP incompleto/corrompido como se fosse um mod instalado.

Consulte `../../MOD_IMPORT.md` para o estado e os limites da integracao FNF.
