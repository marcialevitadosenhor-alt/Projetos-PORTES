# Regras originais verificadas — Vs Gabs Gameplay

Fonte: `Gabs Horror 3D/Game/code12.js`, extraído do artefato `codigo-do-jogo` publicado pelo próprio repositório. Os números abaixo são literais encontrados nos eventos GDevelop, não estimativas.

## Multiplicadores de vida

- O evento `newLossMultiplier` atualiza `LossMultiplier` da cena e a variável global de perda.
- O evento `newHealthGainMultiplier` atualiza `GainMultiplier` da cena e a variável global de ganho.
- O evento `newDadDrainHealthValue` atualiza `HealthDrain`, exceto quando `Value1 == "skip"`.
- Na configuração `normal` observada no bloco de Termination: `LossMultiplier = 2.175`, `GainMultiplier = 1.085`, `HealthDrain = 0`.
- Na configuração de gameplay observada na inicialização do bloco QT: `LossMultiplier = 1.288`, `GainMultiplier = 1.051`, `HealthDrain = 0.014625`.
- Há uma configuração inicial explícita com multiplicadores 1 e dreno 0 antes de aplicar a configuração específica.

## Esquiva QT

- Inicialização: `DodgeUntil = -1`, `DodgeCooldownUntil = 0`, `DodgeDuration = 0.222` segundos e `DodgeCooldown = 0.102` segundos.
- A esquiva manual é ativada por Space (ou sinal de entrada equivalente) em Termination, com gameplay pronto, e somente quando `DodgeCooldownUntil <= songTime` e `DodgeUntil <= songTime`.
- Ao ativar: `DodgeUntil = songTime + DodgeDuration`; `DodgeCooldownUntil = songTime + DodgeDuration + DodgeCooldown`; ativa a animação `hey` e toca `qt_dodge01.ogg`.
- O evento de impacto compara o instante `Pending[ImpactCursor].Due` com `DodgeUntil`. Impacto com `Due > DodgeUntil` não está coberto pela esquiva; portanto, somente impacto dentro da janela pode ser evitado.
- O evento de fim desativa `DodgeAnimActive` quando `DodgeUntil <= songTime`.

## Implementação no porte

- `rhythm.h` agora oferece multiplicadores independentes de perda e ganho, iniciados em 1.0 para preservar o comportamento antigo, e aplica-os ao dano, à recuperação por acerto e à recuperação de hold.
- A integração dos eventos de chart/câmera, dreno contínuo, esquiva e fila de impactos ainda precisa ser conectada ao loop de gameplay. Não tratar este documento como conclusão dessas integrações.
- Não aplicar `HealthDrain` como dano por frame sem reproduzir a unidade temporal e o local exato de aplicação no evento original.
