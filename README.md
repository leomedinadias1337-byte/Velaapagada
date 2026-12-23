# SETE FRAGMENTOS — jogo 3D de terror em C

**Gênero:** survival horror em primeira pessoa  
**Direção visual:** low-poly / PS1  
**Código:** C99, renderizador 3D por software  
**Build local:** Linux/X11  
**Port planejado:** Xbox 360 homebrew via libXenon

> Este é um vertical slice jogável com começo, objetivo e final, criado como base de produção/port. Não é um lançamento comercial final. A build desktop foi compilada e testada. O ELF do Xbox 360 ainda não foi produzido nem validado: este ambiente não tem `DEVKITXENON`/`xenon-gcc` nem um console para testar.

## O que já está no jogo

- Menu inicial, introdução dirigindo, acidente e saída do carro.
- Cabana 3D com sala, cozinha, quarto e banheiro, móveis, portas e divisórias com colisões.
- Porta externa interativa, diário com a pista central e acontecimentos sobrenaturais temporizados: porta batendo, interferência de rádio, apagões rápidos e primeira aparição.
- Floresta procedural com relevo irregular, trilhas curvas, riacho, lago, clareiras, árvores low-poly e pontos de interesse.
- Sete fragmentos físicos de um mapa antigo, distribuídos em locais externos diferentes: acampamento, ponte, torre, pedreira, lago, posto florestal e área de corte.
- Mapa incompleto que revela trechos de rota conforme cada pedaço é recuperado; a rota de saída só aparece completa com os sete.
- Slender com estados de observação/perseguição, aproximação, teleporte fora do campo de visão, tempo breve de revelação e derrota por proximidade.
- Lanterna com carga, corrida com stamina, agachar, mapa, diário, pausa, derrota e final.
- Renderizador próprio com projeção em perspectiva, z-buffer, clipping de plano próximo, iluminação facetada, cone de lanterna e neblina por distância.
- Plataforma desktop X11 e backend Xenon separado do núcleo do jogo.

O terreno atual ocupa aproximadamente **274 × 309 unidades de mundo**. São unidades internas do jogo, não uma medição geográfica certificada. A escala e o conteúdo podem ser ampliados nas próximas versões.

## Controles — PC

| Tecla | Ação |
|---|---|
| W / S | Caminhar para frente/trás; acelerar/frear no carro |
| A / D | Strafe; virar o carro |
| Mouse / setas | Olhar; setas também viram no carro |
| E | Interagir, abrir a porta, ler a pista e coletar fragmentos |
| F | Ligar/desligar lanterna |
| Shift | Correr |
| Ctrl | Agachar |
| M | Abrir/fechar mapa |
| J | Abrir/fechar diário |
| Esc | Pausar/retornar |
| Enter | Selecionar no menu / reiniciar após derrota |

## Controles — Xbox 360 planejados

| Controle | Ação |
|---|---|
| Analógico esquerdo | Movimento/strafe e direção do carro |
| Analógico direito | Câmera |
| A | Interagir/coletar/selecionar |
| B | Agachar/cancelar |
| X | Lanterna |
| Y | Mapa |
| RT | Acelerar/correr |
| LT | Frear |
| Start | Pausa |
| Back | Diário |
| D-pad | Navegação auxiliar |

## Build desktop

Dependências: GCC ou Clang, `make`, X11 headers e biblioteca X11.

```sh
make
make test
make sanitize
make snapshot
./build/sete_fragmentos
```

Comandos de verificação sem abrir janela:

```sh
./build/sete_fragmentos --self-test
./build/sete_fragmentos --snapshot build/cabin.ppm
./build/sete_fragmentos --snapshot-forest build/forest.ppm
```

`make snapshot` gera uma imagem PPM da cabana. A resolução interna é 320×200, ampliada por nearest-neighbor no backend desktop para preservar o aspecto retrô. O projeto não depende de CDN ou de arquivos baixados durante a execução.

## Build Xbox 360 / libXenon

Leia [`docs/PORT_XBOX360.md`](docs/PORT_XBOX360.md) e, principalmente, [`CLAUDE_PORTING.md`](CLAUDE_PORTING.md).

Com devkitXenon/libXenon instalado:

```sh
export DEVKITXENON=/usr/local/xenon
export PATH="$PATH:$DEVKITXENON/bin:$DEVKITXENON/usr/bin"
make xenon
```

O alvo espera gerar `build/xenon/sete_fragmentos.elf32`. O backend em `src/platform/platform_xenon.c` é uma primeira adaptação de plataforma e framebuffer, não um port certificado. É obrigatório conferir os headers da instalação, o bloco de display-info, o endereço e formato do framebuffer Xenos, a ordem de cores, cache flush, leitura dos sticks/gatilhos e desempenho em hardware antes de considerar o `.elf32` utilizável.

A referência de entrada/libXenon demonstra `xenos_init`, `console_init`, `kmem_init`, USB polling e `get_controller_data`; o exemplo usa `CROSS_COMPILE=xenon-`. Consulte os exemplos oficiais e o repositório libXenon antes de ajustar o port.

## Estrutura

```text
src/
  main.c
  engine/
    engine.h
    game.c
    world.c
    renderer.c
    font.c
  platform/
    platform.h
    platform_x11.c
    platform_xenon.c

tests/test_game.c
build/                 # executáveis, snapshots e testes gerados
docs/PORT_XBOX360.md
Makefile
Makefile.xenon
CLAUDE_PORTING.md
TEST_REPORT.md
```

## Limitações conhecidas

- Modelos, árvores, terreno, móveis e personagem são geometria procedural low-poly; ainda não há pacote final de modelos, animações ou texturas artísticas.
- Não há áudio de jogo implementado, música, vozes ou mixagem posicional.
- Não há save persistente; “Continuar” informa que ainda não existe um arquivo de salvamento.
- A colisão cobre o perímetro e as divisórias principais da cabana; ainda não existe colisão individual para toda árvore, rocha, tronco ou objeto decorativo.
- O renderizador é CPU/software e tem resolução interna 320×200. FPS no Xbox 360 não foi medido; 30 FPS é uma meta, não um resultado prometido.
- O backend Xenon precisa ser compilado contra uma versão concreta de libXenon e validado em framebuffer e controle reais.

## Referências técnicas do port

- [Free60Project/libxenon — toolchain e libXenon](https://github.com/Free60Project/libxenon)
- [Free60 Wiki — exemplos e API de controle](https://free60.org/Development/LibXenon/Examples/)
- [xenon-soft3d — renderer por software e framebuffer Xenos tiled 32×32](https://github.com/xecli/xenon-soft3d)
