# PROJETO SPACE — O Livro do Simulador

*Documentação completa do simulador orbital do Sistema Solar: arquitetura,
física, matemática e cada decisão de engenharia por trás do código.*

---

## Sumário

1. Visão geral do projeto
2. Arquitetura e arquivos
3. O modelo de universo — corpos, órbitas e efemérides
4. A física fundamental — gravitação de N corpos
5. O foguete — empuxo, propelente e a equação de Tsiolkovsky
6. Atmosferas — arrasto e modelo exponencial
7. Mecânica orbital — elementos keplerianos e vis-viva
8. A subida — curva gravitacional e circularização
9. Janelas de transferência — a matemática do encontro
10. Escape, captura e esferas de influência
11. Aterrissagem — a queima suicida
12. EVA — regras de sobrevivência por corpo
13. Suporte de vida — oxigênio e tripulação
14. O acelerador do tempo — subpassos e divisão de quadros
15. Renderização — escala, texturas, terreno e partículas
16. Tabelas de dados dos corpos
17. Guia de voo — missões passo a passo
18. Limitações conhecidas e simplificações honestas

---

## Capítulo 1 — Visão geral

O Projeto Space é um simulador orbital 2D+1 construído inteiramente em
JavaScript puro com Three.js apenas para visualização. Não existe nenhuma
engine de jogo por trás: **toda a física é calculada explicitamente** no
arquivo `js/main.js` — gravitação, propulsão, arrasto, órbitas e encontros.

O universo é heliocêntrico e planar: todas as órbitas acontecem no plano XZ
(o plano da eclítica). Isso é uma simplificação deliberada — as órbitas
reais dos planetas têm inclinações de até 7° em relação à eclítica — mas
preserva ~95% da mecânica orbital relevante e mantém a navegação legível
para o jogador.

O que você pode fazer no simulador:

- Configurar uma nave (material, tripulação, propelente, suprimento de O₂)
- Lançar da Terra, subir por curva gravitacional e circularizar uma órbita
- Escolher **qualquer corpo do sistema solar** como destino
- Deixar o piloto automático encontrar a janela de transferência correta
- Acelerar o tempo até ×500.000 durante o cruzeiro
- Ser capturado pela gravidade do alvo ou executar inserção orbital manual
- Aterrissar com queima suicida em qualquer corpo com superfície sólida
- Fazer EVA onde a física permite — e ser barrado onde ela não permite

---

## Capítulo 2 — Arquitetura e arquivos

```
ProjetoSpace/
├── index.html        Interface: menu de configuração, telemetria, controles
├── css/style.css     Tema visual "vidro de cockpit" escuro
├── js/main.js        TUDO: física, lógica de voo, renderização, UI (~1170 linhas)
├── js/textures.js    Texturas da Terra e da Lua embutidas em base64
├── lib/three.min.js  Three.js r149 (build UMD, funciona offline)
├── textures/         Fontes originais das texturas (referência)
└── LIVRO.md          Este livro
```

**Decisões de engenharia relevantes:**

- *Sem build step*: os arquivos rodam direto do `index.html`, inclusive por
  duplo-clique (protocolo `file://`), porque as texturas foram embutidas
  como data-URI e o Three.js é a versão UMD global — sem módulos ES.
- *Loop único*: um `requestAnimationFrame` por quadro executa
  `simStep → updateVisuals → updateHUD → render`, nessa ordem.
- *Dois relógios*: `st.clock` é o tempo do ephemeris (posição dos planetas)
  e avança mesmo na configuração; `st.met` é o *Mission Elapsed Time*, que
  só começa a contar na ignição — como o T+ real.

---

## Capítulo 3 — O modelo de universo

### 3.1 Efemérides analíticas

Os planetas **não são simulados numericamente** — isso seria instável e
desnecessário. Cada corpo segue uma órbita circular analítica ao redor de
seu parente gravitacional:

```
ângulo(t)  = ang0 + ω·t        onde ω = 2π/T
posição    = a · (cos ângulo, 0, sin ângulo) + posição(parente)
velocidade = a·ω · (−sin ângulo, 0, cos ângulo) + velocidade(parente)
```

A função `ephem(t)` preenche as posições e velocidades de todos os 10 corpos
a cada subpasso. Como a Lua é filha da Terra na tabela `BODIES`, sua posição
é calculada como `posição_terra + órbita_lunar` — o sistema é recursivo por
construção.

**Por que circular?** As excentricidades reais variam de 0,007 (Vênus) a
0,206 (Mercúrio). Órbitas circulares eliminam a necessidade de resolver a
equação de Kepler para os planetas a cada passo e o erro de distância
introduzido é de poucos por cento — invisível na escala do jogo, exceto
talvez para Mercúrio.

### 3.2 Esferas de influência (SOI)

O "corpo primário" da nave — de quem os elementos orbitais e a telemetria
são calculados — é determinado pela esfera de influência de Laplace:

```
SOI = a · (μ_corpo / μ_parente)^0.4
```

A nave pertence ao corpo de **menor SOI que a contém** — por isso dentro da
SOI da Lua (66 mil km) a Lua é primária mesmo estando dentro da SOI
terrestre (926 mil km). Fora de qualquer SOI planetária, o primário é o Sol.

Valores implementados: Mercúrio ~113 mil km, Terra ~926 mil km, Marte ~577
mil km, Lua ~66 mil km.

### 3.3 Escala de renderização

A física trabalha em metros e segundos SI puros. Para o Three.js usa-se

```
1 unidade de cena = 100 km  ⇒  raio da Terra = 63,71 u · Netuno a 45.000 u
```

O Sol tem 6.957 unidades de raio — proporcionalmente correto e visualmente
impressionante quando se aproxima.

---

## Capítulo 4 — Gravitação de N corpos

A cada subpasso de integração, a aceleração da nave é a soma vetorial da
atração de **todos** os corpos:

```
a⃗ = Σᵢ  −μᵢ · (p⃗ − p⃗ᵢ) / |p⃗ − p⃗ᵢ|³
```

Isso é a lei da gravitação universal na forma vetorial. Perto da Terra, o
termo terrestre domina por ordens de grandeza; no meio do caminho entre
Terra e Lua os dois termos se comparam e a trajetória se curva visivelmente
— é assim que a "gravidade da Lua puxa a nave" no final da viagem, de
verdade.

### Integração

Usa-se **Euler semi-implícito** (simpléctico de 1ª ordem):

```
v += a·h ;  p += v·h
```

Ele não é perfeito, mas conserva energia muito melhor que o Euler explícito
em órbitas longas — o erro se manifesta como precessão lenta do periastro,
aceitável nas escalas de tempo do jogo. O tamanho do passo `h` adapta-se ao
contexto (§14).

**Detalhe crucial — efemérides no fim do passo.** A gravidade é avaliada com
as posições dos corpos em `t + h`, não em `t`. Motivo: os corpos movem-se
rápido (a Terra anda ~30 km/s — 90 km num passo de 3 s). Avaliar a força com
o atrator "atrasado" injeta energia artificial e faz órbitas derivar — foi a
causa de órbitas estáveis parecerem decair e de falsos impactos na previsão
de trajetória (que comparava a posição nova da nave com a posição velha do
planeta, ~357 km de erro num passo de 12 s). Com a efeméride no fim do passo,
uma órbita circular de 300 km oscila apenas ±12 km em vez de ±90 km.

---

## Capítulo 5 — O foguete

### 5.1 A equação do foguete

O coração da propulsão é a equação de Tsiolkovsky:

```
Δv = vₑ · ln(m₀ / m_f)        onde  vₑ = Isp · g₀
```

Com `Isp = 450 s` (motor criogênico tipo RL-10/SSME, o que faz sentido para
um estágio superior) temos `vₑ = 4.413 m/s`. O Δv restante exibido na
telemetria é recalculado a cada quadro com a massa atual — ele **diminui
conforme o propelente queima**, exatamente como num foguete real.

### 5.2 Empuxo e fluxo de massa

```
F = TWR_PAD · m₀ · g₀   (dimensionado na decolagem para TWR = 1,42)
ṁ = F / vₑ               (fluxo de massa em kg/s)
```

A cada subpasso, `m` decresce de `ṁ·h` e a aceleração `F/m` **cresce** — o
foguete fica cada vez mais leve e mais nervoso no fim da queima, efeito
real e perceptível.

### 5.3 Material da estrutura

O material só muda a massa seca — e portanto a razão `m₀/m_f`:

| Material      | Massa seca | Δv com 500 t | Comentário            |
|---------------|-----------:|-------------:|-----------------------|
| Alumínio-lítio| 22,0 t     | ~14,0 km/s   | apertado para LOI     |
| Titânio       | 19,4 t     | ~14,5 km/s   | margem confortável    |
| Compósito C   | 16,5 t     | ~15,2 km/s   | missões longas        |

### 5.4 Orçamento típico de Δv

```
Decolagem → órbita 300 km      ≈ 9,3 km/s  (inclui perdas gravitacionais)
Terra → Lua (TLI)              ≈ 3,1 km/s
Captura lunar (LOI)            ≈ 0,8–0,9 km/s
Escape Terra → transfer Marte  ≈ 3,6 km/s
Captura em Marte               ≈ 2,0 km/s
```

Por isso o alumínio "quase fecha" uma missão lunar e viagens a Marte pedem
tanque maior ou estrutura mais leve — a matemática real dita o balanceamento.

---

## Capítulo 6 — Atmosferas

### 6.1 Modelo exponencial

Corpos com atmosfera têm densidade superficial ρ₀ e altura de escala H:

```
ρ(alt) = ρ₀ · e^(−alt/H)
```

| Corpo | ρ₀ (kg/m³) | H (m) | Composição        |
|-------|-----------:|------:|-------------------|
| Terra | 1,225      | 8.500 | 78% N₂, 21% O₂    |
| Vênus | 65         | 15.900| 96,5% CO₂, 92 atm |
| Marte | 0,020      | 11.100| 95% CO₂, 0,006 atm|

### 6.2 Arrasto

```
a⃗_drag = −½ · ρ · |v⃗_atm| · (Cd·A/m) · v⃗_atm
```

onde `v⃗_atm` é a velocidade **relativa à atmosfera em rotação** — ou seja,
desconta-se a velocidade do solo `ω × r`. Isso é fisicamente essencial: a
atmosfera gira com o planeta e é contra *ela* que a nave freia.

O coeficiente `CdA/m = 7×10⁻⁶ m²/kg` representa uma cápsula realista. Foi
o parâmetro de um bug histórico do projeto (valor inicial 400× maior, que
impedia a decolagem — a nave sofria mais arrasto que empuxo).

Efeito no jogo: desprezível na subida (como nos foguetes reais), decisivo na
descida — a atmosfera faz o grosso do trabalho de frenagem em Terra, Vênus
e Marte, exatamente como uma reentrada real.

---

## Capítulo 7 — Mecânica orbital

### 7.1 Elementos a partir do estado

A cada quadro, `orbElems(r⃗, v⃗, μ)` converte posição e velocidade relativas
ao primário em elementos keplerianos:

```
energia específica:   ε = v²/2 − μ/r
semi-eixo maior:      a = −μ / 2ε          (ε < 0 ⇒ órbita ligada)
vetor excentricidade: e⃗ = ((v²−μ/r)·r⃗ − (r⃗·v⃗)·v⃗) / μ
periastro/apoastro:   r_p = a(1−e)   r_a = a(1+e)
movimento médio:      n = √(μ/a³)
```

### 7.2 Anomalias

A anomalia verdadeira ν (ângulo da posição a partir do periastro) alimenta
a anomalia excêntrica E e a média M:

```
tan(E/2) = √((1−e)/(1+e)) · tan(ν/2)
M = E − e·sin E          ← equação de Kepler
```

Com M e `n`, calcula-se **tempo até o apoastro** (`(π−M)/n`) — usado para
agendar a queima de circularização — e o **tempo até um raio alvo** (ETA de
chegada ao destino), resolvendo ν onde `r(ν) = r_alvo` nos ramos de subida
e descida e tomando o menor tempo positivo.

### 7.3 O que é exibido

Apoastro e periastro no HUD são `r_a − R` e `r_p − R` (altitude sobre a
superfície), direto dos elementos — o jogador está lendo a órbita real, não
uma aproximação.

---

## Capítulo 8 — A subida

### 8.1 Perfil

1. **0–200 m**: empuxo radial puro (subir antes de virar)
2. **Curva gravitacional**: a direção do empuxo interpola suavemente entre
   "para cima" e "na direção da velocidade" com
   `k = sstep((alt−200)/(0,12·alt_alvo))` — a versão simplificada do
   *gravity turn* real, onde seguir o pró-grade deixa a gravidade curvar a
   trajetória naturalmente
3. **MECO**: motor corta quando o apoastro ≥ raio + altitude alvo
4. **Arco balístico**: cruzeiro até o apoastro
5. **Circularização**: queima pró-grade temporizada para terminar no
   apoastro — inicia-se `t_burn/2` antes, com `t_burn` estimado pela massa
   de propelente que o Δv faltante exige (Tsiolkovsky invertido)

A altitude alvo varia por corpo (Terra 300 km, Lua 200 km, Marte 250 km…)
porque não existe "uma órbita certa" universal — ela depende do raio e da
intenção da missão.

### 8.2 A plataforma

A nave larga com a velocidade de rotação da Terra (`ω·R ≈ 465 m/s`
pro-leste) somada à velocidade heliocêntrica terrestre (~29,8 km/s) — o
bônus de lançar para leste, igual a Cabo Canaveral e Kourou exploram.

---

## Capítulo 9 — Janelas de transferência

Este é o coração matemático do simulador — a parte que faz a nave e o
planeta-alvo *se encontrarem no mesmo ponto no mesmo instante*.

### 9.1 A transferência de Hohmann

Entre duas órbitas circulares de raios `r₁` e `r₂` ao redor do mesmo
primário, a transferência de mínima energia é uma elipse tangente às duas:

```
a_t = (r₁ + r₂)/2
t_H = π · √(a_t³ / μ)          ← tempo de viagem (meio período)
```

Terra→Lua: `a_t ≈ 1,955·10⁸ m`, `t_H ≈ 4,9 dias`.

### 9.2 O ângulo de fase (lead)

A nave percorre **exatamente 180°** da sua órbita durante a transferência.
Para o encontro acontecer, o alvo deve estar, na chegada, no ponto diametral
`θ_s + π`. Como o alvo também se move (a `ω_t`), no instante da ignição ele
precisa estar *atrasado* desse ponto em `ω_t·t_H`:

```
ângulo_alvo(ignição) = θ_s + π − ω_t·t_H = θ_s + lead
lead = π − ω_t · t_H
```

Para a Lua: `lead ≈ 114,4°` — a Lua deve estar ~114° adiante da posição da
nave quando a TLI dispara. É o mesmo número que os planejadores de missão
da Apollo usavam (eles chamavam de "ângulo de fase").

### 9.3 Detecção da janela

O erro angular

```
err(t) = wrapPi(ângulo_alvo − ângulo_nave − lead)
```

varia a taxa `dErr = n_nave − ω_alvo`. O tempo até o cruzamento é

```
t = mod2π(err)/dErr      (dErr > 0)
t = mod2π(−err)/(−dErr)  (dErr < 0, alvo mais rápido — planetas internos)
```

e a ignição é centralizada subtraindo metade do tempo de queima estimado —
a queima "abraça" a janela, como as manobras reais que distribuem o Δv em
torno do ponto ótimo.

**Por que a divisão de quadro importa**: a checagem por frame pulava a
janela em warps altos (bug real encontrado em teste). A solução atual
calcula `t_fogo` *dentro* do intervalo do quadro e integra a física em duas
partes — `advance(t_fogo)` → muda de fase → `advance(resto)` — de modo que
a ignição ocorre no instante matematicamente exato a qualquer warp.

### 9.4 Generalização a todo o sistema

O mesmo código serve para **qualquer par de órbitas ao redor do mesmo
primário**: Lua ao redor da Terra usa `μ_terra`; transferências
interplanetárias usam `μ_sol` e a velocidade angular do planeta-alvo.
Planetas internos só exigem `dErr < 0` (a janela "fecha" pelo outro lado) —
a fórmula cobre os dois casos.

---

## Capítulo 10 — Escape, captura e esferas de influência

### 10.1 Fases do plano de voo

```
VIAJAR pressionado
  ├─ alvo orbita o MESMO primário → 'tWait' → 'tBurn' → 'cruise'
  ├─ alvo é o PAI do primário      → 'tBurn' retrógrado → 'cruise'
  └─ alvo de outro sistema         → 'escape' → 'cruise' → (Sol) → 'tWait'
```

### 10.2 Escape

Queima contínua até a energia relativa ao primário ficar positiva
(`ε_rel > 0` ⇒ trajetória hiperbólica). A direção importa:

- **Destino externo** (Marte, Júpiter…): pró-grade — a v∞ sai somada à
  velocidade do planeta ⇒ órbita heliocêntrica mais alta
- **Destino interno** (Vênus, Mercúrio, Sol): retrógrado — a v∞ sai
  contra o movimento ⇒ a nave "cai" em direção ao Sol

Quando a nave cruza a fronteira da SOI, `findPrimary` muda para `'sun'` e o
planejador encadeia automaticamente a espera da janela heliocêntrica.

### 10.3 Captura

Ao entrar na SOI do alvo ainda não-ligada (`ε_rel > 0`), apertar
**INSERÇÃO ORBITAL** dispara a queima retrógrada **relativa ao alvo** —
este detalhe de referencial é crucial: o que conta é a velocidade com
relação ao corpo que captura, não ao Sol nem à Terra. A queima continua até

```
ε_rel < 0   e   v_rel ≤ 1,08 · v_circ(r)
```

o que aproxima uma captura para órbita quase circular na altitude de
encontro — análoga ao LOI real da Apollo. Quanto mais tarde acionar, menor
(e mais barata) a órbita capturada.

### 10.4 Captura passiva

Se a trajetória já entra na SOI ligada (`ε_rel < 0` na fronteira — encontro
bem feito), a mudança de primário é detectada e a fase vira `'orbit'`
automaticamente, sem gastar propelente.

---

## Capítulo 11 — Aterrissagem

### 11.1 Desorbitar

Queima retrógrada até `r_p ≤ R·1,002` — a órbita passa a intersectar a
superfície.

### 11.2 A queima suicida (suicide burn)

O método real de precisão usado em sondas e foguetes que pousam: **não
frear cedo demais** (desperdiça propelente pairando), frear exatamente no
último momento em que ainda dá. A velocidade máxima permitida em cada
altitude é aquela que a desaceleração disponível consegue anular no chão:

```
a_net  = (F/m)·0,9 − g_local          (margem de 10%)
v_max  = √(2 · a_net · alt) + 4 m/s
se  |v⃗_solo| > v_max ⇒  empuxo total contra v⃗_solo
senão             ⇒  motor cortado
```

`v⃗_solo` desconta a rotação da superfície — pousar parado *em relação ao
solo* é o que conta. O `+4 m/s` é a velocidade-alvo de toque.

### 11.3 O toque

Contato = distância ao centro ≤ raio do corpo. Sucesso exige
`|v_impacto| < 8 m/s` relativa à superfície; acima disso é cratera. Em
corpos com atmosfera, o arrasto do Cap. 6 já fez grande parte do trabalho
antes da ignição final — em Vênus, quase tudo.

### 11.4 Na superfície

A nave fica "grudada": posição fixada em `R + 10 m` na direção radial
local, velocidade = velocidade do solo (`ω × r`), acompanhando a rotação
do corpo — inclusive a rotação retrógrada de Vênus.

---

## Capítulo 12 — EVA e habitabilidade

A regra é uma tabela por corpo, e a física é a justificativa:

| Corpo    | EVA            | Motivo físico                                |
|----------|----------------|----------------------------------------------|
| Terra    | livre          | ar respirável, 1 atm, 15 °C                  |
| Lua      | com traje      | vácuo — sem atmosfera alguma                 |
| Marte    | com traje      | 0,006 atm de CO₂ — asfixia sem traje         |
| Mercúrio | com traje      | vácuo e −173…+427 °C                         |
| Vênus    | **impossível** | 465 °C e 92 atm destroem qualquer traje real |
| Gigantes | impossível     | não existe superfície — só gás até o núcleo  |
| Sol      | impossível     | ~5.500 °C e radiação letal                   |

Em órbita, a "caminhada espacial" é sempre liberada — vácuo é o ambiente
normal de um traje pressurizado.

---

## Capítulo 13 — Suporte de vida

### 13.1 Oxigênio

```
consumo = 0,84 kg/dia/tripulante      (valor real, regime metabólico ISS)
O₂(0)   = tripulantes × 0,84 × dias configurados
```

O tanque dimensiona-se exatamente à autonomia escolhida — 15 dias para a
Lua, centenas para Marte. O HUD mostra kg restantes **e autonomia**
recalculada ao vivo.

### 13.2 Saúde

Com O₂ zerado, a saúde decai linearmente em ~3 dias até 0% — hipóxia real
mata mais rápido, mas o modelo dá tempo de drama. Abaixo de 30% de O₂ um
aviso é disparado uma única vez. Saúde em 0% encerra a missão.

### 13.3 O efeito do warp

Nada disso é "simulado por fora": o consumo usa `dt_sim`, então ×50.000
significa dias de oxigênio por segundo real — acelerar o tempo tem custo
fisiológico real, como deve ser.

---

## Capítulo 14 — O acelerador do tempo

### 14.1 Arquitetura

O warp multiplica `dt_real` por até ×500.000. A física **não é
simplificada** — cada quadro executa N subpassos de integração de tamanho
adaptativo `h`:

| Contexto                    | h máx | Justificativa                        |
|-----------------------------|------:|---------------------------------------|
| Motor ligado                | 0,5 s | precisão de manobra                   |
| Perto da superfície (<20 Mm)| 3 s   | gravidade forte, terreno              |
| SOI intermediária           | 10–30s| órbita curva                          |
| Espaço profundo             | 200 s | órbitas suaves, períodos enormes      |

Em ×500.000 no espaço profundo são ~40 subpassos por quadro — um ano
simulado por minuto real, com estabilidade.

### 14.2 Travas de segurança

- **Warp ≤ ×10 durante qualquer queima** — imprecisão de manobra é onde o
  erro numérico machuca
- **×10 automático ao cruzar fronteira de SOI** — você teria ~2 s reais
  para reagir dentro de uma SOI em ×50k sem isso
- **Divisão de quadro na janela** (Cap. 9.3) — ignição matematicamente
  exata independente do warp
- **Detecção de eventos por subpasso** — `advance()` para assim que
  detecta mudança de primário ou contato, impedindo "tunelamento" através
  de corpos pequenos em warps extremos

---

## Capítulo 15 — Renderização

### 15.1 Corpos

Terra e Lua usam texturas reais (2K/1K, embutidas em base64 para o jogo
funcionar offline por `file://`). Os demais corpos recebem **texturas
procedurais** geradas em `<canvas>` — faixas horizontais com ruído para os
gigantes gasosos, crateras e manchas para os rochosos, calota polar em
Marte. Saturno ganha um `RingGeometry` dupla-face; o Sol é emissivo com um
sprite de brilho radial e um `PointLight` no centro — que ilumina cada
planeta pelo lado correto automaticamente (a fase visual de cada corpo é
fisicamente consistente).

### 15.2 Atmosfera

Shader de Fresnel em esfera levemente maior, `BackSide` + blending
aditivo: a intensidade cresce onde a superfície tangencia a visão — o halo
azul da Terra e o amarelado de Vênus são o mesmo shader com cores
diferentes.

### 15.3 Nave e escala dinâmica

A nave real (~50 m) seria invisível na escala do sistema. Solução clássica:
`escala_nave = clamp(dist_câmera × 0,011)` — ela ocupa fração constante da
tela em qualquer zoom, com um anel-marcador para localizá-la.

### 15.4 Terreno

Um `PlaneGeometry` 10×10 com 48×48 vértices deslocados por um campo
determinístico de elevações (mesma semente sempre), reposicionado e
reorientado a cada quadro no ponto sub-nadir da nave — só visível abaixo
de ~400 km. É uma ilusão, mas barata e convincente.

### 15.5 Partículas de exaustão

Pool de 900 partículas aditivas emitidas do bocal com velocidade oposta ao
empuxo + dispersão — visual, não físico (o propelente real sai a 4,4 km/s).

### 15.6 Linha de trajetória

Uma *profecia*: propagador independente que integra a mesma gravitação
N-corpos 2.200 passos à frente, redesenhado 2× por segundo. Quando você
gira a nave no modo LIVRE, a linha encurva em tempo real — é a melhor
ferramenta didática do simulador.

### 15.7 Esfera celeste

O fundo do universo é uma **esfera gigante oca** (`SphereGeometry` de raio
5,6×10⁹ unidades — ~56 mil UA, dentro do far plane de 6×10⁹) com
`BackSide` e uma **textura procedural de 2048×1024** pintada em canvas:
gradiente azul-profundo, uma faixa inclinada de **Via Láctea** com
aglomerados e nuvens de poeira escura, seis **nebulas coloridas** difusas
(roxo, ciano, âmbar, magenta) e ~7.000 estrelas de cores e brilhos
variados com halo nas mais fortes. Como a esfera é ordens de grandeza
maior que qualquer viagem possível, as estrelas **nunca chegam perto** —
você pode voar até Netuno e o céu continua infinitamente distante.

---

## Capítulo 16 — Tabelas de dados

### Corpos (valores implementados)

| Corpo    | μ (m³/s²)   | Raio (m) | Órbita a (m) | Período   | SOI (m)  |
|----------|-------------|----------|--------------|-----------|----------|
| Sol      | 1,327·10²⁰  | 6,96·10⁸ | —            | —         | ∞        |
| Mercúrio | 2,20·10¹³   | 2,44·10⁶ | 5,79·10¹⁰    | 88,0 d    | 1,1·10⁸  |
| Vênus    | 3,25·10¹⁴   | 6,05·10⁶ | 1,08·10¹¹    | 224,7 d   | 6,2·10⁸  |
| Terra    | 3,99·10¹⁴   | 6,37·10⁶ | 1,50·10¹¹    | 365,3 d   | 9,3·10⁸  |
| Lua      | 4,90·10¹²   | 1,74·10⁶ | 3,84·10⁸ ⊕   | 27,3 d    | 6,6·10⁷  |
| Marte    | 4,28·10¹³   | 3,39·10⁶ | 2,28·10¹¹    | 687,0 d   | 5,8·10⁸  |
| Júpiter  | 1,27·10¹⁷   | 6,99·10⁷ | 7,78·10¹¹    | 11,9 anos | 4,8·10¹⁰ |
| Saturno  | 3,79·10¹⁶   | 5,82·10⁷ | 1,43·10¹²    | 29,4 anos | 5,5·10¹⁰ |
| Urano    | 5,79·10¹⁵   | 2,54·10⁷ | 2,87·10¹²    | 84,0 anos | 5,2·10¹⁰ |
| Netuno   | 6,84·10¹⁵   | 2,46·10⁷ | 4,50·10¹²    | 164,8anos | 8,7·10¹⁰ |

### Constantes do simulador

```
Isp 450 s · vₑ 4.413 m/s · TWR decolagem 1,42
O₂ 0,84 kg/dia/pessoa · toque ≤ 8 m/s
Warp: ×1…×500.000 (auto ×10 em queima e em entrada de SOI)
```

---

## Capítulo 17 — Guia de voo

### Missão lunar básica
```
Configurar → LANÇAR → esperar órbita 300 km
→ destino Lua → VIAJAR → acelerar até a ignição
→ ~5 dias de cruzeiro (warp alto)
→ SOI lunar → INSERÇÃO ORBITAL → ATERRISSAR → EVA
```

### Viagem a Marte
```
Tanque ≥ 700 t · O₂ ≥ 300 dias
→ LANÇAR → VIAJAR (escape → janela heliocêntrica automática)
→ ~7 meses de cruzeiro em ×100k–500k
→ SOI de Marte → captura → pouso → EVA com traje
```

### Manual
`P` desliga o piloto · `Z` acelerador máx · `X` (ou o botão **✕ CORTAR
MOTOR**) aborta qualquer queima, automática ou não, e devolve o controle
manual · pró/retro/radial/LIVRE (setas ←→ giram a atitude) · `C` cicla o
foco · `M` mapa orbital 2D · `T` liga/desliga o SAS · `0` warp máximo.

### SAS — controle de atitude
O **SAS** (do inglês *stability augmentation*) segura a atitude da nave
sem intervenção: **SEGURAR** trava a direção atual inercialmente,
**PRO/RETRO/R.IN/R.OUT** rastreiam continuamente o vetor velocidade ou o
raio local, e **ALVO** mantém o nariz apontado ao destino. Com SAS ligado,
queimar no modo LIVRE (ESPAÇO ou acelerador) dispara o motor **ao longo
do nariz real** — SAS em PRO + acelerador = queima pró-grade. Girar com
as setas enquanto um modo de rastreio está ativo muda o SAS para
SEGURAR (trim manual: você vira, ele segura). `T` liga/desliga; o modo
aparece na telemetria e no painel da cabine.

### Mapa orbital 2D
Tecla **M** (ou o botão **🗺 MAPA ORBITAL**) abre a vista de cima em
canvas 2D: **SISTEMA** mostra o Sol no centro com as órbitas de todos os
planetas, e **LOCAL** centra no corpo primário mostrando suas luas, o
círculo da SOI e a trajetória prevista. A nave é o triângulo verde
apontado na direção da velocidade; o alvo ganha anel âmbar e uma linha
tracejada até você. **Scroll** ajusta o zoom e **clicar num corpo o
define como destino** — a forma mais rápida de escolher onde ir.

### Auxílios de navegação
**NAV: CORRIGIR ÓRBITA** — reutiliza a sequência do próprio AP
(`coastApo` → `circ`) para recircularizar a órbita num periastro perigoso.
A trajetória prevista é desenhada **no referencial do corpo primário**
(por isso uma órbita aparece como elipse fechada, não como espiral
heliocêntrica) com traço animado e pontos fluindo na direção do voo; se a
previsão intercepta um corpo, a linha fica vermelha, um marcador pulsa no
ponto de impacto e um banner mostra o T−impacto. **⛽ REABASTECER** é um
cheat de teste que reenche o tanque — não existe na vida real.

### Piloto automático completo e navegação visual
Com **PILOTO AUTOMÁTICO: ON** e um destino escolhido no seletor, o AP
conduz a missão inteira sozinho: arma a transferência, espera a janela,
queima, e em cruzeiro faz **correções contínuas de rumo** — aponta a
velocidade para a posição *futura* do alvo (interceptação com t_go
estimado) e queima só o necessário (empuxo proporcional ao erro angular).
Ao entrar na SOI do destino, executa a inserção orbital automaticamente.
Cada corpo tem **etiqueta de nome** sempre visível e o alvo ganha um
**farol verde pulsante**. O alcance da câmera vai até ~200 UA — dá para
ver o Sistema Solar inteiro afastando o zoom.

### Evasão automática e cabine
Se a trajetória prevista intercepta um corpo, o AP executa **evasão
automática**: órbita ligada → recirculariza; rota de impacto direta →
queima radial para fora do corpo até a previsão limpar. O banner âmbar
de **perímetro** avisa ao entrar na SOI do alvo rápido demais para
captura suave. A tecla **V** abre a **cabine em primeira pessoa**: ADI
(navball com horizonte artificial, pitch e deriva), mostradores de
velocidade/altitude/vertical/Δv/combustível/O₂/motor/warp e painel de
navegação com alvo, distância e ETA. As órbitas dos planetas são
desenhadas como **nuvens de partículas** a ~20% de alpha.

**Pilotagem em primeira pessoa.** Dentro da cabine, o eixo "para cima"
da câmera é o eixo Y mundial — ou seja, o plano da eclíptica fica na
horizontal e as setas **← →** varrem o plano onde estão *todos* os
corpos (o "olhar para fora" real do simulador). Tocar em ← → ou ↑ ↓
**assume o controle manual** (o AP desliga): ← → gira o nariz (modo
LIVRE, a visão acompanha), **↑** aponta pró-grade e **↓** retrógrado.
**ESPAÇO segurado** dispara o motor a 30% na direção em que a câmera
aponta — soltar encerra a queima. Na telemetria, a linha *Câmera → foco*
mostra a distância real (km) e os ângulos θ/φ da câmera para registrar
vistas; o zoom mínimo caiu para ~2.000 km do objeto em foco.

---

## Capítulo 18 — Limitações honestas

O que o simulador **não** modela (de propósito):

- **Inclinação orbital** — tudo no plano da eclítica; a mecânica 3D real
  exigiria manobras de mudança de plano (caras e raras na prática)
- **Excentricidades planetárias** — Mercúrio é o mais afetado
- **Estágios** — o foguete é um tanque único com Isp único; Δv real exigiria
  3+ estágios para LEO
- **Aerocapture/balística de reentrada completa** — o arrasto é real, mas
  sem aquecimento, escudo térmico ou sustentação aerodinâmica
- **Radiação, cinturões de Van Allen, micrometeoritos**
- **Rotação da atmosfera parcial** (ventos, jet streams)
- **Perturbações N-corpos nos planetas** — as efemérides são keplerianas
  puras; a nave, não os planetas, sofre o N-corpos
- **LU/Lunar free-return** — a trajetória de retorno livre da Apollo 13 não
  é garantida pelo planejador simplificado

O que é **fiel**: gravitação universal, Tsiolkovsky, mecânica kepleriana
para a nave, ângulos de fase de transferência, SOIs, densidade atmosférica,
consumo de O₂, e a matemática da queima suicida.

---

*Fim do livro. Que suas órbitas sejam estáveis e seus pousos, <8 m/s.*
