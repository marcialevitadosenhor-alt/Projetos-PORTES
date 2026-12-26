# Gabs Horror 3D — plano de fidelidade

Objetivo: completar o porte nativo de Xbox 360 preservando integralmente a versão funcional já validada pelo usuário.

## Regras
- Não substituir a versão funcional sem comprovar compilação e regressão.
- Usar os eventos e assets originais como fonte de verdade; não inventar mecânicas.
- Fazer alterações pequenas, reversíveis e com commits frequentes.
- Não marcar recurso como concluído sem implementação e teste.

## Lacunas da auditoria
- [ ] Extrair e catalogar eventos GDevelop do pacote original, incluindo code12.js, data.js e eventos por cena.
- [ ] Implementar LossMultiplier e newLossMultiplier conforme ordem, limites e transições originais.
- [ ] Implementar HealthDrain e regras de dano/vida do original. Auditoria de `code12.js`: a variável inicia em 0; Termination define `HealthDrain=0.014625`; o evento `newDadDrainHealthValue` substitui o valor pelo argumento numérico, exceto quando recebe `skip`. O ponto de aplicação e a unidade/periodicidade do dreno ainda precisam ser localizados antes de portar.
- [ ] Completar a esquiva QT: R3 agora aciona a janela de 222 ms apenas em Termination e exibe o indicador; ainda faltam animação `hey`, áudio original e proteção da fila real de impactos.
- [ ] Implementar eventos e transições de câmera por cena.
- [ ] Integrar regras reais das cenas 3D: objetos dinâmicos, inimigos, objetivos, interações, luzes e sprites 3D.
- [ ] Completar Muddle/Suicide e efeitos visuais conforme comportamento original.
- [ ] Conferir personagens, atlas, animações, fundos, áudio e progressão de todas as fases.

## Critérios de aceite
- Registrar cada comportamento original e seus arquivos-fonte.
- Adicionar testes para cada mecânica portada.
- Compilar XEX no CI e guardar artefatos/logs.
- Executar regressão no Xbox 360 RGH antes de substituir a versão aprovada.

## Estado inicial
Auditoria identificou as lacunas acima. A lista é um plano de trabalho, não uma declaração de que os recursos já foram implementados.

## Ataques de serra do Termination (26/12/2026)
- Triangulos de alerta (1 a 4), serra (preparo e disparo), sons e esquiva portados de `QTEvents.json`, `QTFramePose` (data.js) e `code12.js`.
- Impacto 90 ms apos o disparo; sem esquiva (janela de 222 ms) a vida zera, como no original. No treino a vida nao zera.
- Esquiva em LB, RB ou R3. Ela protege apenas do impacto da serra, nao de notas perdidas ou armadilhas.
- Testes: `src/qt_test.c` (regra, mistura e todos os ataques das 6 dificuldades).
- Pendente: animacao de esquiva do BF, garras (`KB_Pincer`), gradientes de alarme. Nao testado no Xbox 360.
