# PROJETO SPACE — O Livro do Simulador

*Documentação completa do simulador orbital do Sistema Solar: arquitetura,
física, matemática e cada decisão de engenharia por trás do código.*

**Parte I** — o simulador orbital em JavaScript (física, missões, render).
**Parte II** — o port para C++/Direct3D 11 e o motor de dobra de
Alcubierre: a física da bolha, o catálogo de destinos interestelares e a
engenharia de como uma nave viaja 4 anos-luz e volta a orbitar uma estrela.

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

**PARTE II — O port C++/DirectX e o motor de dobra**

19. O port para C++/Direct3D 11 — por que e como
20. A métrica de Alcubierre — a física da bolha de dobra
21. O catálogo de destinos — corpos reais e faróis
22. Os faróis como corpos de verdade — gravidade, captura e órbita
23. A caça ao bug da estilingue fantasma — estudo de caso
24. Os efeitos visuais da dobra — bolha, túnel e estrelas
25. A Via Láctea em escala — disco de partículas e círculos de aproximação
26. Velocidade efetiva ao alvo — "a velocidade real sem dobra"
27. O modelo unificado de alvo — seleção, marcadores e rotas
28. Fluxo de partículas na trajetória — ondas por comprimento de arco
29. Ferramentas de depuração — ganchos de captura e testes
30. Limitações honestas da Parte II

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

# PARTE II — O port C++/DirectX e o motor de dobra

## Capítulo 19 — O port para C++/Direct3D 11

### 19.1 Por que portar

A versão JavaScript provou o conceito — física real, missão completa,
piloto automático. Mas o navegador limita: alocação por quadro, GC,
single-thread e a distância entre o código e a GPU. O port para **C++ nativo
com Direct3D 11** buscou três coisas: desempenho de sobra para milhares de
partículas e previsão de trajetória por frame, um binário único sem
dependências (`space.exe`), e a mesma fidelidade física — **o modelo
matemático é portado linha a linha**, não reescrito.

### 19.2 Arquitetura do `cpp/`

```
cpp/
├── build.bat     compila os dois binários (MSVC, sem dependências)
├── src/
│   ├── sim.h     estado global St, Body, WarpDest, constantes, API
│   ├── sim.cpp   TODA a física: efemérides, N-corpos, AP, dobra   (~1550 linhas)
│   ├── gfx.h/.cpp renderizador D3D11: corpos, partículas, linhas, câmera
│   ├── ui.h/.cpp  HUD e painéis em Direct2D por cima da cena       (~2200 linhas)
│   ├── main.cpp   janela Win32, loop, entrada, ganchos de debug
│   └── simtest.cpp harness console: voa Terra→Lua sem janela e valida
```

As regras do projeto: `sim.cpp` não sabe que existe tela — recebe
`dtSim` e devolve estado. `gfx.cpp` e `ui.cpp` só leem `st` e os arrays
públicos (`BP`, `trajPos`, `WARP_DESTS`). `simtest.exe` roda a missão
inteira headless — é o teste de regressão de cada build.

### 19.3 O que mudou em relação ao JS

- **Partículas em buffers dinâmicos de vértice** (`vbufFlow`, `vbufGal`,
  `vbufDust`): quads *billboard* com shader aditivo — milhares de pontos por
  draw call em vez de sprites por objeto
- **Direct2D para todo o HUD**: textos, painéis, navball e o mapa 2D são
  desenhados numa camada vetorial sobre o swap chain
- **Linha tracejada em shader** (`psDash`): o dash/gap da trajetória
  animada é calculado por comprimento de arco no pixel shader, igual à
  `LineDashedMaterial` do Three.js
- **Zoom quase astronômico**: `camDist` vai de ~2.000 km a `3e17` m
  (~3 milhões de anos-luz de vista) — do cockpit à Via Láctea inteira

---

## Capítulo 20 — A métrica de Alcubierre

### 20.1 A ideia

Em 1994 Miguel Alcubierre publicou uma solução exata das equações de
Einstein que permite **deslocamento efetivamente superluminal sem violar a
relatividade local**: uma bolha de espaço-tempo que *contrai* o espaço à
frente da nave e *expande* atrás. A nave dentro da bolha está em repouso
local — quem se move é o espaço. Não há aceleração, não há dilatação
temporal para a tripulação: **o relógio a bordo (τ) é o relógio externo
(t)**.

O simulador implementa o modelo do projeto científico
`E:/github/DobraEspacial/` (Alcubierre drive didático em JS), portado fiel
para `sim.cpp`.

### 20.2 A função de forma f(r)

```
f(r) = [ tanh σ(r+R) − tanh σ(r−R) ] / 2·tanh σR
```

Um "degrau suave" de altura 1: f ≈ 1 dentro da bolha (r < R), f ≈ 0 fora
(r > R), com a transição concentrada na **parede** de espessura ~1/σ.

| Símbolo | Significado | Valor no sim |
|---------|-------------|--------------|
| r | distância ao centro da bolha (m) | variável |
| R | raio da bolha (m) | **200 m** |
| σ | inclinação da parede (1/m) | **4/20 = 0,2 m⁻¹** |

### 20.3 A expansão do volume θ

```
θ = v_s · (x_s/r_s) · f′(r_s)        [1/m]
```

θ é a divergência do campo de deslocamento: **negativa à frente** (o espaço
contrai) e **positiva atrás** (expande). É o que a malha do "corte lateral"
do projeto original desenha — aqui, o que tinge o halo da bolha: âmbar onde
θ < 0, azul onde θ > 0.

### 20.4 A densidade de energia ρ_E

```
ρ_E = −(c⁴/8πG) · v² · (ρ²/4r²) · f′²       [J/m³]
```

Sempre **negativa** — o motor exige *matéria exótica*, energia negativa
concentrada na casca da bolha. É por isso que a telemetria mostra "energia
exótica" como massa equivalente negativa.

### 20.5 A energia exótica total

```
E = ∫∫ ρ_E dV = ∫∫ ρ_E · 2πρ dρ dx        malha numérica 220×140
M_ex = E/c²                                  (kg, negativo)
```

Integração numérica em simetria cilíndrica sobre ±3R. Medido no simulador:

| Configuração | Energia exótica |
|--------------|-----------------|
| v = 10 c, R = 200 m, parede 20 m | **≈ −15,1 massas solares** |

O número é astronomicamente impossível — e é exatamente o que a física
prevê; a função do painel é mostrar o custo real do sonho.

### 20.6 O fator de dobra

```
v = w³ · c        w = ∛(v/c)
```

A escala "Star Trek": w = 1 é a velocidade da luz, w = 2 → 8c, w ≈ 4,6 →
100c. O painel mostra sempre `v` e `w` juntos (`9.75c (w = 2.14)`).

### 20.7 Dinâmica no simulador

- **Rampa de v em tempo real**: `warpV → alvo` a 0,6/s ao engatar e 0,9/s
  ao desengatar — a bolha "carrega" e "colapsa" suavemente como no JS
- **Deslocamento**: `ds = v·c·dt_sim` por passo, corrigido a cada passo na
  direção do alvo (concessão de gameplay — no JS o curso é uma reta fixa)
- **Cap de chegada**: um passo em ×500k pode cobrir ~10¹³ m; o deslocamento
  é limitado à borda da zona de chegada para não "saltar" o destino
- **Gravidade suspensa na bolha**: dentro de `warpV > 0.5` os faróis não
  aceleram a nave — na métrica o interior é plano; sem isso a nave ganhava
  velocidade de queda que a estilingava ao desengatar (ver cap. 23)
- **Avisos físicos** do `buildWarnings` no painel: horizonte causal quando
  v ≥ c (a parede frontal é causalmente desconectada da nave), fótons
  blueshiftados na parede frontal, curvas temporais fechadas possíveis com
  trajetórias de dobra arbitrárias

### 20.8 Velocidades selecionáveis

```
0,2 · 0,5 · 0,9 · 1 · 2 · 5 · 10 · 50 · 200 · 1k · 10k · 50k · 100k  (×c)
```

Sub-luminal para cruzeiro sistêmico; 100.000c atravessa ~0,86 al/dia —
Proxima Centauri em ~5 dias de tempo simulado.

---

## Capítulo 21 — O catálogo de destinos

### 21.1 Dois tipos de alvo

`WARP_DESTS` (port de `js/data.js`) tem 10 entradas de dois tipos:

- **Corpo real** (`bodyId ≥ 0`): Lua e Marte apontam para `BODIES` — a
  dobra é só um jeito rápido de chegar a um corpo que já existe na física
- **Farol fixo** (`bodyId = −1`): ponto heliocêntrico imóvel com posição
  `(dist·cos θ, 0, dist·sin θ)`, raio físico e **GM real** — estrelas,
  Plutão, o Centro Galáctico e Andrômeda

### 21.2 Tabela completa

| Destino | Distância | μ (M☉) | Raio (m) | SOI est.* | Chegada | Nota |
|---------|-----------|--------|----------|-----------|---------|------|
| Lua | 0,0025 UA | — | 1,74·10⁶ | 0,0044 UA | corpo | 1,28 s-luz |
| Marte | var. | — | 3,39·10⁶ | 0,039 UA | corpo | ~12,5 min-luz |
| Plutão | 39,5 UA | 6,6·10⁻⁹ | 1,19·10⁶ | 0,02 UA | **0,01 UA** | anão gelado — pouso válido |
| Proxima Centauri | 4,25 al | 0,12 | 1,07·10⁷ | 1,8 al | **30 UA** | anã vermelha mais próxima |
| Alpha Centauri | 4,37 al | 2,0 | 1,30·10⁷ | 5,8 al | **30 UA** | sistema triplo (A+B+Proxima) |
| Sirius | 8,61 al | 3,06 | 1,46·10⁷ | — | **30 UA** | estrela mais brilhante do céu |
| Vega | 25,0 al | 2,14 | 2,10·10⁷ | — | **30 UA** | antiga estrela polar |
| Betelgeuse | 548 al | 16,5 | 6,40·10⁸ | — | **30 UA** | supergigante vermelha |
| Centro Galáctico | 26.673 al | 4,15·10⁶ | 1,50·10¹⁰ | — | **30 UA** | Sgr A*, buraco negro |
| Andrômeda (M31) | 2,54 Mal | 1,2·10¹² | 7,50·10¹⁰ | — | **~2,5 al** | galáxia espiral |

*SOI estimada por Laplace `d·(μ/μ☉)^0.4` (cap. 22.2). A "chegada" é onde a
dobra desengata e a nave entra em órbita — limitada a 30 UA e ao piso
subluminal (Andrômeda: o núcleo exigiria órbita superluminal a 30 UA, então
a chegada é a 2,5 al).

### 21.3 O que cada um é

- **Plutão** — único farol "pequeno": superfície sólida real. Toque a
  <8 m/s encerra a missão como **POUSO EM PLUTÃO**; mais rápido, impacto
- **As estrelas** — fotosfera = morte instantânea por incineração. São
  sóis de verdade na física: puxam, capturam, sustentam órbitas
- **Sgr A*** — 4,15 milhões de M☉ num raio de 0,1 UA: o poço mais fundo
  do simulador; a 30 UA a velocidade orbital é ~11.000 km/s
- **Andrômeda** — marcador de galáxia; chegar "nela" é chegar à vizinhança
  do núcleo — a sim é honesta em admitir que não há sistema ali para orbitar

---

## Capítulo 22 — Os faróis como corpos de verdade

### 22.1 Gravidade de verdade

Cada farol integra o loop de N corpos da nave com `a = −μ/d³·d⃗`, igual
aos planetas — com um corte de ~3,2 al por desempenho (além disso o termo é
desprezível). Consequência: a nave **cai, orbita e escapa** de Proxima ou
Sirius como de qualquer corpo. Não é cenário — é mecânica.

### 22.2 A zona de influência (≤30 UA)

O farol vira o **primário local** quando domina a gravidade dentro da sua
zona:

```
zona = min( 30 UA , SOI )       SOI = d·(μ/μ☉)^0.4   (Laplace)
```

- Estrelas: SOI ≈ 2–6 al ≫ 30 UA → zona = **30 UA** (regra do jogador)
- Plutão: SOI real ≈ 0,02 UA → zona = **0,02 UA** (física, não a regra)
- Sgr A*/Andrômeda: SOI descomunal → 30 UA

Dentro da zona, `st.primBcn` aponta o farol e o sistema inteiro passa a
tratá-lo como corpo primário:

| Sistema | Comportamento com farol primário |
|---------|----------------------------------|
| Telemetria | "Corpo primário: Alpha Centauri", altitude sobre a fotosfera |
| Elementos | apoastro/periastro/energia **em relação à estrela** |
| Navball | pró-grade/radial relativos à órbita da estrela |
| Mapa 2D | centra no farol, mostra a nave orbitando |
| Previsão | trajetória no referencial do farol (órbita = elipse fechada) |
| Painel CORPO | gravidade superficial, "plasma estelar", EVA impossível |
| Passos | integração curta perto da fotosfera (como os planetas) |

### 22.3 Chegada = inserção orbital

Desengatar parado num poço de 2 M☉ é sentença de morte. Por isso a chegada
a um farol **insere a nave em órbita circular** automaticamente:

```
r_arr = max( rVis·20 , min(30 UA, SOI/2) , μ/(0,3c)²·1,2 )
v     = √(μ/r_arr)   tangente no plano eclíptico
```

O piso `μ/(0,3c)²` garante órbita subluminal mesmo em Sgr A* e Andrômeda.
Toast na chegada: *"Órbita circular a 15,0 UA — Alpha Centauri"* — e a fase
vira EM ÓRBITA. A partir daí é voo normal: motor, SAS, correções,
previsão — tudo sem dobra, como pedido: **a menos de 30 UA volta-se a
viajar sem dobrar**.

### 22.4 A fotosfera por segmento

A velocidade no fundo do poço de uma estrela é relativista (~200.000 km/s);
um passo de física cruza o diâmetro inteiro. O contato passou a ser testado
pela **menor distância do segmento do passo ao centro**, não pelo extremo —
atravessar a fotosfera incinera sempre, em qualquer warp de tempo.

### 22.5 O que já acontecia antes

Mesmo antes deste capítulo os faróis não eram decoração: tinham GM
integrado, círculos de aproximação, linha de rota e marcador magenta. O
que faltava era o que a física exige de quem chega — e é o capítulo 23.

---

## Capítulo 23 — A caça ao bug da estilingue fantasma

### 23.1 O sintoma

Relato do piloto: *"chegando em Alpha Centauri, mesmo em dobra, preciso
aumentar a potência para aproximar — senão ela vai se afastando"*.

### 23.2 A reprodução

`SPACE_WARPSHOT=4,v=200,orb,eng,fast` — a captura mostrou:

```
Destino alcançado: Alpha Centauri      ← toast disparou
Distância ao alvo: 57 UA               ← …mas já a 57 UA?
Velocidade rel.: 11.751 km/s           ← velocidade real enorme
v p/ o alvo: −1.515.298.358 m/s        ← FUGINDO a ~5.000 c
```

### 23.3 A cadeia causal

1. A chegada antiga fazia `vel = 0` — a nave **parava** a 8 raios
   estelares de uma estrela de 2 massas solares
2. Desengatada, a gravidade real do farol a fazia despencar no poço
3. No periastro a velocidade é ~200.000 km/s; com passos de integração
   grandes, a nave **atravessava o centro de massa** num salto só — o
   ponto material funcionava como uma "fenda" gravitacional
4. Ela saía estilingada do outro lado a ~5.000c — a distância ao alvo só
   crescia, e só a bolha a alcançava de novo

### 23.4 A cura (três camadas)

| Camada | Correção |
|--------|----------|
| Chegada | órbita circular automática — nunca despenca (cap. 22.3) |
| Na bolha | gravidade do farol suspensa com warpV > 0,5 — sem acúmulo de queda |
| No contato | fotosfera por segmento — atravessar incinera de verdade |

O caso ficou como o exemplo preferido do projeto de *por que a simulação
precisa ser honesta*: o bug só existia porque a gravidade era real.

---

## Capítulo 24 — Os efeitos visuais da dobra

### 24.1 A bolha

- **Casca fresnel** (`ps_atmo` reutilizado): esfera emissiva ciano ao
  redor da nave, pulsando com o campo — a parede da bolha
- **Tintas de curvatura**: halo **âmbar à frente** (θ < 0, contração) e
  **azul atrás** (θ > 0, expansão) — a assinatura visual da métrica
- A nave alinha o nariz ao rumo da bolha; a previsão de trajetória é
  suspensa em dobra; atravessar corpos em dobra não é colisão

### 24.2 Streaks de estrelas

56 rastros aditivos escorrem da frente para trás ao redor da bolha —
confinados à vizinhança dela (antes escalavam com o zoom e cobriam a
galáxia inteira). Visíveis até da cabine.

### 24.3 O túnel da proa (cabine)

Port do `ForwardView` do projeto E, em screen-space sobre o vidro:

- **~420 estrelas em túnel** convergindo ao ponto de fuga — a direção real
  da bolha projetada no vidro
- **Aberração relativística**: o campo comprime `1/(1 + 0,18·v)` na
  direção do movimento — quanto mais rápido, mais o céu se junta à frente
- **Glow azul** no ponto de fuga crescendo com v, cores reais de estrela
  (branco/âmbar/azulado), **anel tracejado da parede da bolha**
- **Alfa ≤ 0,7** — todos os dados do HUD continuam legíveis por cima

### 24.4 Marcadores e rotas

- **Linha de rota** nave→destino tracejada ciano (escala com o zoom,
  começa no nariz — a versão proporcional à distância era invisível)
- **Alvo-corpo**: anel pulsante âmbar + seta na cabine
- **Alvo-farol**: anel pulsante **magenta** `DOBRA ‹nome› ‹dist›`
- **Nave**: anel branco pulsante `NAVE` em zoom grande — para julgar
  distâncias entre a nave e os astros quando ela some de vista

---

## Capítulo 25 — A Via Láctea em escala

### 25.1 O problema do zoom

Com alvos a 4+ al, dar zoom-out fazia o sistema sumir — nenhuma referência
de *onde* a nave está na galáxia. Solução: camadas progressivas por escala.

### 25.2 Círculos de aproximação

Cada farol desenha um **círculo tracejado na sua cor** (~`rVis·20`, mín.
~2 UA) quando o zoom o enquadra — a mesma linguagem visual das órbitas
planetárias. Plutão ganhou órbita heliocêntrica tracejada real.

### 25.3 O disco galáctico

Acima de ~40 al de vista (`camDist > 4e14`), com LINHAS ORBITAIS ligadas:

- **720 partículas de disco** ao redor do centro galáctico com densidade
  `r = R·rand²` — concentradas no núcleo como uma galáxia vista de cima
- **280 partículas de borda** num anel a **55.000 al** — o limite do disco
- Hash fixo por partícula: **sem cintilação** — posições e brilhos
  determinísticos
- **Órbita do Sol**: linha tracejada a ~26.700 al do centro — nossa órbita
  galáctica real
- Tamanho `camDist·0,006` com piso de 3 px — visível de 8 mil a 25 mil al

O cap de zoom subiu para `3e17` m (~3 milhões de al) para enquadrar a
galáxia inteira e avistar Andrômeda. O plano `far` da projeção escala
automaticamente (`zf = camDist·10⁵`).

---

## Capítulo 26 — Velocidade efetiva ao alvo

### 26.1 A pergunta do piloto

"Qual é a velocidade **real** com que me aproximo do alvo — a que eu
precisaria sem a dobra?" Dentro da bolha a nave está parada localmente;
o que encolhe a distância é a soma do movimento real com o deslocamento
da bolha projetado no rumo do alvo.

### 26.2 A fórmula

```
v_ef = (v⃗_nave − v⃗_alvo)·û  +  warpV·c·(warpDir·û)

û = (p⃗_alvo − p⃗_nave) / |…|        direção ao alvo
```

| Símbolo | Unidade | Origem |
|---------|---------|--------|
| v⃗_nave | m/s | `st.vel` (velocidade real) |
| v⃗_alvo | m/s | `BV[corpo]` ou 0 (farol fixo) |
| warpV·c | m/s | deslocamento da bolha |
| warpDir | — | rumo corrente da bolha |

### 26.3 Onde aparece

- Telemetria direita: **`v p/ o alvo`** (ciano) sob "v da bolha"
- Cabine: segunda linha da caixa magenta sob a fita de rumo
- Painel DOBRA: **`v efetiva p/ alvo`** na telemetria

Formato: ≥10⁷ m/s → `2.92e+08 km/s (975c)`; abaixo, km/s ou m/s normal.
Foi o número que denunciou o bug da estilingue: leu **−1,5·10⁹ m/s** —
a nave fugindo a 5.000c.

### 26.4 A leitura que "congelava"

A `Velocidade rel.` e a linha de km/h mostravam só a velocidade
**cinemática** `st.vel` — em dobra, é a bolha que desloca a nave, então
a poucos anos-luz da Terra as duas leituras paravam de contar. Agora
ambas leem a velocidade efetiva `v⃗_nave + warpV·c·warpDir`: a 97,5c de
rampa a telemetria leu `2,92e+07 km/s (97,5c)` e a linha de baixo
`105 bilhões de km/h` — sempre coerente e sempre contando. De brinde,
`fmtVel` ganhou notação `(%.3gc)` acima de 10⁹ m/s e `fmtKmJ` o tier em
anos-luz — antes a "Distância da Terra" imprimia "125 milhões de UA" e
a quebra de linha empurrava as linhas seguintes para fora do painel.

---

## Capítulo 27 — O modelo unificado de alvo

### 27.1 O problema que resolveu

Originalmente havia dois alvos paralelos — `targetId` (corpos) e
`warpDestId` (destinos de dobra) — e os sistemas adivinhavam qual valia.
O alvo marcado "Lua" convivia com destino de dobra "Proxima" e os
marcadores/telemetria discordavam.

### 27.2 A solução: `st.selIsWarp`

Uma única flag diz **o que o alvo marcado é**:

- `false` → o alvo é `BODIES[targetId]` — anel âmbar, marcador de seta,
  VIAJAR/AP funcionam normalmente
- `true` → o alvo é `WARP_DESTS[warpDestId]` — anel magenta DOBRA, a
  rota de dobra, e o piloto automático avisa "sem rota orbital"

Bônus: Lua/Marte em dobra **sincronizam** `targetId` — a dobra a eles
vira só o meio de chegar ao corpo que já era alvo.

### 27.3 A lista unificada na página inicial

O DESTINO virou uma **lista rolável única** (roda do mouse):

```
— SISTEMA SOLAR —   (9 corpos, distância real nave→corpo à direita)
— DOBRA —           (Plutão + 7 estrelas, distância em anos-luz)
```

O painel DOBRA ficou só com o essencial: nome do destino, distância,
velocidades, ENGATAR, telemetria e avisos — centralizado, com botão ✕.
Se o alvo marcado não tem rota de dobra (ex.: Júpiter), o painel avisa e
desabilita o engate.

### 27.4 Guardas

- `travelClick`/`retraceClick` recusam alvo-farol ("sem rota orbital")
- A fase `orbit` do AP exige alvo-corpo
- Ao lançar com farol marcado, `targetId` recai sobre a Terra — nunca
  indexa `WARP_DESTS` por engano
- A altura da lista conta os faróis dinamicamente — ao entrar o 11º
  destino o scroll já alcançava a última linha (antes o `nRows` fixo
  escondia o Gaia BH3)

### 27.5 O painel flutuante

O painel de dobra virou uma **janela flutuante**: a barra de título
arrasta para qualquer ponto da tela (integrada ao sistema de drag, com
offset de agarre), um botão **▸/▾** expande/recolhe a telemetria e os
avisos — compacto mostra só destino, velocidades e ENGATAR. O ✕ fecha.

Quando a rota está marcada e a bolha pode ser engatada, o botão DOBRA
da barra de ações ganha o **cometa de luz** — o mesmo efeito do
"INICIAR MISSÃO" da abertura: 14 pontos ciano com cauda correndo o
contorno, via `glowBorder` animado pelo `uiClock`. O critério é
centralizado em `warpCanEngage()` — o brilho só pulsa quando o ENGATAR
funcionaria de verdade.

Duas armadilhas de clique que a janela trouxe: o engolidor de arraste
dentro do painel fazia o `WM_LBUTTONUP` pular o `uiClick` (todos os
botões do painel "morriam") — o clique agora dispara sempre que o mouse
se moveu <6px entre down/up, e o `uiClick` itera os botões de trás para
frente, ignorando os que estão por baixo do painel.

### 27.6 O menu do ESC ganhou REINICIAR

`ESC → REINICIAR` chama `simReset()` (volta à fase `pre` com nave na
plataforma, preservando os cheats), fecha painéis, recoloca a janela
flutuante no centro, zera o scroll da lista e devolve a câmera à vista
inicial — missão nova sem fechar o jogo.

---

## Capítulo 28 — Fluxo de partículas na trajetória

### 28.1 O efeito

Sobre a linha tracejada da previsão correm **ondas de luz**: 8 pulsos × 12
partículas viajando do nariz ao fim da trajetória em loop (~11 s/volta).
Cada pulso: **cabeça clara** (pode estourar a branco no blend aditivo) e
**cauda alpha que esmaece sem morrer** (piso 0,15) — a "calda de luz".

### 28.2 A lição do comprimento de arco

A primeira versão distribuía partículas por **índice de ponto**
(`i/trajN`) — e com trajetórias de 9 pontos (impacto próximo) todas as 96
partículas se amontoavam num traço, invisíveis. A correção: distribuir por
**fração do comprimento de arco** (`trajBase`), interpolando posições —
as ondas cobrem a linha visível inteira com 9 ou 3.200 pontos.

### 28.3 Cor acompanha a linha

Ciano normal; **avermelhado quando a previsão termina em impacto** —
a mesma informação da linha reforçada nas partículas.

---

## Capítulo 29 — Ferramentas de depuração

| Gancho | Efeito |
|--------|--------|
| `build.bat` | compila `space.exe` + `simtest.exe` |
| `simtest.exe` | missão Terra→Lua headless — regressão de física |
| `SPACE_AUTOSHOT` | capturas variadas do voo |
| `SPACE_BODYSHOT=<corpo>[,dist]` | foca um corpo e grava PNG |
| `SPACE_MENUSHOT=<sel>` | página inicial em 3 posições de scroll |
| `SPACE_WARPSHOT=<idx>[,v=N][,eng][,orb][,cp][,nopan][,fast][,d=dist]` | dobra: destino, v alvo, engatado, em órbita, cabine, sem painel, acelerado, zoom |
| `SPACE_ESC` | menu do ESC sobre a abertura |
| `SPACE_FLYTEST` / `SPACE_FLYMANUAL` | validação do voo manual |

Todas as capturas saem como `shot_*.png` na pasta `cpp/` — foi assim que
cada feature deste livro foi verificada visualmente.

---

---

## Capítulo 30 — Gaia BH3: um buraco negro de verdade

O décimo-primeiro destino da tabela de dobra não é uma estrela — é o
**buraco negro estelar mais massivo já encontrado na Via Láctea**, medido
pela sonda Gaia (EDR3, anúncio de 2024): um objeto de ~33 M☉ num binário
adormecido em Aquila, a ~1.926 al do Sol. No jogo ele fica na distância
medida real — **1.926 al** —
na direção entre Vega e Betelgeuse.

### Os dados reais

| Grandeza | Valor | Como entra no jogo |
|---|---|---|
| Massa | 33 M☉ | μ = 4,38×10²¹ m³/s² — puxa como qualquer corpo |
| Raio de Schwarzschild | r_s = 2GM/c² ≈ **97,5 km** | o campo `horiz` do farol |
| Esfera de fótons | 1,5·r_s ≈ 146 km | aviso de alerta |
| ISCO real | 6·GM/c² = 3·r_s ≈ 292 km | última órbita circular estável |
| ISCO no jogo | alerta abaixo de 6·r_s ≈ 585 km | margem conservadora de 2× |
| Disco de acreção | ρ ∈ [2,5·r_s, ~22·r_s] ≈ [244, 2.200] km | travessia → INCINERADA |
| Sombra | ≈ 2,6·r_s ≈ 254 km | a esfera negra renderizada |
| Chegada de dobra | **50.000 km ≈ 510·r_s** | `rArr = 1e8`, para em rArr·0,5 |
| Estado real | binário **adormecido** | no jogo ganhou um disco residual (licença audaciosa) |

O `WarpDest` ganhou o campo `horiz` (0 = farol normal). Para o Gaia BH3,
`horiz` = r_s calculado na tabela. Todo o resto do motor trata o buraco
negro com as mesmas regras dos demais faróis — **só muda a escala da
morte**: não há fotosfera; a fronteira é o horizonte.

### O que acontece perto dele

**Gravidade.** É a mesma lei `a = −μr̂/r²` — nada de exótico na
integração. A diferença é que o poço vai fundo de verdade: na órbita
baixa a velocidade local passa de 0,1 c e a velocidade de escape chega a
frações de c (o painel mostra `v de escape local` em c).

**Os alertas** — por faixas de distância em unidades de r_s:

```
d < 1,15·r_s  →  HORIZONTE DE EVENTOS IMINENTE — sem retorno
d < 1,5·r_s   →  ESFERA DE FÓTONS — a luz orbita aqui
d < 6·r_s     →  ABAIXO DO ISCO — nenhuma órbita circular estável
d < 1.000·r_s →  MARÉS EXTREMAS — τ/t = √(1 − r_s/d)
d < 10⁵·r_s   →  POÇO PROFUNDO — τ/t e distância ao horizonte
```

A telemetria do painel CORPO vira relatório relativístico: `r_s`,
`distância ao horizonte`, **dilatação τ/t = √(1 − r_s/d)** (o fator de
Schwarzschild — o tempo passa mais devagar para a nave vista de longe) e
`v de escape local = c·√(r_s/d)`.

**O disco de acreção.** Plano fino inclinado ~22° contra a eclíptica, do
ISCO ao raio externo (~2.200 km ≈ 22 r_s). Atravessá-lo — ou permanecer
dentro — incinera: `INCINERADA — entrou no disco de acreção`. O teste de
travessia usa a normal n̂ = (0, 0,927, 0,375): altura sobre o plano
`h = rel·n̂ < 66 km` com raio no plano `ρ ∈ [2,5·r_s, 1,05·r_disco]` — e a
mesma normal desenha o disco no render.

**O horizonte.** Se a posição da nave — ou o segmento de um passo de
física — tocar a esfera de r_s, `ENGOLIDA`: *"A nave cruzou o horizonte
de eventos de Gaia BH3 — nem a luz escapa de volta."* Como r_s tem só
97,5 km, o cheque é 3D (`segMinDist3`) — passar "por cima" do buraco não
mata, só atravessar a esfera. Os passos adaptativos afunilam a 2 ms
perto do horizonte, mas mesmo que o passo salte por cima, o segmento
entrega a travessia.

### O visual — Gargantua de geometria e partículas

O buraco é composto de três camadas desenhadas por frame:

**1. A sombra** — esfera negra comum que **oculta** as estrelas atrás
dela (write-depth). Escala "colossal": o raio renderizado cresce até
10× o real conforme a nave se aproxima, travado para nunca engolfar a
nave visualmente — de longe o buraco já domina o céu, de perto ele
enche a tela de verdade.

**2. A textura assada** — uma textura procedural de 256² num quad voltado
à câmera (blend aditivo): elipse do disco com temperatura por raio,
anel de fótons em gaussiana fina na borda da sombra e o arco lensado —
a face de trás do disco dobrada por cima/baixo.

**3. As partículas** — 720 pontos em órbita no plano do disco (a mesma
normal (0, 0,927, 0,375) que a física usa para incinerar — o disco que
você vê é o disco que mata). Cada partícula tem:

```
raio     ρ ∈ [sombra, 1,1·r_disco]   — densidade ∝ r^-1,6
ângulo   a = a₀ + t·ω(ρ),  ω ∝ ρ^-3/2 — rotação kepleriana diferencial
cor      branco-quente → laranja → vermelho profundo (temperatura)
Doppler  lado que se aproxima da câmera ×1,7, que recua ×0,55
```

mais ~200 partículas de arco num anel no plano da tela ao redor da
sombra — só os trechos superior e inferior desenhados, imitando o
"capacete" do Gargantua (a lente dobra a face de trás do disco por
sobre o horizonte). O resultado é um disco que **gira de verdade**, com
o redemoinho da rotação diferencial visível.

É aproximação honesta: o disco real de Gargantua sai de ray-tracing
relativista (o "Interstellar" usou o código de Kip Thorne); aqui o
efeito líquido sai de uma textura 2D + 920 quads — e é exatamente por
isso que não trava.

### Chegada — e os dois bugs que ela revelou

A dobra desengata a **50.000 km** do centro (`rArr = 1e8` m, a nave para
em rArr·0,5) e insere órbita circular — ~9.200 km/s ≈ 0,03 c, ~510 r_s,
seguro acima do disco. A previsão de trajetória integra o μ do buraco e
marca `IMPACTO PREVISTO — Gaia BH3` quando a linha de queda cruza r_s.

Chegar tão perto expôs dois bugs que nenhum outro destino revelaria:

**A fuga balística.** A gravidade dos faróis só liga quando `warpV < 0,5`
— e a bolha decaía suavemente de ~10⁵c para não cortar o efeito visual.
Em timewarp alto, esse decaimento durava milhões de segundos-sim: a nave
chegava, ganhava a órbita circular de 9.360 km/s e saía voando em linha
reta sem gravidade nenhuma — encontramos ela a 50 UA de distância,
escapada. Correção: na chegada `warpV` cai direto para 0,4 — a física
liga no instante do desengate e o fade visual continua.

**A órbita de um segundo.** A 50.000 km de 33 M☉ o período orbital é
~1,4 s — e o passo adaptativo liberava 2 s: a órbita virava salto
numérico e se destruía numa iteração. Correção: perto de um buraco
negro o passo é limitado a **1% do tempo dinâmico local √(r³/μ)** —
a escala de tempo do próprio poço dita o passo, não mais faixas fixas
de altitude.

E um terceiro, de desempenho: com passos de milissegundos, o timewarp
alto pedia ~10⁵ integrações por quadro — o jogo "travava". `advance()`
ganhou teto de 4.000 sub-passos por frame: perto do horizonte o relógio
da missão simplesmente anda mais devagar que o timewarp pedido, em vez
de congelar a tela.

### Os dois relógios — o tempo da nave não é o da Terra

A nave agora carrega um segundo relógio, `clockShip`: o **tempo próprio
τ**, integrado a cada sub-passo de física:

```
dτ/dt = √(1 − r_s/d)   ·   √(1 − v²/c²)
        gravitacional        cinemática
```

O fator gravitacional usa o primário local (r_s = 2μ/c² de qualquer
corpo — só é mensurável perto do BH); o cinemático usa a velocidade
real da nave. Dentro da bolha de dobra τ = t — o interior da métrica
é plano, coerente com a gravidade desligada lá dentro. A Terra conta
o tempo coordenado `st.clock`.

O painel INFO da cabine mostra as duas datas — `Data na nave` (τ) e
`Data na Terra` (t), data civil a partir da época de lançamento
**14/03/2037** — e, quando divergem mais de meio segundo, a linha
`Defasagem τ`. Verificado em simulação: **100 dias de órbita a 52 mil
km do horizonte deixaram a nave ~3,3 horas atrasada** — o efeito de
Miller planet em escala de jogo.

### O que ainda é Newtoniano

Aos ~0,1 c nas órbitas baixas a mecânica do jogo já grita por relatividade:
não há precessão relativística do periastro, não há espaguetificação
simulada (só o aviso) e a geodésica dentro da esfera de fótons é
newtoniana — a velocidade orbital usa o μ clássico, não a métrica. O que
já é relativista de verdade: a dilatação do tempo próprio (τ integra e
as datas divergem — ver "Os dois relógios") e o horizonte como fronteira
absoluta — entrou, acabou.

---

## Capítulo 31 — Limitações honestas da Parte II

O que a dobra **não** modela (de propósito):

- **Geometria completa da métrica** — a nave se desloca a v·c; não
  simulamos o tensor, horizontes nem o campo de fótons no casco
- **Movimento próprio dos faróis** — Proxima tem movimento próprio real
  (~3,8″/ano); aqui são pontos fixos heliocêntricos
- **Alpha Cen como sistema triplo** — modelada como massa única 2 M☉
  (A+B); Proxima é um farol separado
- **Física galáctica** — a 26 mil al domina o potencial do disco/bojo, não
  um ponto; GC e Andrômeda são faróis simbólicos
- **Órbitas inclinadas dos exoplanetas** — nada orbita os faróis; são
  fontes pontuais de gravidade
- **Dilatação só no primário local** — o τ da nave soma a dilatação do
  corpo/farol dominante; poços sobrepostos (Sol+BH) não se compõem, e a
  Terra é tomada como tempo coordenado puro
- **A energia exótica não custa nada** — mostramos −15 M☉, mas não há
  "combustível de dobra"; engatar é livre
- **Curvas temporais fechadas** — os avisos existem, o paradoxo não é
  simulado

O que é **fiel**: f(r), θ e ρ_E de Alcubierre, a integral da energia
exótica, v = w³c, τ = t dentro da bolha, gravitação real dos faróis,
inserção orbital na chegada, contato com a fotosfera, SOI de Laplace e a
aberração visual do túnel.

---

*Fim da Parte II. Que suas bolhas sejam estáveis, seus poços orbitáveis — e seus horizontes, respeitados.*
