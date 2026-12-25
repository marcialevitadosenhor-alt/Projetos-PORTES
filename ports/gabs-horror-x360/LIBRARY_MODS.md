# Gerenciador de biblioteca e sistema de mods

## Gerenciador de fases — integrado ao menu

Na seleção de músicas, pressione **B** para abrir **Gerenciar fases**:
- Direcional para cima/baixo: selecionar uma fase.
- **X**: ocultar ou restaurar a fase selecionada.
- **Y**: mostrar todas as fases novamente.
- **B**: fechar e voltar à seleção.

As preferências são gravadas em `game:\\biblioteca.txt`, com uma linha `H|nome-da-faixa` para cada faixa oculta. Ocultar não remove áudio, chart, fase nem recordes. Os recordes continuam associados ao nome original da música mesmo quando a lista visível é filtrada.

A exclusão permanente não está habilitada. Conteúdo original nunca deve ser apagado pelo gerenciador; remoção de mods deve ser limitada à pasta do próprio mod, com confirmação.

## Sistema de mods — próximo estágio

A estrutura de diretórios está reservada em `game:\\mods\\`, mas o scanner de pastas e o carregamento dinâmico ainda não estão integrados ao runtime. O XEX precisará receber esse carregador uma vez; depois, mods de formatos compatíveis poderão ser adicionados sem recompilar o executável.

## Segurança

- O runtime não deve executar Lua/HScript ou código nativo fornecido por mods.
- Metadados e caminhos precisam ser validados antes de abrir arquivos.
- Mods inválidos/incompatíveis devem ser ignorados sem impedir o jogo de iniciar.
