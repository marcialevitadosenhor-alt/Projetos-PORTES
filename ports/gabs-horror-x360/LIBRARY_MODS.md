# Gerenciador de biblioteca — implementação em etapas

O formato de preferências do catálogo está definido em `game:\\biblioteca.txt`.
Cada linha `H|nome-da-faixa` marca uma faixa como oculta. A ausência da linha significa visível.
O arquivo não apaga áudio, chart, fase nem recordes.

## Segurança e comportamento esperado
- Ocultar é reversível e é a ação padrão.
- Restaurar remove a marca de ocultação; restaurar tudo limpa as marcações.
- Exclusão permanente de conteúdo não deve ser habilitada para conteúdo original.
- A exclusão de mods, quando implementada, só poderá atuar dentro da pasta do próprio mod, após confirmação.
- Entradas desconhecidas/corrompidas são ignoradas; a biblioteca nunca executa scripts fornecidos por mods.

## Estado técnico
- `src/library.h`: funções portáveis para carregar/salvar preferências, contar e mapear faixas visíveis e alternar ocultação.
- `src/library_test.c`: teste host de persistência, mapeamento e reversibilidade.
- **Ainda pendente:** ligar essas funções à interface/controlador do menu Xbox e integrar o scanner de mods ao carregamento de músicas. A presença deste módulo, isoladamente, não significa que os controles já estejam disponíveis no jogo.
