# Gabs Horror 3D (2.4.0) - Xbox 360 RGH

Original: GDevelop (JavaScript, PixiJS/Three.js) em Electron. Nao ha codigo nativo para recompilar: o runtime precisa ser reescrito.

## Circo dos Horrores 3 (Coringa x Boyfriend)
- Substitui a fase de Natal: turnos, o Coringa com a voz original e o Boyfriend respondendo em bips sintetizados na mesma melodia.
- `tools/make_natal.py` gera audio, chart e modelo de legenda (PC; separacao de voz com MDX-Net); `tools/natal_stage.py` monta a fase no build.
- Legendas: editar `assets/natal/natal_coringa.sub` (ou `data\natal_coringa.sub` no console). `?` aparece como [REVISAR TRECHO n].
- Ainda nao testado em console.

## Manifestos de musicas e fases 3D
- O quinto campo opcional de cada linha de `songs.txt` associa explicitamente a musica a um arquivo SCN1, por exemplo `Nome|audio|0|chart|w12.scn`. Os formatos antigos de tres e quatro campos continuam aceitos.
- O campo de fase e o catalogo `worlds.txt` aceitam apenas nomes simples terminados em `.scn`, com letras, numeros, hifen e sublinhado no nome (ate 15 caracteres no total); caminhos, barras e sequencias de diretorio sao rejeitados antes de abrir arquivos.
- A associacao e apenas metadado neste momento: a fase 3D ainda nao esta composta com a partida musical.

## Destaque visual dos mods Friday Night Funkin'
- As músicas importadas são identificadas pelo áudio `fnf-` e recebem selo FNF, faixa de seleção roxo/magenta e texto em rosa com sombra reforçada para diferenciar a tipografia das músicas originais.
- As músicas continuam na mesma lista de seleção; não altera charts, áudio nem ordem.

## Modo de notas — somente jogador
- Em OPCOES, Y alterna entre o layout normal e somente jogador.
- No modo solo, as notas e receptores do oponente ficam ocultos e as quatro colunas do jogador ficam centralizadas. O processamento interno do chart continua ativo.
- A preferencia fica salva em `game:\\config.txt`; configuracoes antigas continuam compativeis.

## Mega Update 2.0
- Notas coloridas com brilho, explosao no acerto, notas longas com borda, especiais animadas, aviso de erro.
- Menu: X graficos (ALTO/ULTRA/EXTREMO), esquerda/direita otimizacao (4 niveis), R3 atraso do audio. Salvo em config.txt.
- Fundo do menu animado (assets/menu.mp4). Cada cenario de musica carregado do seu proprio arquivo e enquadrado.
- 3D: malhas de colisao deixam de ser desenhadas e passam a ser colisao (andar; Y alterna camera livre); descarte por camera/distancia.

## Armadilhas (24/12/2026)
- Suicide (happy) e Muddle (bacon-hard) agora sao armadilhas, como no `code12.js`: nao tocar; deixar passar nao custa nada. Antes o jogo obrigava a acerta-las.
- Danos (multiplicador de perda 1): Suicide 2,75%, Muddle 3,5% e -10 pontos, Hurt 15% (2,4% em Termination). Majin e nota normal.
- Teste: `cc src/rules_test.c -o /tmp/rules && /tmp/rules`; robo (`src/host_test.c`) completou os 32 charts.

## Revisao adicional (24/12/2026)
- O carregador CHR valida faixa, tipo, jogador e ordem temporal das notas; arquivos corrompidos ou fora de ordem sao rejeitados em vez de alimentar busca binaria com dados invalidos.
- O conversor de cenas resolve texturas de atlas por caminho normalizado e, como fallback, por nome do arquivo. Se uma textura do atlas realmente faltar, a conversao informa o nome em vez de omitir silenciosamente o personagem.
- O conversor 3D resolve modelos e texturas de cubos por caminhos normalizados e nome de arquivo, e fecha imagens GLB apos copiar os pixels para evitar acumulo de descritores em cenas com centenas de texturas.

## Revisao de fidelidade e desempenho (24/12/2026)
- O processamento do chart usa busca binaria para localizar notas na janela ativa; misses e notas do oponente avancam por cursores, evitando revarrer milhares de notas antigas a cada quadro.
- A renderizacao de notas tambem comeca na janela temporal visivel, em vez de percorrer o historico inteiro da musica.
- O conversor 3D exporta layouts compostos somente por cubos, que antes eram descartados por uma condicao que exigia Model3D.
- Cenas 3D grandes preservam amostras de animacao (ate 6 quadros baked em vez de congelar tudo em uma pose).
- O leitor glTF aceita accessors sparse e accessors sem bufferView, usados por alguns modelos.
- O conversor 2D procura texturas ignorando diferencas de caixa e separadores, com cache do indice de arquivos para nao penalizar a conversao.
- Os testes de regras agora cobrem busca binaria, cursor de misses e notas longas.

## Estado da ultima conversao (24/12/2026)
- `luna_end`: parser encontrou 71 chamadas de criacao e deduplicou 63 instancias 3D unicas criadas por eventos JavaScript, incluindo-as na exportacao; auditoria da cena exportada: 64 objetos 3D, 167148 vertices visiveis e 97 malhas de colisao. A auditoria `worlds_audit.txt` agora contabiliza tambem essas instancias dinamicas.
- `Banban`: 501 objetos 3D, 2532780 vertices visiveis e 731 malhas de colisao na conversao atual.
- Compilacao GitHub Actions concluida e artefato `GabsHorror360` gerado. Sucesso de compilacao nao equivale a teste no Xbox 360.

## Esquiva QT — base de temporizacao (24/12/2026)
- `rhythm.h` representa os tempos originais em milissegundos: janela de 222 ms e recarga adicional de 102 ms; a janela usa o relogio da musica e a cobertura do impacto respeita `Due <= DodgeUntil`.
- `rules_test.c` cobre inicio, limites exatos da janela, impacto dentro/fora e bloqueio durante a recarga.
- O evento original confirma que a esquiva so pode ser acionada em `Termination`, com gameplay pronto, fora de Botplay, por Space ou `SpacePressed`. No porte, R3 foi adotado como equivalente de Space no controle Xbox; o indicador `ESQUIVA` aparece durante os 222 ms e respeita os 102 ms de recarga.
- Ainda pendem a animacao original `hey`, o audio `qt_dodge01.ogg` e a conexao com a fila real de impactos (`Pending`/`ImpactCursor`), portanto a esquiva ainda nao evita dano real no jogo. O dreno continuo tambem segue pendente ate confirmar sua unidade e ponto de aplicacao no evento original.

## Mod Friday Night Funkin' — Vs Fanon Chara V3
- Unico mod mantido no escopo; Vs Sonic.EXE foi cancelado e nao deve entrar no pacote.
- Fanon Chara: 13 charts / 28.192 notas convertidos; 12 passaram na simulacao. Musophobia impossible gera aviso por densidade/empilhamento (190 notas nao acertadas no teste de 16 ms).
- 13 faixas OGG foram convertidas localmente para WAV IMA ADPCM estereo 48 kHz; Inst e Voices sao misturadas quando ambas existem (~135 MB no total).
- O build aceita somente `GABS_FNF_CHARA_ZIP` para importar o mod; palco padrao ate converter os stages especificos.
- Tipos nativos Hurt Note/Suicide/Muddle/Majin sao mapeados. GF Sing e preservado no chart e dispara a animacao da personagem GF. No Animation/No Anim Note e preservado e suprime a animacao de canto do jogador ao acertar a nota. Static, StaticAlt, NOTE_karma, NOTE_hate e mini knife seguem pendentes.
- Personagens, sprites, stages, videos, shaders, cutscenes e Lua/HScript ainda pendentes. Nenhum teste fisico no Xbox 360 foi feito.
- Detalhes: `MOD_IMPORT.md`.

## Onde parou / proximos passos
- Testar no console a ultima release (nada foi testado em hardware ate agora).
- Termination: o evento normal de `code12.js` agora aplica `LossMultiplier=2.175` e ganho de vida `1.085`; as demais musicas mantem multiplicadores base 1. Ainda falta portar mudancas dinamicas de dificuldade/evento ao longo da musica.
- Dreno de vida (`HealthDrain`), esquiva (`Dodge*`) e eventos de camera das musicas: nao portados.
- Logica das cenas 3D (eventos, objetos em tempo de execucao, luzes, sprites 3D).
- Efeitos visuais de Muddle: nao investigados.

## Menu de terror — revisao atual (25/12/2026)
- Tela inicial com identidade Gabs Horror 3D, titulo vermelho e subtitulo `SOBREVIVA AO PESADELO`; menu com JOGAR, OPCOES, CREDITOS e SAIR. O fundo de video, olhos iluminados, falhas CRT e scanlines dependem dos recursos visuais disponiveis no pacote.
- Opcoes navegaveis no controle: JOGAR, OPCOES, CREDITOS e SAIR; paginas de opcoes e creditos; credito dedicado a Sr. Caos Coringa e CarlosDelop.
- Sons sintetizados de navegacao (660 Hz) e confirmacao (880 Hz), com espera pela reproducao antes de fechar o audio.
- O menu usa o video de fundo ja convertido em `data/menu.vid`; a fotografia enviada como referencia ainda nao foi incorporada.
- O menu foi atualizado no commit `7e27b843` para remover a identidade Sonic.EXE. A compilacao e a validacao estrutural do pacote passaram no GitHub Actions (run 205); isso nao confirma teste fisico no Xbox 360.

## Estado
- `main.c`: lista de 32 musicas, audio, notas, pontos, vida, pausa. **Ainda nao testado em console.**
- No PC: audio decodificado identico ao ffmpeg, quadro de jogo conferido, robo completa os 32 charts.
- Personagens (jogador, oponente, plateia) e cenarios 2D originais via `tools/convert_scenes.py`.
- 3D: `tools/convert_3d.py` converte os `.glb` e as posicoes do `data.js` em `wN.scn`; o XEX desenha na GPU com camera livre (Y no menu). **Nao testado em console.**
- Animacoes: so as que ja vem nos proprios `.glb` (assadas por quadro).
- Falta: logica das cenas 3D (colisao, eventos, objetos criados em tempo de execucao, luzes, sprites 3D), camera/eventos das musicas, efeitos das notas especiais.
- Menu: X alterna graficos 3D ALTO (anisotropico 2x) e ULTRA (16x, mais nitido); os dois com mipmaps. Sem antisserrilhado.
- Musicas: contagem regressiva, pausa (continuar/reiniciar/sair), tela de resultado, recordes em recordes.txt, START no menu liga o treino, LB/RB pulam pagina.
- Controles no 3D: analogicos movem/olham, LT/RT descem/sobem, A acelera, Back volta.
- Controles: direcional ou X/A/Y/B = notas; Start pausa; Back volta/sai.

## Compilar
    tools/toolchain.sh <xsdk>          # git clone https://github.com/xenosworks/xsdk
    ./build.sh <pasta Game> <xsdk>     # ou baixe o artefato GabsHorror360 do GitHub Actions

## Rodar
Copie out/GabsHorror360 (gabs.xex + data/) para o console e abra gabs.xex. O log sai em gabs.log.

## 26/12/2026 - uniao dos branches (ler primeiro)
- O testador usa o menu de cartoes (antes no branch gabs-horror-fidelidade); agora tudo esta no main. Continuar pelo main.
- Video do testador: "AUDIO PARADO" (driver nao consome quadros). Correcao ainda NAO testada no console: driver aberto uma unica vez, sons de interface desligados, relogio reserva para as notas andarem. Ver "audio ..." no gabs.log.
- Menu Pennywise animado (assets/menu_bg.jpg); acesso ao modo 3D e textos "3D" removidos do menu.
- Depois: fases 3D fora do pacote (sem convert_3d); 13 faixas Chara copiadas para data/ no topo do menu. Nao testado no console.
- Erro no console "data\\stage.raw faltando": causa nao confirmada (arquivo integro no release 285). O jogo agora calcula o palco a partir de bg.raw e o erro diz o motivo.
- v287: relogio de notas suavizado (audio_ms), faixa de notas sem blend, opcao de setas embaixo (A em OPCOES), fundos das faixas Chara (.bg). Falta: personagens/eventos da Chara, ler mods Psych direto no console, confirmar travamento resolvido (ver linha "desempenho" no gabs.log).

## Colocar mods direto no console (sem recompilar)
Copie o mod Psych Engine para `GabsHorror360\mods\NomeDoMod\` de forma que existam:
- `mods\NomeDoMod\data\musica\musica-hard.json`
- `mods\NomeDoMod\songs\musica\Inst.ogg` (e Voices.ogg, se houver)
- opcional: `mods\NomeDoMod\data\musica\fundo.png`
Aparece no menu como "MOD musica". Personagens, eventos, scripts Lua e notas especiais (fora Hurt) de mods soltos NAO sao executados.
Fase de Natal e personagens da Chara: tools/extra_scenes.py. Fotos recortadas em assets/png.

## 28/12/2026 - mods Garcello, Spooky Mix e FNF But Eos (ler primeiro)
- Vs Fanon Chara saiu do build e do menu. 46 faixas novas no topo (`tools/import_vslice.py`, partes em `mods/_inbox`).
- Mecanicas: velocidade de rolagem por chart, troca de personagem e dreno de vida (Eos), tremor, letras.
- Pendente: scripts .hxc, camera/zoom/fade, cutscenes e dialogos, notas/animacoes especiais (Cheer, mom, ugh), stages animados.
- BF, GF, Nene, Pico, Tankman do jogo base nao vem nos mods: usam os personagens do Gabs.
- FNF But Eos: ZIP recebido com trecho zerado. Faltam Playtime e Roses; Nerves usa o audio do Garcello.
- Nao testado no console.

## Desempenho, controles e mods (28/12/2026)
- O jogo era compilado sem otimizacao (-O0); agora usa -O2, divide a copia da tela entre threads e permite ate 60 fps.
- Menu le miniaturas prontas (`sN.thm`, `tools/make_thumbs.py`).
- Notas: rolagem 1,4x mais rapida (entre 1,0 e 1,8 px/ms). Faixas: direcional, X A Y B ou LT LB RB RT. Esquiva: R3/L3.
- Spooky Mix: so semanas 1 e 7, tutorial e Ooga Boogey. Personagem do jogador nao fica mais espelhado.
- Corrupted Omniverse: 11 musicas (`tools/import_psych.py`). Fora por dano no .zip original: Race Against Time (Inst.ogg), a voz da Quad Omnitrixies e os sprites bf-spring, fourarms, feedback e burn-death.

## Video de abertura (29/12/2026)
- Ao abrir o jogo, toca o video enviado pelo autor (93 s) antes do menu; A, B ou START pulam.
- `data\intro.mjv` (MJPEG 640x360, 20 fps, ampliado para 720p) + `data\intro.wav`. Para trocar: `python3 tools/make_intro.py video.mp4`.
- Nao testado no console. Se ficar travado, ver o desempenho da decodificacao JPEG em `src/intro.h`.

## 29/12/2026 - velocidade e cutscenes
- Notas mais rapidas: rolagem 1,75x (entre 1,3 e 2,3 px/ms). Janela de acerto igual.
- Cutscene por musica: se existir `data\cut-<audio>.mjv` + `.wav`, toca antes da musica (A/B/START pulam). Gerar com `tools/make_intro.py video.mp4 cut-<audio>`. Nenhuma incluida ainda.
- Mod Indie Cross (Crossed Out): upload incompleto, faltam as partes .7z.002 a .006. Nao importado.

## Indie Cross - Crossed Out importado (29/12/2026)
- Chegaram todas as partes, mas o .zip tem ~38 MB zerados dentro do .exe: os charts originais se perderam. `tools/import_ic.py` GERA as notas pelas vozes (faixas marcadas "(auto)"). Com um download integro, portar os charts reais.
- Audio, cenario (finale BG2), Cuphead e BF originais; a combinacao cenario/personagens por musica e escolha nossa.
- Cutscenes em `assets/cut/` (`cut-<audio>` antes, `cut-<audio>-fim` ao vencer); a ordem foi presumida. Nao testado no console.

## Mods por pasta: mais formatos (29/12/2026)
Copiar a pasta para `mods\` e abrir o jogo. Aceitos:
- Psych/Kade: `data\<musica>\*.json` + `songs\<musica>\Inst.ogg`
- V-Slice: `data\songs\<id>\<id>-chart.json` + `songs\<id>\Inst.ogg`
- Codename: `songs\<id>\charts\hard.json` + `songs\<id>\song\Inst.ogg`
- Pasta repetida (`mods\X\Y\...`) tambem vale. Zip precisa ser extraido antes. Mods compilados em .exe nao funcionam.
- So musica e notas (e `fundo.png` opcional). Personagens, cenarios, scripts e cutscenes desses mods nao sao lidos. Limite total: 128 musicas.
