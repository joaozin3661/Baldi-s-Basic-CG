#include "som.h"
#include "jogo.h"
#include "jogador.h"
#include "perseguidor.h"
#include "gato.h"
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>

static const char *nomesArquivos[SOM_QUANT] = {
    "miau.wav", "ronrono.wav", "miau_longe.wav", "passo.wav", "passo_perseguidor.wav",
    "alerta.wav", "agarra.wav", "debate.wav", "solta.wav", "coracao.wav",
    "folha.wav", "frequencia_ok.wav", "porta.wav", "porta_trancada.wav",
    "sinal.wav", "tique.wav", "vitoria.wav", "derrota.wav"
};

// Procura a pasta de sons a partir da pasta atual (o jogo pode rodar de dentro de src/ ou bin/).
static bool achaArquivo(const char *nome, char *caminho, int tamanho) {
    static const char *prefixos[] = { "", "../", "../../" };
    for (int i = 0; i < 3; i++) {
        snprintf(caminho, tamanho, "%sassets/sons/%s", prefixos[i], nome);
        FILE *f = fopen(caminho, "rb");
        if (f) { fclose(f); return true; }
    }
    return false;
}

// ================================================================ Windows: waveOut
#ifdef _WIN32
#include <windows.h>
#include <mmsystem.h>

struct Audio {
    bool carregado;
    WAVEFORMATEX formato;
    char *dados;        // amostras PCM, como estão no arquivo
    unsigned tamanho;   // em bytes
};

#define NUM_CANAIS 12   // quantos sons podem tocar ao mesmo tempo

struct Canal {
    bool aberto;
    HWAVEOUT saida;
    WAVEHDR cabecalho;
    char *buffer;       // cópia das amostras já com o volume aplicado
};

static Audio audios[SOM_QUANT];
static Canal canais[NUM_CANAIS];

static unsigned le32(const unsigned char *p) { return p[0] | (p[1] << 8) | (p[2] << 16) | ((unsigned) p[3] << 24); }
static unsigned le16(const unsigned char *p) { return p[0] | (p[1] << 8); }

// Lê um WAV PCM: percorre os blocos ("chunks") RIFF atrás de "fmt " e "data".
static bool carregaWav(const char *caminho, Audio &a) {
    FILE *f = fopen(caminho, "rb");
    if (!f) return false;
    fseek(f, 0, SEEK_END);
    long tam = ftell(f);
    fseek(f, 0, SEEK_SET);
    unsigned char *arq = (unsigned char *) malloc(tam);
    bool ok = arq && fread(arq, 1, tam, f) == (size_t) tam;
    fclose(f);
    if (!ok || tam < 12 || memcmp(arq, "RIFF", 4) != 0 || memcmp(arq + 8, "WAVE", 4) != 0) {
        free(arq);
        return false;
    }
    bool temFormato = false, temDados = false;
    long pos = 12;
    while (pos + 8 <= tam) {
        unsigned tamBloco = le32(arq + pos + 4);
        const unsigned char *bloco = arq + pos + 8;
        if (pos + 8 + (long) tamBloco > tam) tamBloco = (unsigned) (tam - pos - 8);
        if (memcmp(arq + pos, "fmt ", 4) == 0 && tamBloco >= 16) {
            memset(&a.formato, 0, sizeof(a.formato));
            a.formato.wFormatTag = (WORD) le16(bloco);
            a.formato.nChannels = (WORD) le16(bloco + 2);
            a.formato.nSamplesPerSec = le32(bloco + 4);
            a.formato.nAvgBytesPerSec = le32(bloco + 8);
            a.formato.nBlockAlign = (WORD) le16(bloco + 12);
            a.formato.wBitsPerSample = (WORD) le16(bloco + 14);
            temFormato = a.formato.wFormatTag == WAVE_FORMAT_PCM;
        } else if (memcmp(arq + pos, "data", 4) == 0) {
            a.tamanho = tamBloco;
            a.dados = (char *) malloc(tamBloco);
            memcpy(a.dados, bloco, tamBloco);
            temDados = true;
        }
        pos += 8 + tamBloco + (tamBloco & 1);   // blocos têm tamanho par
    }
    free(arq);
    a.carregado = temFormato && temDados;
    return a.carregado;
}

// Fecha um canal que já terminou de tocar, liberando-o para outro som.
static void liberaCanal(Canal &c) {
    if (!c.aberto) return;
    waveOutUnprepareHeader(c.saida, &c.cabecalho, sizeof(WAVEHDR));
    waveOutClose(c.saida);
    free(c.buffer);
    c.aberto = false;
}

static void carregaTodos() {
    for (int i = 0; i < SOM_QUANT; i++) {
        char caminho[256];
        audios[i].carregado = false;
        if (!achaArquivo(nomesArquivos[i], caminho, sizeof(caminho)) || !carregaWav(caminho, audios[i]))
            printf("Aviso: som %s nao encontrado ou nao e WAV PCM\n", nomesArquivos[i]);
    }
}

void tocaSom(Som som, float volume) {
    if (som < 0 || som >= SOM_QUANT || !audios[som].carregado || volume <= 0.01f) return;
    if (volume > 1.0f) volume = 1.0f;
    const Audio &a = audios[som];

    Canal *livre = NULL;
    for (int i = 0; i < NUM_CANAIS && !livre; i++) {
        Canal &c = canais[i];
        if (c.aberto && (c.cabecalho.dwFlags & WHDR_DONE)) liberaCanal(c);
        if (!c.aberto) livre = &c;
    }
    if (!livre) return;   // todos ocupados: este som fica de fora

    // Aplica o volume nas próprias amostras (16 bits com sinal ou 8 bits sem sinal).
    char *buf = (char *) malloc(a.tamanho);
    if (!buf) return;
    if (a.formato.wBitsPerSample == 16) {
        const short *orig = (const short *) a.dados;
        short *dest = (short *) buf;
        for (unsigned i = 0; i < a.tamanho / 2; i++) dest[i] = (short) (orig[i] * volume);
    } else {
        for (unsigned i = 0; i < a.tamanho; i++)
            buf[i] = (char) (128 + ((unsigned char) a.dados[i] - 128) * volume);
    }

    if (waveOutOpen(&livre->saida, WAVE_MAPPER, &a.formato, 0, 0, CALLBACK_NULL) != MMSYSERR_NOERROR) {
        free(buf);
        return;
    }
    memset(&livre->cabecalho, 0, sizeof(WAVEHDR));
    livre->cabecalho.lpData = buf;
    livre->cabecalho.dwBufferLength = a.tamanho;
    livre->buffer = buf;
    livre->aberto = true;
    waveOutPrepareHeader(livre->saida, &livre->cabecalho, sizeof(WAVEHDR));
    waveOutWrite(livre->saida, &livre->cabecalho, sizeof(WAVEHDR));
}

// ================================================================ Linux: paplay
#else
#include <unistd.h>
#include <signal.h>
#include <fcntl.h>

static char caminhos[SOM_QUANT][256];
static bool carregados[SOM_QUANT];

static void carregaTodos() {
    signal(SIGCHLD, SIG_IGN);   // os processos do paplay terminam sozinhos, sem virar zumbis
    for (int i = 0; i < SOM_QUANT; i++) {
        carregados[i] = achaArquivo(nomesArquivos[i], caminhos[i], sizeof(caminhos[i]));
        if (!carregados[i]) printf("Aviso: som %s nao encontrado\n", nomesArquivos[i]);
    }
    if (system("command -v paplay > /dev/null 2>&1") != 0)
        printf("Aviso: sem 'paplay', o jogo fica mudo (sudo apt install pulseaudio-utils)\n");
}

void tocaSom(Som som, float volume) {
    if (som < 0 || som >= SOM_QUANT || !carregados[som] || volume <= 0.01f) return;
    if (volume > 1.0f) volume = 1.0f;
    char argVolume[32];
    snprintf(argVolume, sizeof(argVolume), "--volume=%d", (int) (volume * 65536));
    pid_t pid = fork();
    if (pid == 0) {   // processo filho: vira o paplay, com a saída descartada
        int nulo = open("/dev/null", O_WRONLY);
        dup2(nulo, 1);
        dup2(nulo, 2);
        execlp("paplay", "paplay", argVolume, caminhos[som], (char *) NULL);
        _exit(0);
    }
}
#endif

// ================================================================ comum

void iniciaSom() {
    carregaTodos();
}

float volumePorDistancia(float distancia, float alcance) {
    if (distancia >= alcance) return 0.0f;
    float v = 1.0f - distancia / alcance;
    return v * v;   // cai rápido com a distância, como um som de verdade
}

static float sorteio() { return (float) rand() / RAND_MAX; }

// Sons que dependem do tempo, e não de um evento: ficam aqui para não espalhar relógios pelo jogo.
void atualizaSom(float dt) {
    static float ultimoX = 0.0f, ultimoZ = 0.0f;
    static float distanciaAndada = 0.0f;
    static float relogioPerseguidor = 0.0f, relogioCoracao = 0.0f, relogioMiado = 3.0f;
    static int ultimoSegundo = -1;

    if (jogo.estado != JOGO_JOGANDO) {
        ultimoX = jogador.x;
        ultimoZ = jogador.z;
        return;
    }

    // Passos do aluno: um a cada ESCALA_MAPA de caminho andado (não toca parado nem arrastado).
    float dx = jogador.x - ultimoX, dz = jogador.z - ultimoZ;
    float andou = sqrtf(dx * dx + dz * dz);
    ultimoX = jogador.x;
    ultimoZ = jogador.z;
    if (andou < 1.0f && !perseguidorAgarrouJogador()) {   // um salto grande é teletransporte
        distanciaAndada += andou;
        if (distanciaAndada > 1.1f * ESCALA_MAPA) {
            distanciaAndada = 0.0f;
            tocaSom(SOM_PASSO, 0.35f + 0.1f * sorteio());
        }
    }

    // Perseguidor mais próximo: passos pesados que ficam mais altos e rápidos quando ele corre atrás.
    float d = distanciaAoPerseguidor();
    float alcance = PERSEGUIDOR_ALCANCE_PERDE;
    relogioPerseguidor -= dt;
    if (relogioPerseguidor <= 0.0f) {
        relogioPerseguidor = jogo.perseguidorPerseguindo ? 0.32f : 0.55f;
        tocaSom(SOM_PASSO_PERSEGUIDOR, 0.8f * volumePorDistancia(d, alcance));
    }

    // Coração: só quando um perseguidor está atrás do aluno; acelera conforme ele chega perto.
    relogioCoracao -= dt;
    if (jogo.perseguidorPerseguindo && relogioCoracao <= 0.0f) {
        float perto = 1.0f - d / alcance;
        if (perto < 0.0f) perto = 0.0f;
        relogioCoracao = 0.85f - 0.5f * perto;
        tocaSom(SOM_CORACAO, 0.5f + 0.5f * perto);
    }

    // Um gato por perto mia de vez em quando: ajuda a achar o gato guia pelo som.
    relogioMiado -= dt;
    if (relogioMiado <= 0.0f) {
        relogioMiado = 4.0f + 6.0f * sorteio();
        for (int i = 0; i < NUM_GATOS; i++) {
            const Gato &g = gatos[i];
            if (g.estado == GATO_ACARICIADO) continue;
            float gx = g.x - jogador.x, gz = g.z - jogador.z;
            float v = volumePorDistancia(sqrtf(gx * gx + gz * gz), 8.0f * ESCALA_MAPA);
            if (v > 0.02f) { tocaSom(SOM_MIAU_LONGE, 0.9f * v); break; }
        }
    }

    // Relógio nos últimos 20 segundos.
    int segundo = (int) jogo.tempoRestante;
    if (segundo != ultimoSegundo) {
        if (jogo.tempoRestante < 20.0f && ultimoSegundo != -1) tocaSom(SOM_TIQUE, 0.6f);
        ultimoSegundo = segundo;
    }
}
