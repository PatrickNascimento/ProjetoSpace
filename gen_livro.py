#!/usr/bin/env python3
# gen_livro.py — gera livro.html (one-page) a partir de LIVRO.md
# Uso:  python gen_livro.py
import re, html

SRC = open('LIVRO.md', encoding='utf-8').read().split('\n')

# ---------------------------------------------------------------- helpers
def esc(s): return html.escape(s, quote=False)

def inline(s):
    s = esc(s)
    s = re.sub(r'\*\*(.+?)\*\*', r'<strong>\1</strong>', s)
    s = re.sub(r'`(.+?)`', r'<code>\1</code>', s)
    s = re.sub(r'\*(.+?)\*', r'<em>\1</em>', s)
    return s

def frac(n, d):
    return f'<span class="f"><span class="n">{n}</span><span class="d">{d}</span></span>'

def sq(inner):
    return f'<span class="rt"><i>{inner}</i></span>'

# ------------------------------------------------- fórmulas tipografadas
# chave = substring distintiva do bloco de código no .md
EQ = [
 ("ângulo(t)  = ang0 + ω·t", f'''<div class="eq l">
ângulo(t) = a<sub>0</sub> + ω·t <span class="lbl">onde ω = 2π/T</span><br>
p⃗(t) = a·(cos ângulo, 0, sin ângulo) + p⃗<sub>parente</sub><br>
v⃗(t) = a·ω·(−sin ângulo, 0, cos ângulo) + v⃗<sub>parente</sub></div>'''),

 ("SOI = a · (μ_corpo / μ_parente)^0.4", f'''<div class="eq">
SOI = a · <span class="pw">{frac("μ<sub>corpo</sub>","μ<sub>parente</sub>")}</span><sup>0,4</sup>
<span class="lbl">esfera de influência de Laplace</span></div>'''),

 ("a⃗ = Σ", f'''<div class="eq">
a⃗ = <span class="bo">Σ</span><sub>i</sub> −μ<sub>i</sub> ·
{frac("p⃗ − p⃗<sub>i</sub>", "|p⃗ − p⃗<sub>i</sub>|<sup>3</sup>")}
<span class="lbl">soma sobre todos os corpos, cada subpasso</span></div>'''),

 ("v += a·h ;  p += v·h", f'''<div class="eq">
v⃗ ← v⃗ + a⃗·h&nbsp;&nbsp;&nbsp;;&nbsp;&nbsp;&nbsp;p⃗ ← p⃗ + v⃗·h
<span class="lbl">Euler semi-implícito — v primeiro, depois p</span></div>'''),

 ("Δv = vₑ · ln(m₀ / m_f)", f'''<div class="eq">
Δv = v<sub>e</sub> · ln {frac("m<sub>0</sub>", "m<sub>f</sub>")}
<span class="lbl">Tsiolkovsky — v<sub>e</sub> = I<sub>sp</sub>·g<sub>0</sub> = 4.413 m/s</span></div>'''),

 ("F = TWR_PAD · m₀ · g₀", f'''<div class="eq l">
F = TWR<sub>pad</sub> · m<sub>0</sub> · g<sub>0</sub>
<span class="lbl">dimensionado na decolagem, TWR = 1,42</span><br>
ṁ = F / v<sub>e</sub> <span class="lbl">fluxo de massa, kg/s</span></div>'''),

 ("ρ(alt) = ρ₀ · e^(−alt/H)", f'''<div class="eq">
ρ(alt) = ρ<sub>0</sub> · e<sup>−alt/H</sup>
<span class="lbl">modelo exponencial — H = altura de escala</span></div>'''),

 ("a⃗_drag = −½ · ρ · |v⃗_atm|", f'''<div class="eq">
a⃗<sub>drag</sub> = −½ · ρ · |v⃗<sub>atm</sub>| · {frac("C<sub>d</sub>·A", "m")} · v⃗<sub>atm</sub>
<span class="lbl">v⃗<sub>atm</sub> desconta a rotação da atmosfera</span></div>'''),

 ("energia específica:", f'''<div class="eq l">
energia específica&nbsp;&nbsp; ε = {frac("v<sup>2</sup>","2")} − {frac("μ","r")}<br>
semi-eixo maior&nbsp;&nbsp;&nbsp;&nbsp;&nbsp;&nbsp; a = −{frac("μ","2ε")}
<span class="lbl">ε &lt; 0 ⇒ órbita ligada</span><br>
excentricidade&nbsp;&nbsp;&nbsp;&nbsp;&nbsp;&nbsp;&nbsp; e⃗ =
{frac("(v²−μ/r)·r⃗ − (r⃗·v⃗)·v⃗", "μ")}<br>
periastro / apoastro&nbsp; r<sub>p</sub> = a(1−e)&nbsp;&nbsp;&nbsp;r<sub>a</sub> = a(1+e)<br>
movimento médio&nbsp;&nbsp;&nbsp;&nbsp; n = {sq("μ/a<sup>3</sup>")}</div>'''),

 ("tan(E/2) = √((1−e)/(1+e))", f'''<div class="eq l">
tan {frac("E","2")} = {sq(frac("1−e","1+e"))} · tan {frac("ν","2")}<br>
M = E − e·sin E <span class="lbl">equação de Kepler</span></div>'''),

 ("a_t = (r₁ + r₂)/2", f'''<div class="eq l">
a<sub>t</sub> = {frac("r<sub>1</sub> + r<sub>2</sub>","2")}
<span class="lbl">semi-eixo da transferência</span><br>
t<sub>H</sub> = π · {sq(frac("a<sub>t</sub><sup>3</sup>","μ"))}
<span class="lbl">tempo de viagem — meio período</span></div>'''),

 ("ângulo_alvo(ignição) = θ_s + π − ω_t·t_H", f'''<div class="eq l">
ângulo<sub>alvo</sub>(ignição) = θ<sub>s</sub> + π − ω<sub>t</sub>·t<sub>H</sub>
= θ<sub>s</sub> + lead<br>
lead = π − ω<sub>t</sub> · t<sub>H</sub>
<span class="lbl">ângulo de fase da Apollo — Lua: ≈ 114,4°</span></div>'''),

 ("err(t) = wrapPi(ângulo_alvo − ângulo_nave − lead)", f'''<div class="eq">
err(t) = wrapPi(&nbsp;ângulo<sub>alvo</sub> − ângulo<sub>nave</sub> − lead&nbsp;)
<span class="lbl">erro angular da janela</span></div>'''),

 ("t = mod2π(err)/dErr", f'''<div class="eq l">
t = mod2π(err)/dErr&nbsp;&nbsp;&nbsp;<span class="lbl">dErr &gt; 0</span><br>
t = mod2π(−err)/(−dErr)&nbsp;&nbsp;&nbsp;<span class="lbl">dErr &lt; 0 — planetas internos</span></div>'''),

 ("a_net  = (F/m)·0,9 − g_local", f'''<div class="eq l">
a<sub>net</sub> = (F/m)·0,9 − g<sub>local</sub>
<span class="lbl">margem de 10% no empuxo</span><br>
v<sub>max</sub> = {sq("2 · a<sub>net</sub> · alt")} + 4 m/s<br>
|v⃗<sub>solo</sub>| &gt; v<sub>max</sub> ⇒ empuxo total&nbsp;&nbsp;;&nbsp;&nbsp;senão ⇒ cortado</div>'''),

 ("f(r) = [ tanh σ(r+R)", f'''<div class="eq">
f(r) = {frac("tanh σ(r+R) − tanh σ(r−R)", "2·tanh σR")}
<span class="lbl">degrau suave — 1 dentro, 0 fora, parede ~1/σ</span></div>'''),

 ("θ = v_s · (x_s/r_s)", f'''<div class="eq">
θ = v<sub>s</sub> · {frac("x<sub>s</sub>","r<sub>s</sub>")} · f′(r<sub>s</sub>)
<span class="u">[1/m]</span>
<span class="lbl">&lt;0 à frente (contrai) · &gt;0 atrás (expande)</span></div>'''),

 ("ρ_E = −(c⁴/8πG)", f'''<div class="eq">
ρ<sub>E</sub> = −{frac("c<sup>4</sup>","8πG")} · v<sup>2</sup> ·
{frac("ρ<sup>2</sup>","4r<sup>2</sup>")} · f′<sup>2</sup>
<span class="u">[J/m³]</span> <span class="lbl">sempre negativa — matéria exótica</span></div>'''),

 ("E = ∫∫ ρ_E dV", f'''<div class="eq l">
E = <span class="bo">∬</span> ρ<sub>E</sub> dV =
<span class="bo">∬</span> ρ<sub>E</sub> · 2πρ dρ dx
<span class="lbl">malha numérica 220×140, simetria cilíndrica ±3R</span><br>
M<sub>ex</sub> = {frac("E","c<sup>2</sup>")}
<span class="lbl">kg — negativo</span></div>'''),

 ("v = w³ · c", f'''<div class="eq">
v = w<sup>3</sup> · c&nbsp;&nbsp;&nbsp;&nbsp;w = ∛(v/c)
<span class="lbl">escala Star Trek — w=1 → c, w=2 → 8c, w≈4,6 → 100c</span></div>'''),

 ("zona = min( 30 UA , SOI )", f'''<div class="eq">
zona = min(&nbsp;30 UA&nbsp;,&nbsp;SOI&nbsp;)&nbsp;&nbsp;&nbsp;
SOI = d·(μ/μ<sub>☉</sub>)<sup>0,4</sup> <span class="lbl">Laplace</span></div>'''),

 ("r_arr = max( rVis·20", f'''<div class="eq l">
r<sub>arr</sub> = max(&nbsp;r<sub>vis</sub>·20 , min(30 UA, SOI/2) ,
{frac("μ","(0,3c)<sup>2</sup>")}·1,2&nbsp;)<br>
v = {sq("μ / r<sub>arr</sub>")} <span class="lbl">tangente na eclíptica —
órbita circular de chegada</span></div>'''),

 ("ε_rel < 0   e   v_rel ≤ 1,08 · v_circ(r)", f'''<div class="eq">
ε<sub>rel</sub> &lt; 0&nbsp;&nbsp;&nbsp;e&nbsp;&nbsp;&nbsp;
v<sub>rel</sub> ≤ 1,08 · v<sub>circ</sub>(r)
<span class="lbl">captura → órbita quase circular na altitude de encontro</span></div>'''),

 ("v_ef = (v⃗_nave − v⃗_alvo)", f'''<div class="eq l">
v<sub>ef</sub> = (v⃗<sub>nave</sub> − v⃗<sub>alvo</sub>)·û
+ warpV·c·(warpDir·û)<br>
û = {frac("p⃗<sub>alvo</sub> − p⃗<sub>nave</sub>",
"|p⃗<sub>alvo</sub> − p⃗<sub>nave</sub>|")}
<span class="lbl">direção ao alvo</span></div>'''),
]

# demos: inseridos ao fim do capítulo indicado
DEMOS = {
 9:  'hoh',
 20: 'alc',
 24: 'tun',
 25: 'mw',
 28: 'arc',
}

DEMO_HTML = {
 'alc': '''<div class="demo"><div class="dl">LAB · MÉTRICA DE ALCUBIERRE — f(r), malha deformada e energia exótica ao vivo</div>
<canvas id="cv-alc" width="880" height="310"></canvas>
<div class="row">v da bolha <input id="al-v" type="range" min="0" max="100" value="10" step="0.5">
<span class="val" id="al-out">—</span></div></div>''',
 'hoh': '''<div class="demo"><div class="dl">LAB · TRANSFERÊNCIA DE HOHMANN — o ângulo de fase em movimento</div>
<canvas id="cv-hoh" width="880" height="380"></canvas>
<div class="row"><button id="hh-lua" class="on">Terra → Lua</button>
<button id="hh-mar">Terra → Marte</button><span class="val" id="hh-out">—</span></div></div>''',
 'tun': '''<div class="demo"><div class="dl">LAB · TÚNEL DA PROA — aberração do campo estelar em dobra</div>
<canvas id="cv-tun" width="880" height="320"></canvas>
<div class="row">v da bolha <input id="tn-v" type="range" min="0" max="200" value="0" step="1">
<span class="val" id="tn-out">0c</span></div></div>''',
 'mw': '''<div class="demo"><div class="dl">LAB · A VIA LÁCTEA VISTA DE CIMA — disco, limite e órbita do Sol</div>
<canvas id="cv-mw" width="880" height="400"></canvas></div>''',
 'arc': '''<div class="demo"><div class="dl">LAB · FLUXO POR COMPRIMENTO DE ARCO — o bug das partículas amontoadas</div>
<canvas id="cv-arc" width="880" height="240"></canvas>
<div class="row"><button id="ar-idx">por índice de ponto</button>
<button id="ar-arc" class="on">por comprimento de arco</button>
<span class="val" id="ar-out">—</span></div></div>''',
}

# ---------------------------------------------------------------- parse
secs = []            # (num, title, html)
part2_at = None
cur = None           # dict acumulador
i = 0
in_code = False
code_buf = []
in_table = False
tbl_rows = []
para_buf = []
list_tag = None      # 'ul' | 'ol' | None
li_buf = []

def flush_para():
    global para_buf
    if para_buf:
        cur['h'].append(f'<p>{inline(" ".join(para_buf))}</p>')
        para_buf = []

def flush_li():
    global li_buf
    if li_buf:
        cur['h'].append(f'<li>{inline(" ".join(li_buf))}</li>'); li_buf = []

def flush_list():
    global list_tag
    flush_li()
    if list_tag: cur['h'].append(f'</{list_tag}>'); list_tag = None

def flush_table():
    global in_table, tbl_rows
    if not in_table: return
    out = ['<table class="tbl">']
    for k, row in enumerate(tbl_rows):
        cells = [c.strip() for c in row.strip().strip('|').split('|')]
        if k == 1 and all(set(c) <= set('-: ') for c in cells):
            continue                      # separador |---|
        tag = 'th' if k == 0 else 'td'
        out.append('<tr>' + ''.join(f'<{tag}>{inline(c)}</{tag}>' for c in cells) + '</tr>')
    out.append('</table>')
    cur['h'].append(''.join(out))
    in_table = False; tbl_rows = []

def eq_or_code(block):
    text = '\n'.join(block)
    for needle, rep in EQ:
        if needle in text:
            cur['h'].append(rep)
            return
    cur['h'].append(f'<pre class="code">{esc(text)}</pre>')

for line in SRC:
    if in_code:
        if line.strip().startswith('```'):
            in_code = False; eq_or_code(code_buf); code_buf = []
        else: code_buf.append(line)
        continue

    m = re.match(r'^## Capítulo (\d+) — (.+)$', line)
    if m:
        flush_para(); flush_list(); flush_table()
        if cur: secs.append(cur)
        cur = {'n': int(m.group(1)), 't': m.group(2).strip(), 'h': []}
        continue
    if cur is None:
        if line.startswith('# PARTE II'):
            part2_at = 19
        continue

    if line.strip().startswith('```'):
        flush_para(); flush_list(); flush_table(); in_code = True; code_buf = []; continue
    if line.strip() == '---' or line.strip() == '':
        flush_para(); flush_list(); flush_table(); continue
    if line.startswith('### '):
        flush_para(); flush_list(); flush_table()
        cur['h'].append(f'<h3>{inline(line[4:].strip())}</h3>'); continue
    if line.lstrip().startswith('|'):
        flush_para(); flush_list(); in_table = True; tbl_rows.append(line); continue
    flush_table()
    mn = re.match(r'^(\d+)\.\s', line.strip())
    if mn or line.strip().startswith('- '):
        flush_para()
        tag = 'ol' if mn else 'ul'
        if list_tag != tag: flush_list(); cur['h'].append(f'<{tag}>'); list_tag = tag
        flush_li()
        li_buf.append(re.sub(r'^\d+\.\s|-\s', '', line.strip()))
        continue
    if list_tag and line[:1] in ' \t' and line.strip():
        li_buf.append(line.strip())          # continuação indentada do item
        continue
    flush_list()
    para_buf.append(line.strip())

flush_para()
if cur: secs.append(cur)

# ---------------------------------------------------------------- TOC
toc = ['<div class="pt">PARTE I · SIMULADOR ORBITAL</div>']
body = []
for s in secs:
    if s['n'] == 19: toc.append('<div class="pt">PARTE II · MOTOR DE DOBRA</div>')
    toc.append(f'<a href="#cap{s["n"]}">{s["n"]:02d} · {s["t"]}</a>')
    demo = DEMO_HTML.get(DEMOS.get(s['n'], ''), '')
    h = '\n'.join(s['h']) + demo
    if s['n'] == 19:
        body.append('<div class="part" id="parte2"><div class="t">PARTE II</div>'
                    '<div class="s">o port C++/Direct3D 11 e o motor de dobra de Alcubierre</div></div>')
    body.append(f'<section class="cap" id="cap{s["n"]}">'
                f'<h2><span class="n">{s["n"]:02d}</span>{s["t"]}</h2>{h}</section>')

CSS = r'''
:root{
 --bg:#04070d;--panel:rgba(10,21,37,.86);--edge:rgba(120,215,255,.16);--edge2:rgba(120,215,255,.42);
 --cy:#7fd8ff;--cy2:#b8e9ff;--am:#ffb050;--mg:#e88fff;--red:#ff8a76;--grn:#8fe0a8;
 --tx:#cfe0ee;--dim:#7e93a6}
*{box-sizing:border-box}
html{scroll-behavior:smooth}
body{margin:0;background:var(--bg);color:var(--tx);font:15px/1.68 "Segoe UI",system-ui,sans-serif}
#stars{position:fixed;inset:0;z-index:-1}
#prog{position:fixed;top:0;left:0;height:2px;width:0;z-index:60;
 background:linear-gradient(90deg,var(--cy),var(--mg))}
header{position:fixed;top:0;left:0;right:0;z-index:50;display:flex;align-items:center;gap:1.2rem;
 padding:.5rem 1.1rem;background:rgba(4,8,14,.88);backdrop-filter:blur(7px);
 border-bottom:1px solid var(--edge);font:12px/1.4 Consolas,monospace}
header .t{color:var(--cy);letter-spacing:.22em}
header .s{color:var(--dim);letter-spacing:.06em}
#toc{position:fixed;top:44px;left:0;bottom:0;width:236px;overflow-y:auto;padding:1rem .7rem 2rem;z-index:40;
 border-right:1px solid var(--edge);background:rgba(4,9,16,.7);backdrop-filter:blur(5px);
 font:11.5px/1.5 Consolas,monospace;scrollbar-width:thin}
#toc a{display:block;color:var(--dim);text-decoration:none;padding:.16rem .45rem;border-left:2px solid transparent}
#toc a:hover{color:var(--cy)}
#toc a.on{color:var(--cy2);border-left-color:var(--cy);background:rgba(120,215,255,.07)}
#toc .pt{color:var(--am);margin:.85rem 0 .25rem;font-size:10.5px;letter-spacing:.16em}
main{padding:0 20px 6rem 258px}
.col{max-width:880px;margin:0 auto}
.hero{min-height:64vh;display:flex;flex-direction:column;justify-content:center;padding:4rem 0 2rem}
.hero .kick{font:12px Consolas,monospace;color:var(--am);letter-spacing:.3em}
.hero h1{font:700 2.9rem/1.15 Consolas,monospace;color:#eaf6ff;margin:.3em 0 .15em;letter-spacing:.02em}
.hero h1 em{font-style:normal;color:var(--cy);text-shadow:0 0 26px rgba(127,216,255,.55)}
.hero .sub{max-width:560px;color:var(--dim);font-size:1.02rem}
.hero .badges{display:flex;gap:.7rem;margin-top:1.4rem;flex-wrap:wrap}
.hero .b{border:1px solid var(--edge2);border-radius:6px;padding:.35rem .8rem;
 font:11px Consolas,monospace;color:var(--cy);letter-spacing:.1em}
.hero .b.a{border-color:rgba(255,176,80,.5);color:var(--am)}
.part{margin:4rem 0 0;padding:2.4rem 1.7rem;text-align:center;border:1px solid rgba(255,176,80,.4);
 border-radius:12px;background:linear-gradient(180deg,rgba(45,28,9,.55),rgba(10,21,37,.85))}
.part .t{color:var(--am);font:700 1.55rem Consolas,monospace;letter-spacing:.22em}
.part .s{color:var(--dim);font:12.5px Consolas,monospace;margin-top:.5em}
.cap{margin:2.6rem 0;padding:1.5rem 1.7rem;background:var(--panel);border:1px solid var(--edge);border-radius:10px}
.cap h2{font:600 1.22rem Consolas,monospace;color:var(--cy);margin:.1em 0 .9em;display:flex;gap:.65em;align-items:baseline}
.cap h2 .n{color:var(--am);font-size:.74em;border:1px solid rgba(255,176,80,.45);border-radius:5px;
 padding:.1em .5em;letter-spacing:.08em}
h3{color:var(--cy2);font:600 .98rem Consolas,monospace;margin:1.55em 0 .35em;letter-spacing:.03em}
p{margin:.55em 0}
ul{margin:.4em 0;padding-left:1.3em}
li{margin:.3em 0}
strong{color:#ecf5fd}
em{color:#b9d4e8}
code{font-family:Consolas,monospace;color:var(--am);background:rgba(255,176,80,.09);
 padding:.08em .34em;border-radius:4px;font-size:.9em}
.code{display:block;background:#060d18;border:1px solid var(--edge);border-left:3px solid var(--am);
 border-radius:6px;padding:.8em 1em;font:12.5px/1.62 Consolas,monospace;color:#b4cde0;
 white-space:pre;overflow-x:auto;margin:.9em 0}
.tbl{width:100%;border-collapse:collapse;margin:1em 0;font:12.5px/1.5 Consolas,monospace}
.tbl th{color:var(--cy);text-align:left;padding:.35em .6em;border-bottom:1px solid var(--edge2);font-weight:600}
.tbl td{padding:.3em .6em;border-bottom:1px solid rgba(120,215,255,.07)}
.tbl tr:hover td{background:rgba(120,215,255,.045)}
/* fórmulas */
.eq{display:table;margin:1em auto;padding:.65em 1.35em;background:rgba(8,20,36,.62);
 border:1px solid var(--edge);border-left:3px solid var(--cy);border-radius:6px;
 font:italic 1.13em "Cambria Math","STIX Two Math",Georgia,serif;color:#eaf5fd;text-align:center}
.eq.l{display:block;text-align:left}
.eq .lbl{font-style:normal;font-size:.66em;color:var(--dim);margin-left:.9em;font-family:Consolas,monospace}
.eq .u{font-style:normal;font-size:.72em;color:var(--am);margin-left:.7em;font-family:Consolas,monospace}
.f{display:inline-flex;flex-direction:column;vertical-align:middle;margin:0 .22em;text-align:center}
.f>.n{border-bottom:1.4px solid currentColor;padding:0 .4em}
.f>.d{padding:0 .4em}
.rt{display:inline-block;vertical-align:middle}
.rt::before{content:"√";margin-right:-.02em}
.rt>i{font-style:inherit;border-top:1.4px solid currentColor;padding:0 .18em}
.bo{font-size:1.45em;vertical-align:-.1em;font-style:normal}
sup,sub{font-size:.66em;line-height:0}
/* demos */
.demo{margin:1.5em 0 .4em;border:1px solid var(--edge);border-radius:10px;background:#050b14;padding:.9rem}
.demo .dl{font:10.5px Consolas,monospace;color:var(--dim);letter-spacing:.14em;margin-bottom:.55rem}
.demo canvas{width:100%;display:block;border-radius:6px}
.demo .row{display:flex;gap:.9rem;align-items:center;margin-top:.6rem;
 font:12px Consolas,monospace;color:var(--dim);flex-wrap:wrap}
.demo input[type=range]{flex:1;accent-color:var(--cy)}
.demo .val{color:var(--cy)}
.demo button{background:rgba(120,215,255,.08);border:1px solid var(--edge2);color:var(--cy);
 font:11.5px Consolas,monospace;padding:.32em .9em;border-radius:5px;cursor:pointer}
.demo button.on{background:rgba(255,176,80,.14);color:var(--am);border-color:rgba(255,176,80,.55)}
footer{padding:2.5rem 0 1rem;text-align:center;font:12px Consolas,monospace;color:var(--dim)}
@media (max-width:1120px){ #toc{display:none} main{padding-left:20px} }
'''

JS = r'''
// ---------- fundo: campo de estrelas fixo ----------
(()=>{const c=document.getElementById('stars'),x=c.getContext('2d');let W,H,S=[];
const rs=()=>{W=c.width=innerWidth;H=c.height=innerHeight;S=[];
 for(let i=0;i<560;i++)S.push({x:Math.random()*W,y:Math.random()*H,z:.25+Math.random()*.75,p:Math.random()*6.28});};
addEventListener('resize',rs);rs();
(function f(t){x.clearRect(0,0,W,H);
 for(const s of S){const a=(.22+.6*Math.abs(Math.sin(t*.0005*s.z+s.p)))*s.z;
  x.fillStyle=`rgba(${170+70*s.z|0},${195+40*s.z|0},255,${a})`;
  x.fillRect(s.x,s.y,s.z*1.7,s.z*1.7);}
 requestAnimationFrame(f)})(0);})();

// ---------- barra de progresso + sumário ----------
addEventListener('scroll',()=>{const h=document.documentElement;
 document.getElementById('prog').style.width=
 (h.scrollTop/(h.scrollHeight-h.clientHeight)*100)+'%';});
const io=new IntersectionObserver(es=>es.forEach(e=>{if(e.isIntersecting)
 document.querySelectorAll('#toc a').forEach(a=>
  a.classList.toggle('on',a.getAttribute('href')==='#'+e.target.id));}),
 {rootMargin:'-25% 0px -65% 0px'});
document.querySelectorAll('.cap,.part').forEach(s=>io.observe(s));

// ---------- matemática de Alcubierre (port de sim.cpp) ----------
const CR=200,CSIG=.2,CL=299792458,G=6.674e-11,MSUN=1.989e30;
const aF =r =>(Math.tanh(CSIG*(r+CR))-Math.tanh(CSIG*(r-CR)))/(2*Math.tanh(CSIG*CR));
const aFd=r=>{const c1=Math.cosh(CSIG*(r+CR)),c2=Math.cosh(CSIG*(r-CR));
 return CSIG*(1/(c1*c1)-1/(c2*c2))/(2*Math.tanh(CSIG*CR));};
const aRE=(xs,rho,v)=>{const r=Math.hypot(xs,rho);if(r<1e-9)return 0;
 const fp=aFd(r);return -Math.pow(CL,4)/(8*Math.PI*G)*v*v*(rho*rho/(4*r*r))*fp*fp;};
const aKg=v=>{let E=0,nx=220,nr=140,xM=3*CR,dx=2*xM/nx,dr=3*CR/nr;
 for(let i=0;i<nx;i++){const xs=-xM+(i+.5)*dx;
  for(let j=0;j<nr;j++){const rho=(j+.5)*dr;E+=aRE(xs,rho,v)*2*Math.PI*rho*dr*dx;}}
 return E/(CL*CL);};

// ---------- DEMO 1 · laboratório da bolha ----------
(()=>{const c=document.getElementById('cv-alc');if(!c)return;const x=c.getContext('2d');
const sl=document.getElementById('al-v'),out=document.getElementById('al-out');
const W=c.width,H=c.height,mid=W*.46;
function draw(){
 const v=+sl.value;
 // esquerda: f(r) e f′(r)
 x.fillStyle='#060d18';x.fillRect(0,0,W,H);
 const L=Math.min(mid-40,340),cx=40+L/2,cy=H*.72,sc=L/2/(3*CR);
 x.strokeStyle='rgba(120,215,255,.18)';x.beginPath();x.moveTo(20,cy);x.lineTo(mid-18,cy);x.stroke();
 x.fillStyle='rgba(127,216,255,.14)';x.beginPath();
 for(let i=0;i<=200;i++){const r=-3*CR+i/200*6*CR,y=cy-aF(r)*H*.5,px=cx+r*sc;
  i?x.lineTo(px,y):x.moveTo(px,y);}
 x.lineTo(cx+3*CR*sc,cy);x.lineTo(cx-3*CR*sc,cy);x.fill();
 x.strokeStyle='#7fd8ff';x.lineWidth=1.6;x.beginPath();
 for(let i=0;i<=200;i++){const r=-3*CR+i/200*6*CR,y=cy-aF(r)*H*.5,px=cx+r*sc;
  i?x.lineTo(px,y):x.moveTo(px,y);}x.stroke();
 x.setLineDash([5,4]);x.strokeStyle='#ffb050';x.beginPath();
 let fmax=0;for(let i=0;i<=200;i++)fmax=Math.max(fmax,Math.abs(aFd(-3*CR+i/200*6*CR)));
 for(let i=0;i<=200;i++){const r=-3*CR+i/200*6*CR,y=cy-aFd(r)/fmax*H*.42,px=cx+r*sc;
  i?x.lineTo(px,y):x.moveTo(px,y);}x.stroke();x.setLineDash([]);
 x.fillStyle='#7fd8ff';x.font='11px Consolas';x.fillText('f(r) — forma da bolha',26,26);
 x.fillStyle='#ffb050';x.fillText("f′(r) — parede (onde mora a matéria exótica)",26,42);
 x.fillStyle='#7e93a6';x.fillText('−3R',cx-3*CR*sc-6,cy+14);x.fillText('0',cx-3,cy+14);
 x.fillText('+3R',cx+3*CR*sc-8,cy+14);x.fillText('r →',mid-46,cy+14);
 // direita: malha deformada — o "corte lateral" do Alcubierre
 const gx=mid+30,gw=W-gx-24,gyc=H*.5,ppm=gw/1400;
 x.strokeStyle='rgba(120,215,255,.10)';x.lineWidth=1;
 const disp=Math.min(v,20)*14;   // exagero visual do deslocamento −v·f(r)
 for(let gy=-5;gy<=5;gy++){x.beginPath();
  for(let i=0;i<=260;i++){const xm=-700+i/260*1400,r=Math.hypot(xm,gy*70);
   const px=gx+gw/2+(xm-disp*aF(r))*ppm,py=gyc+gy*70*.9;
   i?x.lineTo(px,py):x.moveTo(px,py);}x.stroke();}
 for(let k=-9;k<=9;k++){x.beginPath();
  for(let i=0;i<=160;i++){const ym=-450+i/160*900,xm=k*70,r=Math.hypot(xm,ym);
   const px=gx+gw/2+(xm-disp*aF(r))*ppm,py=gyc+ym*.9;
   i?x.lineTo(px,py):x.moveTo(px,py);}x.stroke();}
 // bolha + nave
 x.setLineDash([4,4]);x.strokeStyle='rgba(232,143,255,.8)';x.beginPath();
 x.arc(gx+gw/2,gyc,CR*ppm,0,7);x.stroke();x.setLineDash([]);
 x.fillStyle='rgba(255,176,80,.75)';x.beginPath();           // θ<0 à frente
 x.arc(gx+gw/2+CR*ppm*.72,gyc,7,0,7);x.fill();
 x.fillStyle='rgba(127,216,255,.75)';x.beginPath();          // θ>0 atrás
 x.arc(gx+gw/2-CR*ppm*.72,gyc,7,0,7);x.fill();
 x.fillStyle='#eaf6ff';x.beginPath();x.arc(gx+gw/2,gyc,3.4,0,7);x.fill();
 x.fillStyle='#7e93a6';x.font='11px Consolas';
 x.fillText('malha do espaço-tempo — deslocamento ∝ v·f(r)',gx+4,H-14);
 x.fillStyle='#ffb050';x.fillText('θ<0 contrai',gx+gw/2+26,gyc-CR*ppm-8);
 x.fillStyle='#7fd8ff';x.fillText('θ>0 expande',gx+gw/2-108,gyc-CR*ppm-8);
 // leitura
 const w=Math.cbrt(Math.max(v,1e-9)),kg=v>0?aKg(v):0,ms=kg/MSUN;
 out.textContent=`v=${v}c (w=${w.toFixed(2)}) → energia exótica ≈ ${ms.toFixed(1)} M☉`;
}
sl.oninput=draw;draw();})();

// ---------- DEMO 2 · Hohmann e o ângulo de fase ----------
(()=>{const c=document.getElementById('cv-hoh');if(!c)return;const x=c.getContext('2d');
const out=document.getElementById('hh-out');
const BL=document.getElementById('hh-lua'),BM=document.getElementById('hh-mar');
const P={lua:{mu:3.986e14,r1:6.671e6,r2:3.844e8,cc:'#6fa8ff',nm:'Lua'},
         mar:{mu:1.327e20,r1:1.496e11,r2:2.279e11,cc:'#ff9a5c',nm:'Marte'}};
let mode='lua';
BL.onclick=()=>{mode='lua';BL.classList.add('on');BM.classList.remove('on');};
BM.onclick=()=>{mode='mar';BM.classList.add('on');BL.classList.remove('on');};
const kepler=(M,e)=>{let E=M;for(let i=0;i<6;i++)E-=(E-e*Math.sin(E)-M)/(1-e*Math.cos(E));return E;};
function draw(t){
 const p=P[mode],W=c.width,H=c.height,cx=W*.5,cy=H*.55,R=Math.min(H*.42,W*.36);
 const at=(p.r1+p.r2)/2,e=1-p.r1/at,tH=Math.PI*Math.sqrt(at**3/p.mu),
       wt=Math.sqrt(p.mu/p.r2**3),lead=Math.PI-wt*tH;
 const T=(t*.00012)%2,q=T<1?T:2-T;                       // vai e volta
 x.fillStyle='#060d18';x.fillRect(0,0,W,H);
 const th0=Math.PI/2;
 const p2=a=>[cx+R*Math.cos(a),cy+R*Math.sin(a)*1];      // órbita r2
 x.strokeStyle='rgba(120,215,255,.35)';x.beginPath();x.arc(cx,cy,R*p.r1/p.r2,0,7);x.stroke();
 x.setLineDash([5,5]);x.strokeStyle='rgba(255,176,80,.5)';
 x.beginPath();x.arc(cx,cy,R,0,7);x.stroke();x.setLineDash([]);
 // elipse de transferência
 const bt=at*Math.sqrt(1-e*e),fx=cx+R*Math.cos(th0)*1,cxe=fx-at*(p.r2/((p.r1+p.r2)/2))/p.r2*0;
 const ex=cx+R*Math.cos(th0)-at*R/p.r2;                  // foco em th0 na órbita r1... usar param:
 x.setLineDash([3,4]);x.strokeStyle='rgba(232,143,255,.75)';x.beginPath();
 for(let i=0;i<=200;i++){const E=Math.PI+Math.PI*i/200,rr=at*(1-e*Math.cos(E)),
   a2=th0+Math.PI-Math.atan2(rr*Math.sin(E),-at*Math.cos(E)-(-at*e))+0; // simplificação: param polar direto
  const an=th0+Math.PI-E,rr2=at*(1-e*Math.cos(E));
  const px=cx+rr2*Math.cos(an)*R/p.r2,py=cy-rr2*Math.sin(an)*R/p.r2;
  i?x.lineTo(px,py):x.moveTo(px,py);}
 x.stroke();x.setLineDash([]);
 // corpos
 x.fillStyle=p.cc;x.beginPath();x.arc(cx,cy,7,0,7);x.fill();
 x.fillStyle='#7e93a6';x.font='11px Consolas';
 x.fillText(mode==='lua'?'Terra':'Sol',cx-14,cy+20);
 // alvo: chega ao encontro em tH
 const ta=th0+lead+wt*q*tH,[tx,ty]=p2(th0+lead+wt*q*tH);
 x.fillStyle='#ffb050';x.beginPath();x.arc(tx,ty,5,0,7);x.fill();
 x.fillStyle='#7e93a6';x.fillText(p.nm,tx+8,ty-6);
 // nave na elipse (anomalia excêntrica via Kepler, M=π·q)
 const M=Math.PI*q,E=kepler(M,e),rr=at*(1-e*Math.cos(E)),
       an=th0+Math.PI-E,sx=cx+rr*Math.cos(an)*R/p.r2,sy=cy-rr*Math.sin(an)*R/p.r2;
 x.fillStyle='#e88fff';x.beginPath();x.arc(sx,sy,4.5,0,7);x.fill();
 // ângulo de fase
 if(q<.12){x.strokeStyle='rgba(255,176,80,.5)';x.beginPath();
  x.moveTo(cx,cy);x.lineTo(...p2(th0));x.moveTo(cx,cy);x.lineTo(...p2(th0+lead));x.stroke();}
 const d=q*tH/86400;
 out.textContent=`a_t=${(at/1e9).toFixed(3)}×10⁹ m · t_H=${(tH/86400).toFixed(1)} dias · lead=${(lead*180/Math.PI).toFixed(1)}° · T+${d.toFixed(1)} d`;
 requestAnimationFrame(draw);}
requestAnimationFrame(draw);})();

// ---------- DEMO 3 · túnel da proa ----------
(()=>{const c=document.getElementById('cv-tun');if(!c)return;const x=c.getContext('2d');
const sl=document.getElementById('tn-v'),out=document.getElementById('tn-out');
const W=c.width,H=c.height,cx=W*.5,cy=H*.52,maxR=Math.hypot(W,H)*.55;
const COL=['#ffffff','#ffd9a0','#a8c8ff','#ffe9c8'];
const S=[];for(let i=0;i<380;i++)S.push({a:Math.random()*6.283,z:.06+Math.random()*.94,
 k:COL[Math.random()*4|0],b:.4+Math.random()*.6});
function draw(t){
 const v=+sl.value,comp=1/(1+.18*v);
 x.fillStyle='rgba(4,8,14,.32)';x.fillRect(0,0,W,H);
 x.strokeStyle='rgba(232,143,255,.28)';x.setLineDash([4,7]);
 x.beginPath();x.arc(cx,cy,H*.34,0,7);x.stroke();x.setLineDash([]);
 for(const s of S){
  const sp=(.0022+.00006*v)*(1+s.b);s.z-=sp;if(s.z<.04)s.z=1;
  const r=(1/s.z-1)*60*comp;if(r>maxR){s.z=1;continue;}
  const r2=Math.min(r+8+v*.4,maxR);
  const px=cx+Math.cos(s.a)*r,py=cy+Math.sin(s.a)*r*.72,
        p2x=cx+Math.cos(s.a)*r2,p2y=cy+Math.sin(s.a)*r2*.72;
  x.strokeStyle=s.k;x.globalAlpha=Math.min(.7,s.b*(0.25+r/maxR));
  x.beginPath();x.moveTo(px,py);x.lineTo(p2x,p2y);x.stroke();}
 x.globalAlpha=Math.min(.5,v/200*.55);
 const g=x.createRadialGradient(cx,cy,0,cx,cy,H*.3);
 g.addColorStop(0,'#7fd8ff');g.addColorStop(1,'transparent');
 x.fillStyle=g;x.fillRect(0,0,W,H);x.globalAlpha=1;
 out.textContent=`${v}c — campo comprimido ${(comp*100).toFixed(0)}%`;
 requestAnimationFrame(draw);}
requestAnimationFrame(draw);})();

// ---------- DEMO 4 · a Via Láctea de cima ----------
(()=>{const c=document.getElementById('cv-mw');if(!c)return;const x=c.getContext('2d');
const W=c.width,H=c.height,cx=W*.5,cy=H*.52,R=Math.min(H*.44,W*.34);
let seed=42;const rnd=()=> (seed=(seed*1103515245+12345)%2**31)/2**31;
const D=[],E=[];for(let i=0;i<720;i++){const r=Math.pow(rnd(),2)*.98;
 D.push({r,a:rnd()*6.283,b:.25+rnd()*.6});}
for(let i=0;i<280;i++)E.push({r:.985+rnd()*.03,a:rnd()*6.283,b:.4+rnd()*.6});
function draw(t){
 x.fillStyle='#060d18';x.fillRect(0,0,W,H);
 const rot=t*.00003;
 x.fillStyle='#7e93a6';x.font='11px Consolas';
 for(const s of D){const px=cx+Math.cos(s.a+rot)*s.r*R,py=cy+Math.sin(s.a+rot)*s.r*R*.94;
  x.globalAlpha=s.b;x.fillStyle='#9cc8e8';x.fillRect(px,py,1.4,1.4);}
 for(const s of E){const px=cx+Math.cos(s.a+rot)*s.r*R,py=cy+Math.sin(s.a+rot)*s.r*R*.94;
  x.globalAlpha=s.b;x.fillStyle='#cfe6ff';x.fillRect(px,py,2,2);}
 x.globalAlpha=1;
 x.setLineDash([5,6]);x.strokeStyle='rgba(120,215,255,.4)';
 x.beginPath();x.ellipse(cx,cy,R*.485,R*.455,0,0,7);x.stroke();x.setLineDash([]);
 const sa=rot+2.2,sx=cx+Math.cos(sa)*R*.485,sy=cy+Math.sin(sa)*R*.455;
 x.fillStyle='#ffe27a';x.beginPath();x.arc(sx,sy,3.4,0,7);x.fill();
 x.fillText('Sol — 26.700 al',sx+8,sy-6);
 const g=x.createRadialGradient(cx,cy,0,cx,cy,40);
 g.addColorStop(0,'rgba(232,143,255,.9)');g.addColorStop(1,'transparent');
 x.fillStyle=g;x.beginPath();x.arc(cx,cy,40,0,7);x.fill();
 x.fillStyle='#e88fff';x.fillText('Sgr A* — Centro Galáctico',cx+10,cy-8);
 x.strokeStyle='rgba(255,176,80,.6)';x.beginPath();
 x.moveTo(cx+R*.8,cy-R*.8);x.lineTo(cx+R*.95,cy-R*.95);x.stroke();
 x.fillStyle='#ffb050';x.fillText('→ Andrômeda (2,54 M al)',cx+R*.62,cy-R*.82);
 x.fillStyle='#7e93a6';
 x.fillText('720 partículas de disco · 280 no limite (55.000 al) · órbita do Sol tracejada',W*.5-240,H-16);
 requestAnimationFrame(draw);}
requestAnimationFrame(draw);})();

// ---------- DEMO 5 · comprimento de arco ----------
(()=>{const c=document.getElementById('cv-arc');if(!c)return;const x=c.getContext('2d');
const out=document.getElementById('ar-out');
const BI=document.getElementById('ar-idx'),BA=document.getElementById('ar-arc');
let arc=true;
BI.onclick=()=>{arc=false;BI.classList.add('on');BA.classList.remove('on');};
BA.onclick=()=>{arc=true;BA.classList.add('on');BI.classList.remove('on');};
const N=420,pts=[],W=c.width,H=c.height,cx=W*.5,cy=H*.5;
for(let i=0;i<=N;i++){const t=i/N*6.283;
 pts.push([cx+W*.36*Math.cos(t)*(1+.28*Math.sin(2*t)),cy+H*.3*Math.sin(t)]);}
const L=[0];for(let i=1;i<pts.length;i++)L.push(L[i-1]+Math.hypot(pts[i][0]-pts[i-1][0],pts[i][1]-pts[i-1][1]));
const tot=L[L.length-1];
const atS=s=>{s=((s%tot)+tot)%tot;let lo=0,hi=L.length-1;
 while(hi-lo>1){const m=(lo+hi)>>1;L[m]<s?lo=m:hi=m;}
 const f=(s-L[lo])/(L[hi]-L[lo]||1);
 return [pts[lo][0]+(pts[hi][0]-pts[lo][0])*f,pts[lo][1]+(pts[hi][1]-pts[lo][1])*f];};
const atI=f=>pts[Math.min(N,Math.floor(((f%1)+1)%1*N))];
function draw(t){
 x.fillStyle='#060d18';x.fillRect(0,0,W,H);
 x.strokeStyle='rgba(120,215,255,.3)';x.beginPath();
 pts.forEach((p,i)=>i?x.lineTo(p[0],p[1]):x.moveTo(p[0],p[1]));x.stroke();
 const TT=(t*.00009)%1;
 for(let pu=0;pu<8;pu++)for(let j=0;j<12;j++){
  const ph=(pu/8+TT-j*.004),p=arc?atS(ph*tot):atI(ph);
  const a=Math.max(.15,1-j*.075)*.85;
  x.globalAlpha=a;x.fillStyle=j?'#7fd8ff':'#eaf6ff';
  x.beginPath();x.arc(p[0],p[1],j?1.6:2.6,0,7);x.fill();}
 x.globalAlpha=1;
 out.textContent=arc?'ondas cobrem a linha inteira — fração do comprimento de arco'
                     :'fase por índice: as ondas se amontoam onde a curva é lenta';
 requestAnimationFrame(draw);}
requestAnimationFrame(draw);})();
'''

OUT = f'''<!DOCTYPE html>
<html lang="pt-BR"><head>
<meta charset="utf-8">
<meta name="viewport" content="width=device-width,initial-scale=1">
<title>PROJETO SPACE — O Livro do Simulador</title>
<style>{CSS}</style></head>
<body>
<canvas id="stars"></canvas>
<div id="prog"></div>
<header><span class="t">PROJETO SPACE</span><span class="s">— o livro do simulador · 30 capítulos · física, matemática e engenharia</span></header>
<nav id="toc">{''.join(toc)}</nav>
<main><div class="col">
<div class="hero">
<div class="kick">DOCUMENTAÇÃO COMPLETA DO SIMULADOR</div>
<h1>PROJETO <em>SPACE</em></h1>
<p class="sub">O livro do simulador orbital do Sistema Solar — arquitetura, física,
matemática e cada decisão de engenharia por trás do código. Da subida por curva
gravitacional à bolha de dobra de Alcubierre.</p>
<div class="badges"><span class="b">PARTE I · simulador orbital (JS)</span>
<span class="b a">PARTE II · port C++/D3D11 + motor de dobra</span>
<span class="b">fórmulas reais · demos interativos</span></div>
</div>
{''.join(body)}
<footer>Fim da Parte II. Que suas bolhas sejam estáveis e seus poços, orbitáveis.<br>
Gerado a partir de <code>LIVRO.md</code> por <code>gen_livro.py</code>.</footer>
</div></main>
<script>{JS}</script>
</body></html>'''

open('livro.html', 'w', encoding='utf-8').write(OUT)
print(f'livro.html gerado — {len(secs)} capítulos, {len(OUT)//1024} KB')
