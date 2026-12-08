# AutoPort Android — versão 0.1.0

Primeiro protótipo funcional: seleciona uma pasta de jogo no Android, percorre arquivos e procura indicadores conhecidos de engines e formatos.

## Limites desta versão
- Não converte nem modifica jogos.
- A identificação por extensão/nome é apenas uma hipótese.
- Para esta versão, selecione a pasta já extraída. A análise interna de ZIP/7Z será adicionada depois.
- Compilação para PS3 e Xbox 360 exige toolchains e ambientes oficiais/autorizados. O APK não substitui essas ferramentas.

## Gerar APK pela nuvem
1. Crie um repositório GitHub vazio.
2. Envie todo o conteúdo desta pasta para a branch `main`.
3. Abra a aba Actions.
4. Execute `Build AutoPort APK` (ou faça um push).
5. Baixe o artefato `AutoPort-debug` da execução concluída.

## Próximas etapas
1. Leitura profunda de ZIP e 7Z.
2. Inventário de dependências e arquitetura.
3. Relatório exportável.
4. Mapeador de teclado/controle.
5. Plano de port por plataforma.
6. Integração GitHub com autorização segura.
