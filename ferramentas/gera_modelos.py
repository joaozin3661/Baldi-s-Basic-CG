# Gera os modelos 3D dos NPCs em Wavefront .obj + .mtl (assets/modelos/).
#
# Cada personagem é um arquivo .obj com vários objetos ("o nome"), um por parte do corpo.
# Cada parte é modelada em volta do seu ponto de giro (ombro, quadril, base do rabo...),
# para o jogo montar o boneco com glTranslatef/glRotatef (modelagem hierárquica, aula 22)
# e animar as partes conforme o estado da máquina de estados.
#
# As malhas saem com normais por vértice (média das normais das faces vizinhas), para o
# sombreamento de Gouraud (GL_SMOOTH) ficar suave, e com as faces no sentido anti-horário
# visto de fora, que é o que o back-face culling (GL_CULL_FACE) espera.
#
# Os arquivos abrem no Blender (File > Import > Wavefront .obj) para ajustes.
#
# Uso, na pasta do projeto:  python ferramentas/gera_modelos.py

import math
import os

# ---------------------------------------------------------------- malhas

class Malha:
    """Uma peça com um único material: lista de vértices e de faces (índices)."""

    def __init__(self, material):
        self.material = material
        self.v = []   # (x, y, z)
        self.f = []   # tuplas de índices, sentido anti-horário visto de fora

    def translada(self, dx, dy, dz):
        self.v = [(x + dx, y + dy, z + dz) for (x, y, z) in self.v]
        return self

    def volume_com_sinal(self):
        vol = 0.0
        for face in self.f:
            a = self.v[face[0]]
            for i in range(1, len(face) - 1):
                b, c = self.v[face[i]], self.v[face[i + 1]]
                vol += (a[0] * (b[1] * c[2] - b[2] * c[1])
                        - a[1] * (b[0] * c[2] - b[2] * c[0])
                        + a[2] * (b[0] * c[1] - b[1] * c[0]))
        return vol / 6.0

    def orienta_para_fora(self):
        # Malha fechada com volume negativo está com as faces viradas para dentro.
        if self.volume_com_sinal() < 0.0:
            self.f = [tuple(reversed(face)) for face in self.f]
        return self


def sub(a, b): return (a[0] - b[0], a[1] - b[1], a[2] - b[2])
def cruz(a, b): return (a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0])
def norma(a): return math.sqrt(a[0] * a[0] + a[1] * a[1] + a[2] * a[2])

def normaliza(a):
    n = norma(a)
    return (a[0] / n, a[1] / n, a[2] / n) if n > 1e-12 else (0.0, 1.0, 0.0)


def potencia(base, expoente):
    """Potência que preserva o sinal (para as superelipsoides)."""
    return math.copysign(abs(base) ** expoente, base)


def superelipsoide(material, centro, raios, e1=1.0, e2=1.0, nu=20, nv=14):
    """Esfera generalizada: e1 = e2 = 1 é um elipsoide; valores menores deixam a forma
    mais "quadrada" (caixa de cantos arredondados)."""
    m = Malha(material)
    rx, ry, rz = raios
    for i in range(nv + 1):
        phi = -math.pi / 2 + math.pi * i / nv
        for j in range(nu):
            th = 2 * math.pi * j / nu
            cp, sp = math.cos(phi), math.sin(phi)
            x = rx * potencia(cp, e1) * potencia(math.cos(th), e2)
            y = ry * potencia(sp, e1)
            z = rz * potencia(cp, e1) * potencia(math.sin(th), e2)
            m.v.append((x, y, z))
    for i in range(nv):
        for j in range(nu):
            a = i * nu + j
            b = i * nu + (j + 1) % nu
            c = (i + 1) * nu + (j + 1) % nu
            d = (i + 1) * nu + j
            m.f.append((a, b, c, d))
    return m.translada(*centro).orienta_para_fora()


def esfera(material, centro, raio, nu=18, nv=12):
    return superelipsoide(material, centro, (raio, raio, raio), 1.0, 1.0, nu, nv)


def tubo(material, pontos, raios, nu=14, tampas=True):
    """Tubo que segue uma linha de pontos, com um raio em cada ponto (membros, rabo, cones)."""
    m = Malha(material)
    n = len(pontos)
    for i in range(n):
        if i == 0:
            t = sub(pontos[1], pontos[0])
        elif i == n - 1:
            t = sub(pontos[-1], pontos[-2])
        else:
            t = sub(pontos[i + 1], pontos[i - 1])
        t = normaliza(t)
        ref = (1.0, 0.0, 0.0) if abs(t[0]) < 0.9 else (0.0, 0.0, 1.0)
        u = normaliza(cruz(t, ref))
        w = cruz(t, u)
        for j in range(nu):
            a = 2 * math.pi * j / nu
            ca, sa = math.cos(a), math.sin(a)
            p = pontos[i]
            r = raios[i]
            m.v.append((p[0] + r * (ca * u[0] + sa * w[0]),
                        p[1] + r * (ca * u[1] + sa * w[1]),
                        p[2] + r * (ca * u[2] + sa * w[2])))
    for i in range(n - 1):
        for j in range(nu):
            a = i * nu + j
            b = i * nu + (j + 1) % nu
            c = (i + 1) * nu + (j + 1) % nu
            d = (i + 1) * nu + j
            m.f.append((a, b, c, d))
    if tampas:
        for k, anel in ((0, 0), (1, n - 1)):
            m.v.append(pontos[anel])
            centro = len(m.v) - 1
            base = anel * nu
            for j in range(nu):
                a, b = base + j, base + (j + 1) % nu
                m.f.append((centro, b, a) if k == 0 else (centro, a, b))
    return m.orienta_para_fora()


def cone(material, base, ponta, raio, nu=12):
    return tubo(material, [base, ponta], [raio, 0.002], nu)


def toro(material, centro, raio_maior, raio_menor, nu=24, nv=10):
    """Toro em volta do eixo z (como o glutSolidTorus)."""
    m = Malha(material)
    for i in range(nu):
        a = 2 * math.pi * i / nu
        for j in range(nv):
            b = 2 * math.pi * j / nv
            r = raio_maior + raio_menor * math.cos(b)
            m.v.append((r * math.cos(a), r * math.sin(a), raio_menor * math.sin(b)))
    for i in range(nu):
        for j in range(nv):
            a = i * nv + j
            b = ((i + 1) % nu) * nv + j
            c = ((i + 1) % nu) * nv + (j + 1) % nv
            d = i * nv + (j + 1) % nv
            m.f.append((a, b, c, d))
    return m.translada(*centro).orienta_para_fora()


# ---------------------------------------------------------------- exportação

def normais_suaves(malha):
    """Normal por vértice: soma das normais das faces que o tocam. Vértices na mesma posição
    (polos e costuras) somam juntos, para não aparecer emenda."""
    def chave(p): return (round(p[0], 5), round(p[1], 5), round(p[2], 5))
    soma = {}
    for face in malha.f:
        a = malha.v[face[0]]
        for i in range(1, len(face) - 1):
            b, c = malha.v[face[i]], malha.v[face[i + 1]]
            nf = cruz(sub(b, a), sub(c, a))   # tamanho proporcional à área: pesa mais quem é maior
            for idx in (face[0], face[i], face[i + 1]):
                k = chave(malha.v[idx])
                s = soma.get(k, (0.0, 0.0, 0.0))
                soma[k] = (s[0] + nf[0], s[1] + nf[1], s[2] + nf[2])
    return [normaliza(soma.get(chave(p), (0.0, 1.0, 0.0))) for p in malha.v]


def salva(nome_base, objetos, materiais, pasta):
    """objetos: lista de (nome, [malhas]); materiais: {nome: (r, g, b)}."""
    os.makedirs(pasta, exist_ok=True)
    with open(os.path.join(pasta, nome_base + ".mtl"), "w", encoding="ascii", newline="\n") as mtl:
        mtl.write("# Materiais de %s.obj (gerado por ferramentas/gera_modelos.py)\n" % nome_base)
        for nome, (r, g, b) in materiais.items():
            mtl.write("\nnewmtl %s\nKa %.3f %.3f %.3f\nKd %.3f %.3f %.3f\nKs 0.100 0.100 0.100\nNs 16\nd 1\nillum 2\n"
                      % (nome, r, g, b, r, g, b))

    total_v = total_f = 0
    with open(os.path.join(pasta, nome_base + ".obj"), "w", encoding="ascii", newline="\n") as obj:
        obj.write("# %s - Labirinto da Faculdade (gerado por ferramentas/gera_modelos.py)\n" % nome_base)
        obj.write("# Cada objeto e uma parte do corpo, modelada em volta do seu ponto de giro.\n")
        obj.write("mtllib %s.mtl\n" % nome_base)
        base = 1   # índices do .obj começam em 1 e valem para o arquivo inteiro
        for nome, malhas in objetos:
            obj.write("\no %s\n" % nome)
            for m in malhas:
                normais = normais_suaves(m)
                for (x, y, z) in m.v:
                    obj.write("v %.5f %.5f %.5f\n" % (x, y, z))
                for (x, y, z) in normais:
                    obj.write("vn %.4f %.4f %.4f\n" % (x, y, z))
                obj.write("usemtl %s\n" % m.material)
                for face in m.f:
                    obj.write("f " + " ".join("%d//%d" % (base + i, base + i) for i in face) + "\n")
                base += len(m.v)
                total_v += len(m.v)
                total_f += len(m.f)
    print("%s.obj: %d objetos, %d vertices, %d faces" % (nome_base, len(objetos), total_v, total_f))


# ---------------------------------------------------------------- perseguidor (alunos)
# Os perseguidores são alunos: camiseta, calça jeans, tênis e mochila. O corpo é o mesmo para
# todos; a cabeça tem quatro versões ("cabeca_0" a "cabeca_3"), uma para cada perseguidor.
# Medidas iguais às do boneco de primitivas que ele substitui (perseguidor.cpp):
# quadril em y = 0,70, ombros em y = 1,35 e x = +-0,33, centro da cabeça em y = 1,65.
# A frente é -z. Os materiais "camisa" e "pele" são trocados no jogo (cor de cada aluno e do estado).

def rosto(cabelo, sobrancelha_y=0.092, boca="boca"):
    """Partes comuns a todas as cabeças: crânio, orelhas, olhos, sobrancelhas, nariz e boca."""
    return [
        superelipsoide("pele", (0.0, 0.0, 0.0), (0.20, 0.24, 0.21), 0.85, 0.9, 22, 16),
        esfera("pele", (-0.205, 0.0, 0.01), 0.045, 10, 8),     # orelhas
        esfera("pele", (0.205, 0.0, 0.01), 0.045, 10, 8),
        esfera("branco", (-0.075, 0.03, -0.178), 0.04, 12, 8),
        esfera("branco", (0.075, 0.03, -0.178), 0.04, 12, 8),
        esfera("olho", (-0.075, 0.03, -0.207), 0.02, 10, 6),
        esfera("olho", (0.075, 0.03, -0.207), 0.02, 10, 6),
        tubo(cabelo, [(-0.12, sobrancelha_y, -0.188), (-0.035, sobrancelha_y + 0.004, -0.205)], [0.011, 0.010], 8),
        tubo(cabelo, [(0.12, sobrancelha_y, -0.188), (0.035, sobrancelha_y + 0.004, -0.205)], [0.011, 0.010], 8),
        superelipsoide("pele", (0.0, -0.035, -0.212), (0.026, 0.042, 0.034), 0.9, 0.9, 10, 8),   # nariz
        # Boca em leve sorriso: tubo fino curvado para cima nas pontas.
        tubo(boca, [(-0.05, -0.11, -0.188), (0.0, -0.122, -0.198), (0.05, -0.11, -0.188)], [0.009, 0.011, 0.009], 8),
    ]


def cabelo_curto(material):
    return superelipsoide(material, (0.0, 0.065, 0.035), (0.212, 0.20, 0.218), 0.85, 0.9, 22, 16)


def cabeca_bone():
    """Aluno 0: cabelo curto e boné."""
    return rosto("cabelo0") + [
        cabelo_curto("cabelo0"),
        superelipsoide("bone", (0.0, 0.14, 0.01), (0.218, 0.13, 0.226), 0.9, 0.9, 22, 12),
        superelipsoide("bone", (0.0, 0.085, -0.27), (0.125, 0.012, 0.095), 0.6, 0.7, 16, 6),   # aba
        esfera("bone", (0.0, 0.27, 0.01), 0.018, 8, 6),                                         # botão
    ]


def cabeca_rabo_de_cavalo():
    """Aluna 1: cabelo comprido preso em rabo de cavalo, com franja."""
    return rosto("cabelo1", boca="batom") + [
        superelipsoide("cabelo1", (0.0, 0.045, 0.04), (0.218, 0.21, 0.225), 0.85, 0.9, 22, 16),
        superelipsoide("cabelo1", (0.0, -0.08, 0.10), (0.19, 0.16, 0.13), 0.9, 0.9, 18, 12),    # nuca
        superelipsoide("cabelo1", (0.0, 0.16, -0.14), (0.17, 0.06, 0.08), 0.9, 0.9, 16, 10),    # franja
        tubo("cabelo1", [(0.0, 0.10, 0.20), (0.0, 0.04, 0.29), (0.0, -0.10, 0.31), (0.0, -0.24, 0.27)],
             [0.055, 0.06, 0.045, 0.015], 12),
        toro("elastico", (0.0, 0.0, 0.0), 0.05, 0.012, 16, 6).translada(0.0, 0.085, 0.225),
    ]


def cabeca_black_power():
    """Aluno 2: cabelo black power (uma esfera grande coberta de cachos)."""
    partes = rosto("cabelo2") + [
        superelipsoide("cabelo2", (0.0, 0.10, 0.07), (0.25, 0.23, 0.25), 1.0, 1.0, 22, 16),
    ]
    # Cachos: bolinhas espalhadas pela superfície (espiral de Fibonacci), fora da região do rosto.
    n = 60
    for i in range(n):
        y = 1.0 - 2.0 * (i + 0.5) / n
        r = math.sqrt(1.0 - y * y)
        a = i * math.pi * (3.0 - math.sqrt(5.0))
        px, py, pz = 0.25 * r * math.cos(a), 0.10 + 0.23 * y, 0.07 + 0.25 * r * math.sin(a)
        if py < -0.06 or (pz < -0.05 and py < 0.16):
            continue
        partes.append(esfera("cabelo2", (px, py, pz), 0.05, 8, 6))
    return partes


def cabeca_oculos():
    """Aluno 3: óculos e topete."""
    partes = rosto("cabelo3") + [
        cabelo_curto("cabelo3"),
        superelipsoide("cabelo3", (0.04, 0.20, -0.09), (0.13, 0.065, 0.10), 0.9, 0.9, 16, 10),   # topete
    ]
    for lado in (-1, 1):
        partes.append(toro("oculos", (0.0, 0.0, 0.0), 0.047, 0.008, 18, 6).translada(lado * 0.075, 0.03, -0.226))
        partes.append(tubo("oculos", [(lado * 0.122, 0.035, -0.222), (lado * 0.205, 0.04, -0.10),
                                      (lado * 0.21, 0.035, 0.0)], [0.007, 0.007, 0.006], 6))   # hastes
    partes.append(tubo("oculos", [(-0.029, 0.04, -0.228), (0.0, 0.045, -0.232), (0.029, 0.04, -0.228)],
                       [0.007, 0.007, 0.007], 6))                                               # ponte
    return partes


def perseguidor():
    materiais = {
        "camisa":   (0.20, 0.25, 0.55),   # camiseta: trocada no jogo pela cor de cada aluno
        "estampa":  (0.95, 0.95, 0.92),
        "calca":    (0.22, 0.32, 0.55),   # jeans
        "tenis":    (0.95, 0.95, 0.95),
        "sola":     (0.35, 0.35, 0.38),
        "detalhe":  (0.85, 0.20, 0.15),   # faixa do tênis
        "mochila":  (0.18, 0.19, 0.22),
        "bolso":    (0.85, 0.55, 0.10),
        "pele":     (0.90, 0.75, 0.60),   # trocada no jogo: tom de cada aluno, ou a cor do estado na cabeça
        "cabelo0":  (0.25, 0.16, 0.08),
        "cabelo1":  (0.12, 0.08, 0.05),
        "cabelo2":  (0.08, 0.06, 0.05),
        "cabelo3":  (0.85, 0.70, 0.35),
        "bone":     (0.80, 0.15, 0.15),
        "elastico": (0.90, 0.30, 0.60),
        "oculos":   (0.05, 0.05, 0.05),
        "olho":     (0.05, 0.05, 0.05),
        "branco":   (0.95, 0.95, 0.95),
        "boca":     (0.55, 0.20, 0.18),
        "batom":    (0.80, 0.25, 0.35),
    }

    # Tronco: em coordenadas do boneco (pés em y = 0). Camiseta, cós da calça e mochila nas costas.
    tronco = [
        superelipsoide("camisa", (0.0, 1.05, 0.0), (0.245, 0.35, 0.135), 0.5, 0.6, 24, 16),
        superelipsoide("calca", (0.0, 0.72, 0.0), (0.235, 0.09, 0.13), 0.45, 0.5),
        tubo("pele", [(0.0, 1.36, 0.0), (0.0, 1.50, 0.0)], [0.072, 0.068]),                       # pescoço
        toro("camisa", (0.0, 0.0, 0.0), 0.085, 0.022, 18, 6),                                      # gola redonda
        superelipsoide("estampa", (0.0, 1.16, -0.133), (0.085, 0.065, 0.008), 0.7, 0.7, 14, 8),  # estampa
        superelipsoide("mochila", (0.0, 1.06, 0.215), (0.19, 0.25, 0.085), 0.45, 0.5, 18, 12),
        superelipsoide("bolso", (0.0, 0.97, 0.295), (0.13, 0.11, 0.03), 0.45, 0.5, 14, 8),         # bolso
        tubo("mochila", [(0.0, 1.30, 0.25), (0.0, 1.36, 0.22), (0.0, 1.36, 0.17)], [0.018, 0.018, 0.018], 8),   # alça de mão
    ]
    # A gola é um toro deitado (em volta do eixo y): gira o toro do eixo z para o eixo y.
    gola = tronco[3]
    gola.v = [(x, z, -y) for (x, y, z) in gola.v]
    gola.translada(0.0, 1.38, 0.0).orienta_para_fora()
    # Alças da mochila: do ombro, pela frente do peito, até a cintura.
    for lado in (-1, 1):
        x = lado * 0.13
        tronco.append(tubo("mochila", [(x, 0.92, 0.14), (x, 1.30, 0.14), (x, 1.40, 0.05),
                                       (x, 1.39, -0.07), (x, 1.28, -0.145), (x, 0.98, -0.145)],
                           [0.016, 0.018, 0.018, 0.018, 0.016, 0.014], 8))

    # Braço: preso no ombro (origem), pende para -y; manga curta de camiseta.
    braco = [
        esfera("camisa", (0.0, 0.0, 0.0), 0.088),
        tubo("camisa", [(0.0, 0.0, 0.0), (0.0, -0.21, 0.0)], [0.086, 0.082]),
        tubo("pele", [(0.0, -0.18, 0.0), (0.0, -0.40, 0.0), (0.0, -0.57, 0.0)], [0.055, 0.048, 0.043]),
        superelipsoide("pele", (0.0, -0.615, -0.005), (0.047, 0.064, 0.031), 0.8, 0.8, 12, 10),   # mão
    ]

    # Perna: presa no quadril (origem), pende para -y até o chão (-0,70). Jeans e tênis.
    perna = [
        tubo("calca", [(0.0, 0.02, 0.0), (0.0, -0.30, 0.0), (0.0, -0.61, 0.0)], [0.095, 0.086, 0.078]),
        superelipsoide("tenis", (0.0, -0.648, -0.035), (0.078, 0.045, 0.135), 0.55, 0.6, 16, 10),
        superelipsoide("sola", (0.0, -0.688, -0.035), (0.082, 0.013, 0.14), 0.4, 0.6, 16, 6),
    ]
    for lado in (-1, 1):
        perna.append(superelipsoide("detalhe", (lado * 0.076, -0.645, -0.03), (0.006, 0.016, 0.065), 0.8, 0.8, 8, 6))

    objetos = [("tronco", tronco), ("braco", braco), ("perna", perna),
               ("cabeca_0", cabeca_bone()), ("cabeca_1", cabeca_rabo_de_cavalo()),
               ("cabeca_2", cabeca_black_power()), ("cabeca_3", cabeca_oculos())]
    return objetos, materiais


# ---------------------------------------------------------------- gato
# Medidas iguais às do gato de primitivas (gato.cpp): corpo centrado em y = 0,32,
# patas presas em y = 0,22, rabo na traseira (0; 0,38; 0,26), cabeça em (0; 0,50; -0,26).

def gato():
    materiais = {
        "pelo":    (0.90, 0.50, 0.15),   # trocada no jogo: laranja (comum) ou cinza (guia)
        "claro":   (0.95, 0.80, 0.60),   # focinho, patas, ponta do rabo, orelha por dentro
        "nariz":   (0.85, 0.45, 0.55),
        "olho":    (0.30, 0.75, 0.25),
        "pupila":  (0.03, 0.03, 0.03),
        "bigode":  (0.90, 0.90, 0.90),
        "coleira": (0.15, 0.35, 0.95),
        "sino":    (0.95, 0.80, 0.20),
    }

    # Corpo: centro na origem, frente em -z. Ancas e ombros dão o formato de gato.
    corpo = [
        superelipsoide("pelo", (0.0, 0.0, 0.0), (0.16, 0.15, 0.28), 0.9, 1.0, 22, 14),
        superelipsoide("pelo", (-0.075, -0.02, 0.15), (0.085, 0.11, 0.11), 1.0, 1.0, 14, 10),
        superelipsoide("pelo", (0.075, -0.02, 0.15), (0.085, 0.11, 0.11), 1.0, 1.0, 14, 10),
        superelipsoide("claro", (0.0, -0.03, -0.19), (0.10, 0.10, 0.09), 1.0, 1.0, 14, 10),   # peito
    ]

    # Pata: presa em cima (origem), desce até o chão (-0,22).
    pata = [
        tubo("pelo", [(0.0, 0.03, 0.0), (0.0, -0.10, 0.0), (0.0, -0.19, 0.0)], [0.05, 0.042, 0.036], 12),
        superelipsoide("claro", (0.0, -0.198, -0.015), (0.042, 0.024, 0.055), 0.8, 0.8, 12, 8),
    ]

    # Rabo: preso na base (origem), cresce para +z e curva para cima na ponta.
    pontos, raios = [], []
    for i in range(9):
        t = i / 8.0
        pontos.append((0.0, 0.06 * t * t, 0.30 * t))
        raios.append(0.042 * (1.0 - t) + 0.02 * t)
    rabo = [
        tubo("pelo", pontos, raios, 12),
        esfera("claro", pontos[-1], 0.024, 10, 8),
    ]

    # Cabeça: centro na origem; olhos são outro objeto (fecham com escala no jogo).
    cabeca = [
        superelipsoide("pelo", (0.0, 0.0, 0.0), (0.15, 0.13, 0.14), 0.8, 1.0, 20, 14),
        superelipsoide("pelo", (-0.065, -0.045, -0.07), (0.07, 0.055, 0.065), 1.0, 1.0, 12, 8),   # bochechas
        superelipsoide("pelo", (0.065, -0.045, -0.07), (0.07, 0.055, 0.065), 1.0, 1.0, 12, 8),
        cone("pelo", (-0.08, 0.08, 0.0), (-0.10, 0.215, 0.01), 0.055, 10),      # orelhas
        cone("pelo", (0.08, 0.08, 0.0), (0.10, 0.215, 0.01), 0.055, 10),
        cone("claro", (-0.08, 0.085, -0.02), (-0.097, 0.19, -0.012), 0.033, 8),   # dentro da orelha
        cone("claro", (0.08, 0.085, -0.02), (0.097, 0.19, -0.012), 0.033, 8),
        superelipsoide("claro", (0.0, -0.04, -0.125), (0.058, 0.04, 0.035), 1.0, 1.0, 12, 8),    # focinho
        superelipsoide("nariz", (0.0, -0.012, -0.158), (0.02, 0.013, 0.012), 1.0, 1.0, 10, 6),
    ]
    for lado in (-1, 1):   # bigodes: tubos finos saindo do focinho
        for k, dy in enumerate((-0.02, -0.035, -0.05)):
            cabeca.append(tubo("bigode",
                               [(lado * 0.045, dy, -0.15), (lado * 0.17, dy + 0.012 * (1 - k), -0.12)],
                               [0.0035, 0.002], 5))

    # Olho: centro na origem (o jogo posiciona e achata para fechar).
    olho = [
        superelipsoide("olho", (0.0, 0.0, 0.0), (0.03, 0.03, 0.022), 1.0, 1.0, 12, 8),
        superelipsoide("pupila", (0.0, 0.0, -0.016), (0.008, 0.022, 0.01), 1.0, 1.0, 8, 8),
    ]

    # Coleira do guia: toro em volta do pescoço (eixo z), com um sininho.
    coleira = [
        toro("coleira", (0.0, 0.0, 0.0), 0.10, 0.022),
        esfera("sino", (0.0, -0.12, -0.02), 0.026, 10, 8),
    ]

    objetos = [("corpo", corpo), ("pata", pata), ("rabo", rabo), ("cabeca", cabeca),
               ("olho", olho), ("coleira", coleira)]
    return objetos, materiais


if __name__ == "__main__":
    pasta = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "assets", "modelos")
    salva("perseguidor", *perseguidor(), pasta=pasta)
    salva("gato", *gato(), pasta=pasta)
