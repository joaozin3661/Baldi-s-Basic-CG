#include "modelo.h"
#include <cstdio>
#include <cstring>
#include <cstdlib>
#include <cmath>
#include <string>
#include <vector>

// ---------------------------------------------------------------- estrutura

struct Material {
    std::string nome;
    GLfloat cor[4];   // Kd do .mtl
};

// Trecho de um objeto com um único material: vira uma display list.
struct Trecho {
    int material;               // índice em Modelo::materiais (-1 = sem material)
    std::vector<float> dados;   // por vértice: nx, ny, nz, x, y, z (triângulos)
    GLuint lista;
};

struct Objeto {
    std::string nome;
    std::vector<Trecho> trechos;
};

struct Modelo {
    std::vector<Material> materiais;
    std::vector<Objeto> objetos;
};

// ---------------------------------------------------------------- leitura

// Abre "assets/modelos/<arquivo>" procurando a partir da pasta atual e de duas acima.
// Guarda em 'pasta' o diretório onde achou, para abrir o .mtl ao lado do .obj.
static FILE *abreModelo(const char *arquivo, std::string &pasta) {
    const char *prefixos[] = { "", "../", "../../" };
    for (int i = 0; i < 3; i++) {
        std::string dir = std::string(prefixos[i]) + "assets/modelos/";
        FILE *f = fopen((dir + arquivo).c_str(), "r");
        if (f) { pasta = dir; return f; }
    }
    return NULL;
}

static void leMateriais(Modelo &m, const std::string &caminho) {
    FILE *f = fopen(caminho.c_str(), "r");
    if (!f) {
        printf("Modelo: nao achei os materiais %s\n", caminho.c_str());
        return;
    }
    char linha[512], nome[256];
    float r, g, b;
    while (fgets(linha, sizeof(linha), f)) {
        if (sscanf(linha, " newmtl %255s", nome) == 1) {
            Material mat;
            mat.nome = nome;
            mat.cor[0] = mat.cor[1] = mat.cor[2] = 0.8f;
            mat.cor[3] = 1.0f;
            m.materiais.push_back(mat);
        } else if (sscanf(linha, " Kd %f %f %f", &r, &g, &b) == 3 && !m.materiais.empty()) {
            Material &mat = m.materiais.back();
            mat.cor[0] = r; mat.cor[1] = g; mat.cor[2] = b;
        }
    }
    fclose(f);
}

static int achaMaterial(const Modelo &m, const char *nome) {
    for (size_t i = 0; i < m.materiais.size(); i++)
        if (m.materiais[i].nome == nome) return (int) i;
    return -1;
}

// Converte um índice do .obj (começa em 1; negativo conta do fim) para começar em 0.
static int indice(int i, int quant) {
    return i > 0 ? i - 1 : quant + i;
}

// Lê um vértice de face: "v", "v/t", "v//n" ou "v/t/n". Devolve os índices (base 0) de v e n;
// n = -1 quando a face não traz normal.
static void leVerticeFace(const char *token, int quantV, int quantN, int *v, int *n) {
    *v = indice(atoi(token), quantV);
    *n = -1;
    const char *barra = strchr(token, '/');
    if (barra) {
        const char *barra2 = strchr(barra + 1, '/');
        if (barra2 && barra2[1] != '\0') *n = indice(atoi(barra2 + 1), quantN);
    }
}

// Trecho atual do objeto atual: começa um novo quando muda o material.
static Trecho &trechoAtual(Modelo &m, int material) {
    if (m.objetos.empty()) {   // faces antes de qualquer "o": objeto sem nome
        Objeto o;
        m.objetos.push_back(o);
    }
    Objeto &o = m.objetos.back();
    if (o.trechos.empty() || o.trechos.back().material != material) {
        Trecho t;
        t.material = material;
        t.lista = 0;
        o.trechos.push_back(t);
    }
    return o.trechos.back();
}

static void poeVertice(Trecho &t, const float *n, const float *p) {
    t.dados.push_back(n[0]); t.dados.push_back(n[1]); t.dados.push_back(n[2]);
    t.dados.push_back(p[0]); t.dados.push_back(p[1]); t.dados.push_back(p[2]);
}

// ---------------------------------------------------------------- interface

Modelo *carregaModelo(const char *arquivo) {
    std::string pasta;
    FILE *f = abreModelo(arquivo, pasta);
    if (!f) {
        printf("Modelo: nao achei assets/modelos/%s; usando primitivas GLUT\n", arquivo);
        return NULL;
    }

    Modelo *m = new Modelo;
    std::vector<float> pos, nor;   // x, y, z em sequência
    int material = -1;
    int faces = 0;
    char linha[1024], nome[256];
    float x, y, z;

    while (fgets(linha, sizeof(linha), f)) {
        if (linha[0] == 'v' && linha[1] == ' ' && sscanf(linha + 2, "%f %f %f", &x, &y, &z) == 3) {
            pos.push_back(x); pos.push_back(y); pos.push_back(z);
        } else if (linha[0] == 'v' && linha[1] == 'n' && sscanf(linha + 3, "%f %f %f", &x, &y, &z) == 3) {
            nor.push_back(x); nor.push_back(y); nor.push_back(z);
        } else if ((linha[0] == 'o' || linha[0] == 'g') && linha[1] == ' '
                   && sscanf(linha + 2, "%255s", nome) == 1) {
            Objeto o;
            o.nome = nome;
            m->objetos.push_back(o);
        } else if (sscanf(linha, " usemtl %255s", nome) == 1) {
            material = achaMaterial(*m, nome);
        } else if (sscanf(linha, " mtllib %255s", nome) == 1) {
            leMateriais(*m, pasta + nome);
        } else if (linha[0] == 'f' && linha[1] == ' ') {
            // Polígono com k vértices: vira k - 2 triângulos em leque (0, i, i+1).
            int vs[64], ns[64], k = 0;
            int quantV = (int) pos.size() / 3, quantN = (int) nor.size() / 3;
            char *token = strtok(linha + 2, " \t\r\n");
            while (token && k < 64) {
                leVerticeFace(token, quantV, quantN, &vs[k], &ns[k]);
                k++;
                token = strtok(NULL, " \t\r\n");
            }
            if (k < 3) continue;

            Trecho &t = trechoAtual(*m, material);
            for (int i = 1; i + 1 < k; i++) {
                int tri[3] = { 0, i, i + 1 };
                // Sem normal no arquivo: usa a normal da face (produto vetorial de duas arestas).
                float nf[3] = { 0.0f, 1.0f, 0.0f };
                const float *a = &pos[vs[0] * 3], *b = &pos[vs[i] * 3], *c = &pos[vs[i + 1] * 3];
                float u[3] = { b[0] - a[0], b[1] - a[1], b[2] - a[2] };
                float w[3] = { c[0] - a[0], c[1] - a[1], c[2] - a[2] };
                nf[0] = u[1] * w[2] - u[2] * w[1];
                nf[1] = u[2] * w[0] - u[0] * w[2];
                nf[2] = u[0] * w[1] - u[1] * w[0];
                float tam = sqrtf(nf[0] * nf[0] + nf[1] * nf[1] + nf[2] * nf[2]);
                if (tam > 0.0f) { nf[0] /= tam; nf[1] /= tam; nf[2] /= tam; }

                for (int j = 0; j < 3; j++) {
                    int iv = vs[tri[j]], in = ns[tri[j]];
                    const float *n = (in >= 0 && in < quantN) ? &nor[in * 3] : nf;
                    poeVertice(t, n, &pos[iv * 3]);
                }
            }
            faces++;
        }
    }
    fclose(f);

    // Cada trecho vira uma display list: a geometria vai para a placa uma vez só.
    for (size_t i = 0; i < m->objetos.size(); i++) {
        for (size_t j = 0; j < m->objetos[i].trechos.size(); j++) {
            Trecho &t = m->objetos[i].trechos[j];
            t.lista = glGenLists(1);
            glNewList(t.lista, GL_COMPILE);
            glBegin(GL_TRIANGLES);
            for (size_t k = 0; k < t.dados.size(); k += 6) {
                glNormal3f(t.dados[k], t.dados[k + 1], t.dados[k + 2]);
                glVertex3f(t.dados[k + 3], t.dados[k + 4], t.dados[k + 5]);
            }
            glEnd();
            glEndList();
            std::vector<float>().swap(t.dados);   // já está na display list: libera a memória
        }
    }

    printf("Modelo: %s%s com %d objetos, %d vertices, %d faces, %d materiais\n", pasta.c_str(), arquivo,
           (int) m->objetos.size(), (int) pos.size() / 3, faces, (int) m->materiais.size());
    return m;
}

bool desenhaObjeto(const Modelo *modelo, const char *objeto, const TrocaCor *trocas, int quantTrocas) {
    if (!modelo) return false;
    for (size_t i = 0; i < modelo->objetos.size(); i++) {
        const Objeto &o = modelo->objetos[i];
        if (o.nome != objeto) continue;

        for (size_t j = 0; j < o.trechos.size(); j++) {
            const Trecho &t = o.trechos[j];
            if (t.material >= 0) {
                const Material &mat = modelo->materiais[t.material];
                const GLfloat *cor = mat.cor;
                for (int k = 0; k < quantTrocas; k++)
                    if (mat.nome == trocas[k].material) cor = trocas[k].cor;
                glMaterialfv(GL_FRONT, GL_AMBIENT_AND_DIFFUSE, cor);
            }
            glCallList(t.lista);
        }
        return true;
    }
    return false;
}
