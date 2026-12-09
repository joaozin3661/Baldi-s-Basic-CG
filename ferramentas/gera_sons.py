"""Gera os efeitos sonoros do jogo em assets/sons/ (WAV PCM 16 bits, mono, 22050 Hz).

Tudo é sintetizado aqui (síntese aditiva, ruído filtrado e envelopes), sem usar sons de outros
jogos: os arquivos são originais do trabalho. Só usa a biblioteca padrão do Python.

    python ferramentas/gera_sons.py

Para trocar um som por outro, basta substituir o .wav (PCM 8 ou 16 bits) com o mesmo nome.
"""
import math
import os
import random
import struct
import wave

TAXA = 22050
random.seed(42)   # mesmos sons a cada execução

PASTA = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "assets", "sons")


# ---------------------------------------------------------------- utilidades

def silencio(seg):
    return [0.0] * int(seg * TAXA)


def mistura(*faixas):
    n = max(len(f) for f in faixas)
    out = [0.0] * n
    for f in faixas:
        for i, v in enumerate(f):
            out[i] += v
    return out


def concatena(*faixas):
    out = []
    for f in faixas:
        out += f
    return out


def atrasa(faixa, seg):
    return silencio(seg) + faixa


def ganho(faixa, g):
    return [v * g for v in faixa]


def envelope(n, ataque, queda, forma=1.0):
    """Sobe linear em `ataque` s, depois cai exponencialmente com constante `queda` s."""
    na = max(1, int(ataque * TAXA))
    out = []
    for i in range(n):
        if i < na:
            out.append(i / na)
        else:
            out.append(math.exp(-((i - na) / TAXA) / queda) ** forma)
    return out


def ruido(seg):
    return [random.uniform(-1.0, 1.0) for _ in range(int(seg * TAXA))]


def passa_baixa(faixa, corte):
    a = math.exp(-2.0 * math.pi * corte / TAXA)
    out, y = [], 0.0
    for v in faixa:
        y = (1 - a) * v + a * y
        out.append(y)
    return out


def passa_faixa(faixa, centro, q):
    """Filtro biquad passa-faixa (ganho 1 no centro)."""
    w = 2 * math.pi * centro / TAXA
    alfa = math.sin(w) / (2 * q)
    b0, b2 = alfa, -alfa
    a0, a1, a2 = 1 + alfa, -2 * math.cos(w), 1 - alfa
    x1 = x2 = y1 = y2 = 0.0
    out = []
    for x in faixa:
        y = (b0 * x + b2 * x2 - a1 * y1 - a2 * y2) / a0
        x2, x1, y2, y1 = x1, x, y1, y
        out.append(y)
    return out


def tom(freq, seg, harmonicos=(1.0,), env=None, vibrato=0.0, freq_fim=None):
    """Onda com harmônicos; a frequência pode deslizar até freq_fim."""
    n = int(seg * TAXA)
    out, fase = [], 0.0
    for i in range(n):
        t = i / n
        f = freq if freq_fim is None else freq * (freq_fim / freq) ** t
        f *= 1 + vibrato * math.sin(2 * math.pi * 5.5 * i / TAXA)
        fase += 2 * math.pi * f / TAXA
        v = sum(a * math.sin((k + 1) * fase) for k, a in enumerate(harmonicos))
        out.append(v)
    if env:
        out = [v * e for v, e in zip(out, env)]
    return out


def sino(freq, seg, queda):
    """Sino: parciais não harmônicas que somem em tempos diferentes."""
    n = int(seg * TAXA)
    parciais = [(1.0, 1.0), (2.0, 0.5), (2.76, 0.35), (5.4, 0.2), (8.9, 0.1)]
    out = []
    for i in range(n):
        t = i / TAXA
        v = 0.0
        for razao, amp in parciais:
            v += amp * math.sin(2 * math.pi * freq * razao * t) * math.exp(-t / (queda / razao ** 0.5))
        out.append(v)
    return out


def ressonancia(freq, formantes):
    """Ganho do trato vocal numa frequência: soma de picos (centro, largura, ganho)."""
    return sum(g / (1 + ((freq - c) / larg) ** 2) for c, larg, g in formantes)


def interpola(a, b, t):
    return [(x[0] + (y[0] - x[0]) * t, x[1] + (y[1] - x[1]) * t, x[2] + (y[2] - x[2]) * t)
            for x, y in zip(a, b)]


def vogal_deslizante(seg, contorno_f0, vogais, aspereza=0.0):
    """Voz sintética: harmônicos de f0 moldados por formantes que passam pelas `vogais`."""
    n = int(seg * TAXA)
    out, fase = [], 0.0
    nv = len(vogais) - 1
    for i in range(n):
        t = i / n
        # f0 segue os pontos do contorno, interpolados
        pos = t * (len(contorno_f0) - 1)
        k = min(int(pos), len(contorno_f0) - 2)
        f0 = contorno_f0[k] + (contorno_f0[k + 1] - contorno_f0[k]) * (pos - k)
        f0 *= 1 + 0.015 * math.sin(2 * math.pi * 7 * i / TAXA)
        fase += 2 * math.pi * f0 / TAXA
        pv = t * nv
        kv = min(int(pv), nv - 1)
        form = interpola(vogais[kv], vogais[kv + 1], pv - kv)
        v = 0.0
        h = 1
        while h * f0 < 5000:
            v += ressonancia(h * f0, form) / h ** 0.7 * math.sin(h * fase)
            h += 1
        out.append(v)
    if aspereza:
        out = mistura(out, ganho(passa_faixa(ruido(seg), 2500, 1.5), aspereza))
    return out


def normaliza(faixa, pico=0.9):
    m = max(abs(v) for v in faixa) or 1.0
    return [v * pico / m for v in faixa]


def fade(faixa, seg=0.01):
    n = min(len(faixa) // 2, int(seg * TAXA))
    for i in range(n):
        faixa[i] *= i / n
        faixa[-1 - i] *= i / n
    return faixa


def salva(nome, faixa, pico=0.9):
    faixa = fade(normaliza(faixa, pico))
    os.makedirs(PASTA, exist_ok=True)
    caminho = os.path.join(PASTA, nome)
    with wave.open(caminho, "wb") as w:
        w.setnchannels(1)
        w.setsampwidth(2)
        w.setframerate(TAXA)
        w.writeframes(b"".join(struct.pack("<h", int(max(-1, min(1, v)) * 32767)) for v in faixa))
    print("%-24s %.2f s" % (nome, len(faixa) / TAXA))


# ---------------------------------------------------------------- vogais (formantes de um gato)
# (centro Hz, largura Hz, ganho). O "miau" vai de um "i" fechado a um "a" aberto e termina em "u".
I = [(450, 120, 1.0), (2300, 300, 0.6), (3200, 400, 0.3)]
E = [(650, 150, 1.0), (1900, 300, 0.5), (3000, 400, 0.3)]
A = [(950, 200, 1.0), (1500, 300, 0.7), (3000, 400, 0.3)]
U = [(500, 120, 1.0), (900, 200, 0.4), (2800, 400, 0.15)]


# ---------------------------------------------------------------- sons

def miau():
    seg = 0.62
    voz = vogal_deslizante(seg, [560, 720, 820, 760, 600, 480], [I, E, A, A, U], aspereza=0.03)
    return [v * e for v, e in zip(voz, envelope(len(voz), 0.06, 0.35, 0.6))]


def miau_longe():
    seg = 0.42
    voz = vogal_deslizante(seg, [700, 900, 980, 760], [E, A, U], aspereza=0.02)
    voz = passa_baixa(voz, 2200)   # de longe, os agudos se perdem
    return [v * e for v, e in zip(voz, envelope(len(voz), 0.05, 0.22))]


def ronrono():
    seg = 1.6
    n = int(seg * TAXA)
    base = passa_baixa(ruido(seg), 300)
    grave = tom(55, seg, (1.0, 0.5, 0.25))
    out = []
    for i in range(n):
        t = i / TAXA
        pulso = max(0.0, math.sin(2 * math.pi * 26 * t)) ** 3          # 26 batidas por segundo
        respira = 0.55 + 0.45 * math.sin(2 * math.pi * 1.25 * t - 1.2)  # inspira e expira
        out.append((base[i] * 3 + grave[i] * 0.3) * pulso * respira)
    return out


def passo(grave=False):
    seg = 0.16 if grave else 0.09
    bate = passa_baixa(ruido(seg), 500 if grave else 1200)
    env = envelope(len(bate), 0.004, 0.03 if grave else 0.02)
    out = [v * e for v, e in zip(bate, env)]
    if grave:
        corpo = tom(70, seg, (1.0, 0.3), envelope(int(seg * TAXA), 0.003, 0.05), freq_fim=45)
        out = mistura(ganho(out, 1.5), corpo)
    return out


def alerta():
    # Duas notas que sobem (um "ei!") com timbre de metal e um baque.
    h = (1.0, 0.6, 0.45, 0.3, 0.2, 0.1)
    n1 = tom(392, 0.14, h, envelope(int(0.14 * TAXA), 0.01, 0.2))
    n2 = tom(587, 0.42, h, envelope(int(0.42 * TAXA), 0.01, 0.18), vibrato=0.01)
    baque = [v * e for v, e in zip(passa_baixa(ruido(0.25), 300), envelope(int(0.25 * TAXA), 0.002, 0.06))]
    return mistura(concatena(n1, n2), ganho(baque, 2.0))


def agarra():
    seg = 0.7
    env = envelope(int(seg * TAXA), 0.005, 0.25)
    acorde = mistura(*[tom(f, seg, (1.0, 0.5, 0.3), env) for f in (98, 104, 147)])
    vento = passa_faixa(ruido(seg), 900, 0.8)
    vento = [v * e for v, e in zip(vento, envelope(len(vento), 0.02, 0.12))]
    return mistura(acorde, ganho(vento, 2.5))


def debate():
    seg = 0.13
    pano = passa_faixa(ruido(seg), 1800, 1.2)
    return [v * e for v, e in zip(pano, envelope(len(pano), 0.01, 0.04))]


def solta():
    seg = 0.45
    n = int(seg * TAXA)
    base = ruido(seg)
    out = []
    # Passa-faixa que sobe de 400 a 3000 Hz: um "fuuup".
    blocos = 15
    tam = n // blocos
    for b in range(blocos):
        centro = 400 * (3000 / 400) ** (b / blocos)
        out += passa_faixa(base[b * tam:(b + 1) * tam], centro, 1.0)
    env = [math.sin(math.pi * i / len(out)) for i in range(len(out))]
    return [v * e for v, e in zip(out, env)]


def coracao():
    def batida(f):
        return tom(f, 0.14, (1.0, 0.4), envelope(int(0.14 * TAXA), 0.004, 0.035), freq_fim=f * 0.7)
    return mistura(batida(60), atrasa(ganho(batida(52), 0.7), 0.16))


def folha():
    papel = passa_faixa(ruido(0.18), 4000, 0.9)
    papel = [v * e for v, e in zip(papel, envelope(len(papel), 0.02, 0.05))]
    ding = sino(1320, 0.6, 0.25)
    return mistura(ganho(papel, 1.2), atrasa(ganho(ding, 0.5), 0.06))


def frequencia_ok():
    notas = [523, 659, 784, 1047]
    return mistura(*[atrasa(ganho(sino(f, 1.0, 0.35), 0.5), 0.11 * i) for i, f in enumerate(notas)])


def porta():
    seg = 0.6
    n = int(seg * TAXA)
    out, fase = [], 0.0
    for i in range(n):
        t = i / n
        f = 180 + 60 * math.sin(2 * math.pi * 3 * t) + 40 * random.uniform(-1, 1)
        fase += 2 * math.pi * f / TAXA
        out.append((fase % (2 * math.pi)) / math.pi - 1.0)   # dente de serra: rangido
    out = passa_faixa(out, 900, 3.0)
    out = [v * math.sin(math.pi * i / n) for i, v in enumerate(out)]
    baque = passo(grave=True)
    return mistura(out, atrasa(ganho(baque, 0.8), seg - 0.08))


def porta_trancada():
    out = []
    for k in range(3):
        clique = passa_faixa(ruido(0.05), 2500 + 300 * k, 4.0)
        clique = [v * e for v, e in zip(clique, envelope(len(clique), 0.001, 0.012))]
        out = mistura(out, atrasa(clique, 0.09 * k)) if out else clique
    return mistura(out, atrasa(ganho(passo(grave=True), 0.5), 0.02))


def sinal():
    # Campainha elétrica: um sino martelado ~20 vezes por segundo.
    seg = 1.8
    n = int(seg * TAXA)
    out = [0.0] * n
    golpe = sino(1046, 0.25, 0.08)
    passo_amostras = int(TAXA / 20)
    for inicio in range(0, n - passo_amostras, passo_amostras):
        for j, v in enumerate(golpe):
            if inicio + j < n:
                out[inicio + j] += v * 0.5
    soltura = int(0.15 * TAXA)
    for i in range(n - soltura, n):
        out[i] *= (n - i) / soltura
    return out


def tique():
    c = passa_faixa(ruido(0.03), 3500, 3.0)
    return [v * e for v, e in zip(c, envelope(len(c), 0.001, 0.006))]


def vitoria():
    h = (1.0, 0.5, 0.35, 0.2, 0.1)
    melodia = [(523, 0.13), (659, 0.13), (784, 0.13), (1047, 0.55)]
    out, t = [], 0.0
    for f, d in melodia:
        nota = tom(f, d + 0.25, h, envelope(int((d + 0.25) * TAXA), 0.01, 0.25))
        out = mistura(out, atrasa(nota, t)) if out else nota
        t += d
    return out


def derrota():
    h = (1.0, 0.6, 0.4, 0.2)
    out, t = [], 0.0
    for f, d in [(392, 0.32), (370, 0.32), (349, 0.32)]:
        nota = tom(f, d, h, envelope(int(d * TAXA), 0.02, 0.4))
        out = mistura(out, atrasa(nota, t)) if out else nota
        t += d
    ultima = tom(330, 0.9, h, envelope(int(0.9 * TAXA), 0.02, 0.6), vibrato=0.02, freq_fim=300)
    return mistura(out, atrasa(ultima, t))


if __name__ == "__main__":
    salva("miau.wav", miau())
    salva("miau_longe.wav", miau_longe())
    salva("ronrono.wav", ronrono(), pico=0.6)
    salva("passo.wav", passo())
    salva("passo_perseguidor.wav", passo(grave=True))
    salva("alerta.wav", alerta())
    salva("agarra.wav", agarra())
    salva("debate.wav", debate(), pico=0.5)
    salva("solta.wav", solta(), pico=0.7)
    salva("coracao.wav", coracao())
    salva("folha.wav", folha(), pico=0.7)
    salva("frequencia_ok.wav", frequencia_ok(), pico=0.8)
    salva("porta.wav", porta(), pico=0.7)
    salva("porta_trancada.wav", porta_trancada(), pico=0.7)
    salva("sinal.wav", sinal(), pico=0.6)
    salva("tique.wav", tique(), pico=0.5)
    salva("vitoria.wav", vitoria(), pico=0.8)
    salva("derrota.wav", derrota(), pico=0.8)
