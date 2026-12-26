# Gerenciador de biblioteca e sistema de mods

## Gerenciador de fases — integrado ao menu

Na selecao de musicas, pressione **B** para abrir **Gerenciar fases**:
- Direcional para cima/baixo: selecionar uma faixa.
- **X**: ocultar ou restaurar a faixa selecionada.
- **Y**: restaurar todas as faixas.
- **B**: fechar e voltar a selecao.

As preferencias ficam em `hdd:\\gabs_horror_biblioteca.txt`, com uma linha `H|nome-da-faixa` para cada faixa oculta. Ocultar nao remove audio, chart, fase nem recordes; os recordes continuam associados ao nome original. A exclusao permanente nao esta habilitada.

## Sistema de mods por pastas — carregador integrado

O XEX procura mods em:

```
game:\\mods\\<categoria>\\active\\<id>\\songs.txt
```

Cada pasta de mod ativo contem o manifesto `songs.txt` e os respectivos arquivos de audio/chart. O manifesto aceita:
- `nome|audio|cena` (formato legado);
- `nome|audio|cena|chart`;
- `nome|audio|cena|chart|arquivo.scn` (associa uma fase 3D).

Audio e chart sao procurados no diretorio do proprio mod. Os identificadores de categoria, mod, audio e chart sao validados; caminhos com barras, traversal e nomes fora do conjunto permitido sao rejeitados. Entradas duplicadas sao ignoradas. O carregador limita o catalogo total a 64 musicas e nao executa codigo fornecido por mods.

Mods compativeis com esses formatos podem ser adicionados na pasta sem recompilar o XEX. Isso nao significa compatibilidade universal: mods de PC que dependam de Lua/HScript, eventos customizados, formatos de audio/chart diferentes, shaders, personagens ou stages especificos precisam de conversao e implementacao antes de funcionar.

## Seguranca e limites

- O runtime nao executa Lua/HScript nem codigo nativo fornecido por mods.
- Metadados e nomes de arquivos sao validados antes de abrir arquivos.
- Mods invalidos ou incompativeis sao ignorados sem impedir o jogo de iniciar.
- A leitura do manifesto e o catalogo por pastas estao implementados no codigo; a compatibilidade deve ser confirmada com cada mod e ainda requer teste em Xbox 360 fisico.
