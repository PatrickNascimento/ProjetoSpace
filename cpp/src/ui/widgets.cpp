// ui/widgets.cpp — primitivas de desenho + formatação (txt, btn, panel, fmt*)
#include "ui_internal.h"

void btn(float x, float y, float w, float h, int act, float aux ) {
    g_btns.push_back({ { x, y, x + w, y + h }, act, aux, nullptr });
}
void btnDraw(float x, float y, float w, float h, const wchar_t* s,
                    bool on, bool en, ID2D1Brush* fg) {
    D2D1_ROUNDED_RECT rr = { { x, y, x + w, y + h }, 4, 4 };
    // desabilitado: só um contorno tênue, sem preenchimento (vermelho fica p/ alertas)
    if (en) d2->FillRoundedRectangle(&rr, on ? bBtnOn : bBtn);
    d2->DrawRoundedRectangle(&rr, en ? bBorder : bBtn, 0.8f);
    IDWriteTextFormat* f = fMonoS;
    DWRITE_TEXT_METRICS m;
    IDWriteTextLayout* lay = nullptr;
    dw->CreateTextLayout(s, (UINT32)wcslen(s), f, 1000, 40, &lay);
    if (lay) { lay->GetMetrics(&m); lay->Release(); } else { m.width = 0; }
    txt(fMonoS, s, x + (w - m.width) / 2, y + (h - 12) / 2, w, h, en ? fg : bDim);
}

std::wstring w8(const std::string& s) {
    if (s.empty()) return L"";
    int n = MultiByteToWideChar(CP_UTF8, 0, s.c_str(), (int)s.size(), nullptr, 0);
    std::wstring w(n, 0);
    MultiByteToWideChar(CP_UTF8, 0, s.c_str(), (int)s.size(), &w[0], n);
    return w;
}
void txt(IDWriteTextFormat* f, const std::wstring& s, float x, float y, float w, float h, ID2D1Brush* b) {
    D2D1_RECT_F r = { x, y, x + w, y + h };
    d2->DrawText(s.c_str(), (UINT32)s.size(), f, &r, b);
}
// texto centralizado horizontalmente em cx
void txtC(IDWriteTextFormat* f, const std::wstring& s, float cx, float y, float h, ID2D1Brush* b) {
    IDWriteTextLayout* lay = nullptr;
    dw->CreateTextLayout(s.c_str(), (UINT32)s.size(), f, 1000, h + 8, &lay);
    DWRITE_TEXT_METRICS m = {};
    if (lay) { lay->GetMetrics(&m); lay->Release(); }
    D2D1_RECT_F r = { cx - m.width / 2, y, cx + m.width / 2 + 8, y + h };
    d2->DrawText(s.c_str(), (UINT32)s.size(), f, &r, b);
}
// texto com tamanho arbitrário, alinhado dentro de uma caixa
// ha: 0 esquerda · 1 centro · 2 direita — sempre centrado na vertical
void txtS(const std::wstring& s, float x, float y, float w, float h, float px, bool bold,
                 int ha, ID2D1Brush* b) {
    static std::vector<std::pair<int, IDWriteTextFormat*>> cache;
    const int key = (int)(px * 4 + 0.5f) * 2 + (bold ? 1 : 0);
    IDWriteTextFormat* f = nullptr;
    for (auto& c : cache) if (c.first == key) { f = c.second; break; }
    if (!f) {
        dw->CreateTextFormat(L"Consolas", nullptr, bold ? DWRITE_FONT_WEIGHT_BOLD : DWRITE_FONT_WEIGHT_NORMAL,
            DWRITE_FONT_STYLE_NORMAL, DWRITE_FONT_STRETCH_NORMAL, std::max(4.f, px), L"pt-br", &f);
        if (!f) return;
        f->SetWordWrapping(DWRITE_WORD_WRAPPING_NO_WRAP);
        cache.push_back({ key, f });
    }
    IDWriteTextLayout* lay = nullptr;
    dw->CreateTextLayout(s.c_str(), (UINT32)s.size(), f, std::max(1.f, w), std::max(1.f, h), &lay);
    if (!lay) return;
    lay->SetTextAlignment(ha == 1 ? DWRITE_TEXT_ALIGNMENT_CENTER : ha == 2 ? DWRITE_TEXT_ALIGNMENT_TRAILING
                                                                           : DWRITE_TEXT_ALIGNMENT_LEADING);
    lay->SetParagraphAlignment(DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
    d2->DrawTextLayout({ x, y }, lay, b, D2D1_DRAW_TEXT_OPTIONS_NO_SNAP);
    lay->Release();
}
void line(float x1, float y1, float x2, float y2, ID2D1Brush* b, float w ) {
    d2->DrawLine({ x1, y1 }, { x2, y2 }, b, w);
}
void dot(float x, float y, float r, ID2D1Brush* b) {
    d2->FillEllipse({ {x, y}, r, r }, b);
}
void ring(float x, float y, float r, ID2D1Brush* b, float w ) {
    d2->DrawEllipse({ {x, y}, r, r }, b, w);
}
void panel(float x, float y, float w, float h) {
    D2D1_ROUNDED_RECT rr = { { x, y, x + w, y + h }, 6, 6 };
    d2->FillRoundedRectangle(&rr, bPanel);
    d2->DrawRoundedRectangle(&rr, bBorder, 0.9f);
}
std::string fmtMet(double s) {
    const int d = (int)(s / 86400); s -= d * 86400;
    const int h = (int)(s / 3600); s -= h * 3600;
    const int m = (int)(s / 60); s -= m * 60;
    char b[64];
    if (d) snprintf(b, sizeof b, "T+%dd %02d:%02d:%02d", d, h, m, (int)s);
    else snprintf(b, sizeof b, "T+%02d:%02d:%02d", h, m, (int)s);
    return b;
}
std::string fmtKm(double m) {
    char b[64];
    const double a = std::fabs(m);
    if (a >= 1e9) snprintf(b, sizeof b, "%.2f Gm", m / 1e9);
    else if (a >= 1e6) snprintf(b, sizeof b, "%.1f Mm", m / 1e6);
    else snprintf(b, sizeof b, "%.1f km", m / 1e3);
    return b;
}

const char* phasePt(const std::string& k) {
    static const char* K[] = { "pre","count","ascent","coastApo","circ","orbit","escape","tWait","tBurn",
        "cruise","capture","deorbit","descent","landed","dead" };
    static const char* P[] = { "PRÉ-LANÇAMENTO","CONTAGEM","SUBIDA","ARCO BALÍSTICO","CIRCULARIZAÇÃO","EM ÓRBITA",
        "ESCAPANDO DA SOI","AGUARDANDO JANELA","QUEIMA DE TRANSFERÊNCIA","CRUZEIRO INTERPLANETÁRIO",
        "INSERÇÃO ORBITAL","DESORBITANDO","DESCIDA — ATERRISSAGEM","NA SUPERFÍCIE","MISSÃO PERDIDA" };
    for (int i = 0; i < 15; i++) if (k == K[i]) return P[i];
    return k.c_str();
}

// ---------- init ----------

bool hitRect(const D2D1_RECT_F& a, const D2D1_RECT_F& b) {
    return a.left < b.right && a.right > b.left && a.top < b.bottom && a.bottom > b.top;
}

std::string fmtT(double s) {
    const int d = (int)(s / 86400); s -= d * 86400;
    const int h = (int)(s / 3600); s -= h * 3600;
    const int m = (int)(s / 60); s -= m * 60;
    char b[64];
    if (d) snprintf(b, sizeof b, "%dd %d:%02d:%02d", d, h, m, (int)s);
    else snprintf(b, sizeof b, "%d:%02d:%02d", h, m, (int)s);
    return b;
}
// época do lançamento da missão: 2037-03-14T00:00Z (Unix 2119401600).
// fmtDate converte segundos-sim em data civil (algoritmo civil_from_days).
const double EPOCH_S = 2119401600.0;
std::string fmtDate(double tSim) {
    long long s = (long long)std::llround(EPOCH_S + tSim);
    long long z = s / 86400 + 719468;
    long long rem = s % 86400; if (rem < 0) { rem += 86400; z--; }
    const long long era = (z >= 0 ? z : z - 146096) / 146097;
    const unsigned doe = (unsigned)(z - era * 146097);
    const unsigned yoe = (doe - doe / 1460 + doe / 36524 - doe / 146096) / 365;
    int y = (int)yoe + (int)era * 400;
    const unsigned doy = doe - (365 * yoe + yoe / 4 - yoe / 100);
    const unsigned mp = (5 * doy + 2) / 153;
    const unsigned d = doy - (153 * mp + 2) / 5 + 1;
    const unsigned m = mp + (mp < 10 ? 3 : -9);
    if (m <= 2) y++;
    char b[64];
    snprintf(b, sizeof b, "%02u/%02u/%d %02lld:%02lld", d, m, y, rem / 3600, (rem % 3600) / 60);
    return b;
}
std::string fmtVel(double ms) {
    char b[96];
    const double a = std::fabs(ms);
    const std::string k = grpInt(std::round(ms / 1e3));
    if (a >= 1e9) snprintf(b, sizeof b, "%s km/s (%sc)", k.c_str(), fmtC(ms / C_LIGHT).c_str());
    else if (a >= 1000) snprintf(b, sizeof b, "%s km/s", k.c_str());
    else snprintf(b, sizeof b, "%.0f m/s", ms);
    return b;
}
// velocidade efetiva de aproximação ao alvo (m/s) — "a velocidade real que a
// nave teria se não estivesse em dobra": quanto a distância nave↔alvo encolhe
// por segundo = vel. relativa projetada no rumo do alvo + deslocamento da bolha
double warpAppSpeed() {
    Vec3 to, tv(0, 0, 0);
    if (st.selIsWarp && warpDest().bodyId < 0) to = warpDestPos() - st.pos;
    else { to = BP[st.targetId] - st.pos; tv = BV[st.targetId]; }
    const double d = to.len();
    if (d < 1) return 0;
    const Vec3 u = to.normed();
    return st.vel.dot(u) - tv.dot(u) + st.warpV * C_LIGHT * st.warpDir.dot(u);
}
// múltiplo de c inteiro/legível: 9,75c · 321,4c · 50.000c — nunca notação
std::string fmtC(double v) {
    char b[48];
    if (v < 100) snprintf(b, sizeof b, "%.2f", v);
    else if (v < 1000) snprintf(b, sizeof b, "%.1f", v);
    else snprintf(b, sizeof b, "%s", grpInt(std::round(v)).c_str());
    return b;
}
std::string fmtAppV(double ms) {
    char b[96];
    if (std::fabs(ms) >= 1e7) snprintf(b, sizeof b, "%s km/s  (%sc)", grpInt(std::round(ms / 1e3)).c_str(), fmtC(ms / C_LIGHT).c_str());
    else snprintf(b, sizeof b, "%s", fmtVel(ms).c_str());
    return b;
}

std::string fmtDistW(double m) {
    const double a = std::fabs(m);
    char b[64];
    if (a >= LY_M * 0.01) snprintf(b, sizeof b, "%.2f al", m / LY_M);
    else if (a >= 1.5e11) snprintf(b, sizeof b, "%.2f UA", m / AU);
    else if (a >= 1e6)    snprintf(b, sizeof b, "%s km", grpInt(std::round(m / 1e3)).c_str());
    else                  snprintf(b, sizeof b, "%s m", grpInt(std::round(m)).c_str());
    return b;
}
std::string fmtMassW(double kg) {
    const double a = std::fabs(kg);
    char b[64];
    if (a >= 1.98847e30 * 0.1)   snprintf(b, sizeof b, "%.3g M☉", kg / 1.98847e30);
    else if (a >= 1.89813e27 * 0.1) snprintf(b, sizeof b, "%.3g M♃", kg / 1.89813e27);
    else if (a >= 5.9722e24 * 0.1)  snprintf(b, sizeof b, "%.3g M⊕", kg / 5.9722e24);
    else                          snprintf(b, sizeof b, "%.3g kg", kg);
    return b;
}
std::string fmtTimeW(double s) {
    if (!std::isfinite(s)) return "∞";
    const double a = std::fabs(s);
    char b[64];
    if (a < 60) snprintf(b, sizeof b, "%.1f s", s);
    else if (a < 3600) snprintf(b, sizeof b, "%d min %d s", (int)(s / 60), (int)fmod(s, 60));
    else if (a < 86400) snprintf(b, sizeof b, "%d h %d min", (int)(s / 3600), (int)fmod(s, 3600) / 60);
    else if (a < 31557600.0 * 100) snprintf(b, sizeof b, "%d d %d h", (int)(s / 86400), (int)fmod(s, 86400) / 3600);
    else snprintf(b, sizeof b, "%.3g anos", s / 31557600.0);
    return b;
}

// a bolha pode ser engatada agora? — critério único do botão e do painel:
// rota de dobra válida + fase que permite voo

float txtW(IDWriteTextFormat* f, const std::wstring& s) {
    IDWriteTextLayout* lay = nullptr;
    dw->CreateTextLayout(s.c_str(), (UINT32)s.size(), f, 2000, 40, &lay);
    DWRITE_TEXT_METRICS m = {};
    if (lay) { lay->GetMetrics(&m); lay->Release(); }
    return m.widthIncludingTrailingWhitespace;
}
// inteiro com separador de milhar pt-BR (toLocaleString do JS)
std::string grpInt(double v) {
    char b[32]; snprintf(b, sizeof b, "%.0f", std::fabs(v));
    std::string s = b, o;
    for (size_t i = 0; i < s.size(); i++) {
        if (i && (s.size() - i) % 3 == 0) o += '.';
        o += s[i];
    }
    return v < 0 ? "-" + o : o;
}
// fmtKm do JS: UA acima de 2e7 km, milhar agrupado, 1 casa abaixo de 1000 km —
// acima de ~0,1 al vira al (evita "125 milhões de UA" quebrando o painel)
std::string fmtKmJ(double m) {
    const double k = std::fabs(m) / 1000;
    char b[64];
    if (m > LY_M * 0.1) { snprintf(b, sizeof b, "%.2f al", m / LY_M); return b; }
    if (k > 2e7) { snprintf(b, sizeof b, "%.2f UA", k * 1e3 / AU); return b; }
    if (k >= 1000) return grpInt(std::round(k)) + " km";
    snprintf(b, sizeof b, "%.1f km", k);
    return b;
}
// validação automática: aciona um botão pelo MESMO caminho do clique do mouse
// (hit-test no centro do retângulo desenhado). false = botão não está na tela
