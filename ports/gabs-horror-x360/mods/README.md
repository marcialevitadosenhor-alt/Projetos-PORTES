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


## Mods externos em tempo de execucao

O XEX agora procura mods ativos neste formato:

```text
mods/
  <categoria>/
    active/
      <id-do-mod>/
        songs.txt
        <audio>.wav
        <chart>.chr
        s<numero>.bg
        s<numero>.spr
```

Cada linha de `songs.txt` usa o formato:

```text
Nome da musica|arquivo de audio sem extensao|numero da cena|arquivo do chart sem extensao
```

O campo do chart pode ser omitido; nesse caso, o nome da musica e usado. Os nomes de categoria, mod, audio e chart aceitam somente letras, numeros, hifen e sublinhado. Cada mod ativo precisa trazer seus proprios WAV e CHR; para cenas, tambem precisa trazer os arquivos de cena correspondentes. O limite total atual e de 64 musicas, incluindo as originais.

O scanner carrega somente pastas dentro de `active/`; pastas `future/`, `_inbox/` e diretorios sem `songs.txt` sao ignorados. Esse carregador suporta musicas, charts e cenas ja compativeis com o motor. Ele nao executa Lua/HScript, nao converte automaticamente mecanicas novas, personagens, shaders ou stages de outros motores.

**Importante:** a pasta reservada de Vs Fanon Chara V3 ainda contem apenas documentacao. O scanner de pastas nao significa que os assets do ZIP estejam instalados. A importacao de Fanon no build continua dependendo do arquivo ZIP fornecido ao processo de compilacao.
