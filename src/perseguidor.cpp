#include "perseguidor.h"
#include "caminho.h"
#include "mapa.h"
#include "jogador.h"
#include "jogo.h"
#include "gl_includes.h"
#include "modelo.h"
#include "som.h"
#include <cmath>
#include <cstdio>

Perseguidor perseguidores[PERSEGUIDOR_QUANT];
static Modelo *modeloPerseguidor = NULL;   // assets/modelos/perseguidor.obj (NULL = primitivas GLUT)

#define GRAUS_POR_RADIANO 57.29578f

static const char *nomeEstado(EstadoPerseguidor e) {
    switch (e) {
        case PERSEGUIDOR_VAGANDO:     return "vagando";
        case PERSEGUIDOR_PERSEGUINDO: return "perseguindo";
        case PERSEGUIDOR_ARRASTANDO:  return "arrastando";
        case PERSEGUIDOR_RECUPERANDO: return "recuperando";
    }
    return "?";
}

// ---------------------------------------------------------------- percepção

// Distância no chão até o jogador.
static float distanciaAoJogador(const Perseguidor &p) {
    float dx = jogador.x - p.x, dz = jogador.z - p.z;
    return sqrtf(dx * dx + dz * dz);
}

// Colisão esfera x esfera (aula 21): há contato quando a distância entre os centros
// é menor que a soma dos raios.
static bool encostaNoJogador(const Perseguidor &p) {
    return distanciaAoJogador(p) < PERSEGUIDOR_RAIO + JOGADOR_RAIO;
}

// Percebe o jogador se ele está dentro do alcance e nenhuma parede bloqueia a visão.
// Durante a trégua (logo depois de soltá-lo) finge que não vê, senão o agarraria de novo na hora.
static bool veJogador(const Perseguidor &p) {
    return p.tregua <= 0.0f
        && distanciaAoJogador(p) < PERSEGUIDOR_ALCANCE_VE
        && haLinhaDeVisao(p.x, p.z, jogador.x, jogador.z);
}

// ---------------------------------------------------------------- máquina de estados

static void trocaEstado(Perseguidor &p, EstadoPerseguidor novo) {
    if (p.estado == novo) return;
    printf("Perseguidor %d: %s -> %s\n", p.id, nomeEstado(p.estado), nomeEstado(novo));
    p.estado = novo;
    p.tempoNoEstado = 0.0f;
    if (novo == PERSEGUIDOR_PERSEGUINDO)   // viu o aluno: um aviso, mais alto quanto mais perto
        tocaSom(SOM_ALERTA, 0.4f + 0.6f * volumePorDistancia(distanciaAoJogador(p), PERSEGUIDOR_ALCANCE_PERDE));
}

// Mecânica de contato (DECISOES.md, 16/11/2026): o perseguidor não derrota o aluno,
// ele o agarra e o arrasta de volta para a entrada da faculdade. O progresso
// (cadernos, tempo) fica. Para se soltar, o aluno se debate (teclas de andar).
static void agarraJogador(Perseguidor &p) {
    printf("Perseguidor %d agarrou o aluno! Aperte as teclas de andar para se soltar.\n", p.id);
    tocaSom(SOM_AGARRA);
    p.sacudidas = 0.0f;
    p.chegouAoInicio = false;
    // O aluno vira para o perseguidor: vê quem o pegou.
    jogador.yaw = atan2f(p.x - jogador.x, -(p.z - jogador.z));
}

static void soltaJogador(Perseguidor &p, const char *motivo) {
    printf("Perseguidor %d: %s\n", p.id, motivo);
    p.tregua = PERSEGUIDOR_TREGUA;
    tocaSom(SOM_SOLTA);
}

// Só um perseguidor carrega o aluno por vez: devolve quem está arrastando, ou NULL.
static Perseguidor *quemArrasta() {
    for (int i = 0; i < PERSEGUIDOR_QUANT; i++)
        if (perseguidores[i].estado == PERSEGUIDOR_ARRASTANDO) return &perseguidores[i];
    return NULL;
}

// Todas as transições ficam aqui, para serem fáceis de mostrar na apresentação.
static void transita(Perseguidor &p) {
    switch (p.estado) {
        case PERSEGUIDOR_VAGANDO:
            if (quemArrasta() == NULL && veJogador(p)) trocaEstado(p, PERSEGUIDOR_PERSEGUINDO);
            break;

        case PERSEGUIDOR_PERSEGUINDO:
            if (quemArrasta() != NULL) {
                trocaEstado(p, PERSEGUIDOR_VAGANDO);   // outro já pegou o aluno: perde o interesse
            } else if (encostaNoJogador(p)) {
                agarraJogador(p);
                trocaEstado(p, PERSEGUIDOR_ARRASTANDO);
            } else if (distanciaAoJogador(p) > PERSEGUIDOR_ALCANCE_PERDE) {
                trocaEstado(p, PERSEGUIDOR_VAGANDO);   // o aluno fugiu para longe
            }
            break;

        case PERSEGUIDOR_ARRASTANDO:
            if (p.sacudidas >= PERSEGUIDOR_SACUDIDAS) {
                soltaJogador(p, "O aluno se debateu e se soltou!");
                trocaEstado(p, PERSEGUIDOR_RECUPERANDO);
            } else if (p.chegouAoInicio) {
                iniciaJogador();   // deixa o aluno na célula S; não mexe em jogo.*
                soltaJogador(p, "Perseguidor levou o aluno de volta ao inicio.");
                trocaEstado(p, PERSEGUIDOR_RECUPERANDO);
            }
            break;

        case PERSEGUIDOR_RECUPERANDO:
            if (p.tempoNoEstado >= PERSEGUIDOR_RECUPERACAO)
                trocaEstado(p, PERSEGUIDOR_VAGANDO);
            break;
    }
}

// ---------------------------------------------------------------- movimento

// Escolhe a próxima célula a partir da célula atual, conforme o estado.
// O caminho (até o jogador ou até a entrada) é recalculado a cada célula alcançada
// (meio segundo, mais ou menos), não a cada quadro.
static void escolheProximaCelula(Perseguidor &p) {
    int l, c;
    celulaDoMundo(p.x, p.z, &l, &c);

    int lProx = l, cProx = c;
    bool achou = false;

    if (p.estado == PERSEGUIDOR_PERSEGUINDO) {
        int lJog, cJog;
        celulaDoMundo(jogador.x, jogador.z, &lJog, &cJog);
        achou = proximoPasso(l, c, lJog, cJog, &lProx, &cProx);
    } else if (p.estado == PERSEGUIDOR_ARRASTANDO) {
        achou = proximoPasso(l, c, p.lInicio, p.cInicio, &lProx, &cProx);
        if (!achou) {   // já está na célula S (ou ela é inalcançável): fica nela
            p.lAnterior = l;
            p.cAnterior = c;
            p.lAlvo = l;
            p.cAlvo = c;
            return;
        }
    }
    if (!achou)   // vagando, ou sem caminho: sorteia uma direção (estado 1 do Pacman)
        achou = sorteiaVizinho(l, c, p.lAnterior, p.cAnterior, &lProx, &cProx);

    if (achou) {
        p.lAnterior = l;
        p.cAnterior = c;
        p.lAlvo = lProx;
        p.cAlvo = cProx;
    }
}

// Anda em direção a um ponto; testa cada eixo separado para deslizar na parede.
// Retorna verdadeiro se chegou.
static bool andaPara(Perseguidor &p, float xAlvo, float zAlvo, float dt) {
    float dx = xAlvo - p.x, dz = zAlvo - p.z;
    float distancia = sqrtf(dx * dx + dz * dz);
    float passo = p.velocidade * dt;

    if (distancia <= passo) {   // chega neste quadro
        p.x = xAlvo;
        p.z = zAlvo;
        return true;
    }

    dx *= passo / distancia;
    dz *= passo / distancia;
    p.yaw = atan2f(dx, -dz);   // mesma convenção do jogador: 0 = olhando para -z
    p.faseAnimacao += passo * 4.0f;

    if (!colideComMapa(p.x + dx, p.z, PERSEGUIDOR_RAIO)) p.x += dx;
    if (!colideComMapa(p.x, p.z + dz, PERSEGUIDOR_RAIO)) p.z += dz;
    return false;
}

// Arrastando: o aluno vai preso logo atrás do perseguidor (ele o puxa pelo braço).
// Se atrás dele for parede, o aluno fica em cima dele mesmo, para nunca entrar na parede.
static void carregaJogador(const Perseguidor &p) {
    float atrasX = p.x - sinf(p.yaw) * PERSEGUIDOR_DIST_ARRASTO;
    float atrasZ = p.z + cosf(p.yaw) * PERSEGUIDOR_DIST_ARRASTO;
    if (!colideComMapa(atrasX, atrasZ, JOGADOR_RAIO)) {
        jogador.x = atrasX;
        jogador.z = atrasZ;
    } else {
        jogador.x = p.x;
        jogador.z = p.z;
    }
}

static void move(Perseguidor &p, float dt) {
    if (p.estado == PERSEGUIDOR_RECUPERANDO) return;   // fica parado

    int l, c;
    celulaDoMundo(p.x, p.z, &l, &c);

    // Perseguindo e já na célula do jogador: vai reto nele (não há parede no meio).
    if (p.estado == PERSEGUIDOR_PERSEGUINDO) {
        int lJog, cJog;
        celulaDoMundo(jogador.x, jogador.z, &lJog, &cJog);
        if (l == lJog && c == cJog) {
            andaPara(p, jogador.x, jogador.z, dt);
            p.lAlvo = l;
            p.cAlvo = c;
            return;
        }
    }

    float xAlvo, zAlvo;
    centroDaCelula(p.lAlvo, p.cAlvo, &xAlvo, &zAlvo);
    bool chegou = andaPara(p, xAlvo, zAlvo, dt);

    if (p.estado == PERSEGUIDOR_ARRASTANDO) {
        carregaJogador(p);
        if (chegou && p.lAlvo == p.lInicio && p.cAlvo == p.cInicio)
            p.chegouAoInicio = true;   // transita() solta o aluno no próximo quadro
    }
    if (chegou) escolheProximaCelula(p);
}

// ---------------------------------------------------------------- interface

// Células de nascimento dos perseguidores (linha, coluna). O primeiro nasce no 'X' do mapa;
// os outros ficam longe da entrada e uns dos outros. Se a célula não for corredor,
// o perseguidor nasce junto do primeiro.
static const int nascimentoExtra[PERSEGUIDOR_QUANT][2] = {
    { -1, -1 },   // 0: célula 'X' do mapa
    { 17, 10 },   // 1: corredor inferior
    {  1, 19 },   // 2: canto superior direito
    {  5, 13 }    // 3: corredor do centro-norte
};

static void iniciaUm(Perseguidor &p, int id) {
    p.id = id;
    p.x = p.z = -1.0f;
    if (id == 0) {
        for (int l = 0; l < MAPA_LINHAS && p.x < 0.0f; l++)
            for (int c = 0; c < MAPA_COLUNAS; c++)
                if (celula(l, c) == CEL_PERSEGUIDOR) {
                    centroDaCelula(l, c, &p.x, &p.z);
                    break;
                }
        if (p.x < 0.0f) {   // mapa sem símbolo: nasce no canto oposto ao do jogador
            centroDaCelula(MAPA_LINHAS - 2, MAPA_COLUNAS - 2, &p.x, &p.z);
            printf("Aviso: mapa sem '%c'; perseguidor nasce em (%d, %d)\n",
                   CEL_PERSEGUIDOR, MAPA_LINHAS - 2, MAPA_COLUNAS - 2);
        }
    } else {
        int l = nascimentoExtra[id][0], c = nascimentoExtra[id][1];
        centroDaCelula(l, c, &p.x, &p.z);
        if (colideComMapa(p.x, p.z, PERSEGUIDOR_RAIO)) {
            p.x = perseguidores[0].x;
            p.z = perseguidores[0].z;
            printf("Aviso: celula (%d, %d) nao e corredor; perseguidor %d nasce junto do 0\n", l, c, id);
        }
    }

    // Célula S: para onde ele arrasta o aluno.
    float xInicio, zInicio;
    posicaoInicial(&xInicio, &zInicio);
    celulaDoMundo(xInicio, zInicio, &p.lInicio, &p.cInicio);

    p.yaw = 0.0f;
    p.estado = PERSEGUIDOR_VAGANDO;
    p.velocidade = PERSEGUIDOR_VEL_BASE;
    p.tempoNoEstado = 0.0f;
    p.tregua = 0.0f;
    p.faseAnimacao = 0.0f;
    p.sacudidas = 0.0f;
    p.chegouAoInicio = false;
    p.lAnterior = p.cAnterior = -1;
    celulaDoMundo(p.x, p.z, &p.lAlvo, &p.cAlvo);
    escolheProximaCelula(p);
    printf("Perseguidor %d: nasce em (%.1f, %.1f), estado %s\n", id, p.x, p.z, nomeEstado(p.estado));
}

// Resume os perseguidores em jogo.perseguidor*: posição do mais próximo do aluno (distância
// e HUD) e se algum está perseguindo ou arrastando (alerta).
static void publicaEstado() {
    int maisPerto = 0;
    float menor = 1e9f;
    bool perseguindo = false;
    for (int i = 0; i < PERSEGUIDOR_QUANT; i++) {
        const Perseguidor &p = perseguidores[i];
        float d = distanciaAoJogador(p);
        if (d < menor) { menor = d; maisPerto = i; }
        if (p.estado == PERSEGUIDOR_PERSEGUINDO || p.estado == PERSEGUIDOR_ARRASTANDO) perseguindo = true;
    }
    jogo.perseguidorPerseguindo = perseguindo;
    jogo.perseguidorX = perseguidores[maisPerto].x;
    jogo.perseguidorZ = perseguidores[maisPerto].z;
}

void iniciaPerseguidor() {
    // Modelo 3D (aula 24): carregado uma vez; sem o arquivo, o boneco de primitivas é usado.
    if (!modeloPerseguidor) modeloPerseguidor = carregaModelo("perseguidor.obj");
    for (int i = 0; i < PERSEGUIDOR_QUANT; i++) iniciaUm(perseguidores[i], i);
    jogo.perseguidorAtivo = true;
    publicaEstado();
}

static void atualizaUm(Perseguidor &p, float dt) {
    // Acelera a cada caderno coletado (lido a cada quadro, como no jogo original).
    // Arrastando o aluno, anda devagar, para dar tempo de ele se debater.
    if (p.estado == PERSEGUIDOR_ARRASTANDO)
        p.velocidade = PERSEGUIDOR_VEL_ARRASTO;
    else
        p.velocidade = PERSEGUIDOR_VEL_BASE + PERSEGUIDOR_VEL_POR_CADERNO * jogo.cadernosColetados;
    p.tempoNoEstado += dt;
    if (p.tregua > 0.0f) p.tregua -= dt;

    // A força da sacudida escorre com o tempo: apertar devagar não solta.
    if (p.sacudidas > 0.0f) {
        p.sacudidas -= PERSEGUIDOR_SACUDIDA_DECAI * dt;
        if (p.sacudidas < 0.0f) p.sacudidas = 0.0f;
    }

    transita(p);
    move(p, dt);
}

void atualizaPerseguidor(float dt) {
    for (int i = 0; i < PERSEGUIDOR_QUANT; i++) atualizaUm(perseguidores[i], dt);
    publicaEstado();   // estado compartilhado, para o HUD (alerta de proximidade) e o áudio
}

bool perseguidorAgarrouJogador() {
    return quemArrasta() != NULL;
}

void sacodeJogador() {
    Perseguidor *p = quemArrasta();
    if (p == NULL) return;
    p->sacudidas += 1.0f;
    tocaSom(SOM_DEBATE, 0.5f + 0.5f * p->sacudidas / PERSEGUIDOR_SACUDIDAS);
    printf("Aluno se debate: %.0f/%.0f\n", p->sacudidas, PERSEGUIDOR_SACUDIDAS);
}

// ---------------------------------------------------------------- desenho

// Caixa com o centro em (0, 0, 0) e lados (lx, ly, lz).
static void caixa(float lx, float ly, float lz) {
    glPushMatrix();
    glScalef(lx, ly, lz);
    glutSolidCube(1.0);
    glPopMatrix();
}

// Um membro preso no ombro ou no quadril: gira em torno do ponto de apoio e pende para baixo.
static void membro(float x, float yApoio, float comprimento, float grossura, float anguloGraus) {
    glPushMatrix();
    glTranslatef(x, yApoio, 0.0f);
    glRotatef(anguloGraus, 1.0f, 0.0f, 0.0f);
    glTranslatef(0.0f, -comprimento * 0.5f, 0.0f);
    caixa(grossura, comprimento, grossura);
    glPopMatrix();
}

// Boneco antigo, de primitivas GLUT: usado só se o modelo .obj não for encontrado.
static void desenhaComPrimitivas(const GLfloat *corRoupa, const GLfloat *corPele, const GLfloat *corCabeca,
                                 float balanco, float bracoEsq, float bracoDir) {
    // Tronco
    glMaterialfv(GL_FRONT, GL_AMBIENT_AND_DIFFUSE, corRoupa);
    glPushMatrix();
    glTranslatef(0.0f, 1.05f, 0.0f);
    caixa(0.50f, 0.70f, 0.28f);
    glPopMatrix();

    // Pernas (presas no quadril, y = 0.70)
    membro(-0.13f, 0.70f, 0.70f, 0.18f,  balanco);
    membro( 0.13f, 0.70f, 0.70f, 0.18f, -balanco);

    // Braços (presos no ombro, y = 1.35)
    glMaterialfv(GL_FRONT, GL_AMBIENT_AND_DIFFUSE, corPele);
    membro(-0.33f, 1.35f, 0.65f, 0.14f, bracoEsq);
    membro( 0.33f, 1.35f, 0.65f, 0.14f, bracoDir);

    // Cabeça
    glMaterialfv(GL_FRONT, GL_AMBIENT_AND_DIFFUSE, corCabeca);
    glPushMatrix();
    glTranslatef(0.0f, 1.65f, 0.0f);
    glutSolidSphere(0.24, 16, 16);
    glPopMatrix();

    // Nariz: um cone apontando para a frente (-z), para se ver para onde ele olha
    glPushMatrix();
    glTranslatef(0.0f, 1.62f, -0.22f);
    glRotatef(180.0f, 0.0f, 1.0f, 0.0f);   // o cone do GLUT aponta para +z
    glutSolidCone(0.06, 0.12, 8, 2);
    glPopMatrix();
}

// Uma parte do modelo .obj presa num ponto de giro (ombro ou quadril), girada em torno do eixo x.
static void parteGirada(const char *objeto, float x, float y, float anguloGraus,
                        const TrocaCor *trocas, int quantTrocas) {
    glPushMatrix();
    glTranslatef(x, y, 0.0f);
    glRotatef(anguloGraus, 1.0f, 0.0f, 0.0f);
    desenhaObjeto(modeloPerseguidor, objeto, trocas, quantTrocas);
    glPopMatrix();
}

// Aluno do modelo .obj (assets/modelos/perseguidor.obj): mesma hierarquia e mesmos pontos de
// giro do boneco de primitivas. O corpo é o mesmo para todos; cada um tem a sua cabeça
// ("cabeca_0" a "cabeca_3": boné, rabo de cavalo, black power, óculos), a cor da camiseta e o
// tom de pele. A pele da cabeça muda para a cor do estado (corCabeca).
static void desenhaComModelo(int id, const GLfloat *corRoupa, const GLfloat *corPele,
                             const GLfloat *corCabeca, float balanco, float bracoEsq, float bracoDir) {
    TrocaCor corpo[] = { { "camisa", corRoupa }, { "pele", corPele } };
    TrocaCor cabeca[] = { { "pele", corCabeca } };

    desenhaObjeto(modeloPerseguidor, "tronco", corpo, 2);
    parteGirada("perna", -0.13f, 0.70f,  balanco, NULL, 0);
    parteGirada("perna",  0.13f, 0.70f, -balanco, NULL, 0);
    parteGirada("braco", -0.33f, 1.35f, bracoEsq, corpo, 2);
    parteGirada("braco",  0.33f, 1.35f, bracoDir, corpo, 2);

    glPushMatrix();
    glTranslatef(0.0f, 1.65f, 0.0f);
    char nome[16];
    sprintf(nome, "cabeca_%d", id % 4);
    if (!desenhaObjeto(modeloPerseguidor, nome, cabeca, 1))   // modelo antigo, de cabeça única
        desenhaObjeto(modeloPerseguidor, "cabeca", cabeca, 1);
    glPopMatrix();
}

static void desenhaUm(const Perseguidor &p) {
    // Cada aluno veste uma camiseta de uma cor, para distingui-los de longe, e tem o seu tom de pele.
    static const GLfloat roupas[PERSEGUIDOR_QUANT][4] = {
        { 0.20f, 0.25f, 0.55f, 1.0f },   // azul escuro
        { 0.20f, 0.50f, 0.25f, 1.0f },   // verde
        { 0.85f, 0.62f, 0.15f, 1.0f },   // mostarda
        { 0.50f, 0.12f, 0.30f, 1.0f }    // vinho
    };
    const GLfloat *corRoupa = roupas[p.id];
    static const GLfloat tonsPele[PERSEGUIDOR_QUANT][4] = {
        { 0.92f, 0.76f, 0.62f, 1.0f },
        { 0.80f, 0.60f, 0.45f, 1.0f },
        { 0.45f, 0.30f, 0.20f, 1.0f },
        { 0.96f, 0.82f, 0.70f, 1.0f }
    };
    const GLfloat *corPele = tonsPele[p.id];
    GLfloat branco[]     = { 1.0f, 1.0f, 1.0f, 1.0f };

    // Braços e pernas balançam em oposição, como num passo; parado, ficam retos.
    float balanco = 0.0f;
    if (p.estado != PERSEGUIDOR_RECUPERANDO) balanco = 35.0f * sinf(p.faseAnimacao);

    // Arrastando: os braços ficam esticados para trás, segurando o aluno.
    float bracoEsq = -balanco, bracoDir = balanco;
    if (p.estado == PERSEGUIDOR_ARRASTANDO) bracoEsq = bracoDir = -60.0f;

    // Cabeça: mesmo tom de pele dos braços (o estado aparece no movimento e no console).
    const GLfloat *corCabeca = corPele;

    glDisable(GL_TEXTURE_2D);   // os modelos e as primitivas GLUT não têm coordenadas de textura
    glEnable(GL_NORMALIZE);     // o glScalef das caixas esticaria as normais e escureceria a luz

    glPushMatrix();
    glTranslatef(p.x, 0.0f, p.z);
    // glRotatef gira no sentido anti-horário visto de cima; o yaw do jogo cresce no sentido
    // horário (de -z para +x), por isso o sinal negativo.
    glRotatef(-p.yaw * GRAUS_POR_RADIANO, 0.0f, 1.0f, 0.0f);

    if (modeloPerseguidor) desenhaComModelo(p.id, corRoupa, corPele, corCabeca, balanco, bracoEsq, bracoDir);
    else                   desenhaComPrimitivas(corRoupa, corPele, corCabeca, balanco, bracoEsq, bracoDir);

    glPopMatrix();

    // Restaura o que o cenário usa: material branco (a textura dá a cor) e textura ligada.
    glMaterialfv(GL_FRONT, GL_AMBIENT_AND_DIFFUSE, branco);
    glDisable(GL_NORMALIZE);
    glEnable(GL_TEXTURE_2D);
}

void desenhaPerseguidor() {
    for (int i = 0; i < PERSEGUIDOR_QUANT; i++) desenhaUm(perseguidores[i]);
}
