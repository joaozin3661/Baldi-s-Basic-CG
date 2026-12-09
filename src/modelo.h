// Carregador de modelos 3D no formato Wavefront .obj, com materiais .mtl (aula 24).
//
// O .obj é dividido em objetos ("o nome"), um por parte do corpo; cada parte é modelada em volta
// do seu ponto de giro. O jogo desenha cada parte com as suas próprias glTranslatef/glRotatef,
// como fazia com as primitivas GLUT (modelagem hierárquica).
//
// Os modelos ficam em assets/modelos/ e são gerados por ferramentas/gera_modelos.py
// (também abrem no Blender). Cada trecho de malha com o mesmo material vira uma display list,
// enviada à placa de vídeo uma vez só.
#ifndef MODELO_H
#define MODELO_H

#include "gl_includes.h"

struct Modelo;   // definido em modelo.cpp

// Troca a cor de um material na hora de desenhar (por exemplo, a roupa de cada perseguidor
// ou a cabeça vermelha ao perseguir), sem precisar de outro arquivo.
struct TrocaCor {
    const char *material;   // nome do material no .mtl
    const GLfloat *cor;     // RGBA
};

// Lê assets/modelos/<arquivo> (procura também em ../ e ../../, para rodar de dentro de src/ ou de
// uma pasta de build). Precisa da janela GLUT já criada, por causa das display lists.
// Retorna NULL se não achar o arquivo; quem chama pode cair de volta nas primitivas GLUT.
Modelo *carregaModelo(const char *arquivo);

// Desenha a parte "objeto" do modelo na matriz atual, com as cores do .mtl (ou as trocadas).
// Retorna falso se o modelo for NULL ou não tiver esse objeto.
bool desenhaObjeto(const Modelo *modelo, const char *objeto,
                   const TrocaCor *trocas = NULL, int quantTrocas = 0);

#endif
