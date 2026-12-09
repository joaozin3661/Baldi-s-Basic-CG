# Labirinto da Faculdade

Jogo 3D em primeira pessoa feito com OpenGL + GLUT (freeGLUT) em C/C++, inspirado em Baldi's Basics.
Trabalho Final da disciplina de Computação Gráfica (UFPI, Prof. Laurindo de Sousa Britto Neto).

O jogador é um aluno atrasado para a prova: precisa coletar todos os cadernos do labirinto,
fugir do perseguidor (que acelera a cada caderno) e chegar à sala de aula antes do tempo acabar
para enfrentar o Professor.

## Estrutura

- `src/` — código-fonte
- `assets/` — texturas, modelos 3D e áudio
- `docs/CONTEXTO.md` — conceito do jogo, requisitos do professor e prazos
- `docs/DECISOES.md` — decisões já tomadas, com data
- `docs/TAREFAS.md` — o que está feito, em andamento e com quem

## Como a dupla se mantém atualizada

1. Antes de começar: `git pull`.
2. Ao abrir uma sessão com o Claude, pedir: "leia a pasta `docs/` antes de qualquer coisa".
3. Ao terminar: pedir para atualizar `docs/DECISOES.md` e `docs/TAREFAS.md`, depois `git add`, `git commit` e `git push`.

## Compilação

Linux:

    g++ -o labirinto src/*.cpp -lGL -lGLU -lglut

Windows com o g++ do Falcon C++ (TDM mingw32, pacote GLUT instalado), no PowerShell dentro da pasta do projeto:

    g++ -o labirinto.exe src/*.cpp -lglut32 -lglu32 -lopengl32 -lwinmm -lgdi32
    .\labirinto.exe

Também funciona pelo próprio Falcon C++: crie um projeto Multimedia, adicione os arquivos de `src/` e aperte F9.

Windows com MSYS2 e freeGLUT: troque `-lglut32` por `-lfreeglut`.

## Som

Os efeitos ficam em `assets/sons/` (WAV) e são gerados por `python ferramentas/gera_sons.py`.
Para trocar um som, substitua o `.wav` mantendo o nome (PCM 8 ou 16 bits).

- Windows: usa a `winmm` (`-lwinmm`, já na linha acima; no Falcon, confira nas opções do linker).
- Linux/WSL: usa o programa `paplay`. Sem ele o jogo roda mudo. Para instalar: `sudo apt install pulseaudio-utils`.

## Controles

- `W` `A` `S` `D` ou setas: andar e girar
- Agarrado pelo perseguidor: apertar as teclas de andar várias vezes, rápido, para se soltar
- Mouse: olhar
- `E`: fazer carinho num gato (perto dele); cada carinho deixa o aluno mais feliz.
  O gato cinza de coleira azul, depois do carinho, sai correndo até a folha de frequência mais próxima: siga-o
- `M`: soltar ou prender o mouse
- `ESC`: sair
