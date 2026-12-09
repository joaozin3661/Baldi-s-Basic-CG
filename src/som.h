// Efeitos sonoros. Cada som é um arquivo WAV em assets/sons/ (PCM 8 ou 16 bits, mono ou estéreo,
// qualquer taxa): para trocar um som basta substituir o arquivo, sem recompilar.
// Os arquivos originais são gerados por ferramentas/gera_sons.py.
//
// Windows: waveOut (winmm). Cada som toca num canal próprio e o Windows mistura os canais,
//          então vários sons podem tocar ao mesmo tempo. Compilar com -lwinmm.
// Linux/WSL: chama o programa "paplay" (pacote pulseaudio-utils). Sem ele, o jogo fica mudo.
// Arquivo que falta é só avisado no console: o jogo roda sem aquele som.
#ifndef SOM_H
#define SOM_H

enum Som {
    SOM_MIAU,             // carinho num gato
    SOM_RONRONO,          // gato no colo
    SOM_MIAU_LONGE,       // miado de um gato por perto, de vez em quando
    SOM_PASSO,            // passo do aluno
    SOM_PASSO_PERSEGUIDOR,// passo pesado do perseguidor mais próximo
    SOM_ALERTA,           // um perseguidor viu o aluno
    SOM_AGARRA,           // o aluno foi agarrado
    SOM_DEBATE,           // cada sacudida para se soltar
    SOM_SOLTA,            // o aluno se soltou
    SOM_CORACAO,          // batida de coração com perseguidor perto
    SOM_FOLHA,            // pegou uma folha de frequência
    SOM_FREQUENCIA_OK,    // pegou a última folha: sala liberada
    SOM_PORTA,            // entrou/saiu da sala
    SOM_PORTA_TRANCADA,   // tentou abrir a porta sem a frequência
    SOM_SINAL,            // sinal da escola no começo da partida
    SOM_TIQUE,            // relógio nos últimos segundos
    SOM_VITORIA,
    SOM_DERROTA,
    SOM_QUANT
};

// Carrega os arquivos de assets/sons/. Chamar uma vez, no início.
void iniciaSom();

// Toca um som do começo; volume de 0 a 1.
void tocaSom(Som som, float volume = 1.0f);

// Volume pela distância até o aluno: 1 colado nele, 0 a partir de alcance.
float volumePorDistancia(float distancia, float alcance);

// Sons contínuos (passos, coração, relógio, miados por perto). Chamar a cada quadro.
void atualizaSom(float dt);

#endif
