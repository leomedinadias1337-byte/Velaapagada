# Port nativo para Xbox 360 — notas de engenharia

## Arquitetura

O projeto não depende de HTML, DOM, WebGL, OpenGL, SDL ou WebGPU. O núcleo em `src/engine/` recebe um `InputState` e produz um framebuffer RGB 320×200. A plataforma fornece entrada, relógio e apresentação.

`src/platform/platform_xenon.c` é a primeira implementação de plataforma libXenon. Ela:

1. Chama a inicialização Xenos/console/USB e consulta `get_controller_data`.
2. Lê uma estrutura de display-info no endereço `0xEC806100`.
3. Tenta converter o RGB do jogo para o framebuffer Xenos em organização tiled 32×32.
4. Faz flush de cache com `memdcbst` após copiar o frame.
5. Mapeia os dois sticks, botões, gatilhos e D-pad para `InputState`.

**Estado atual:** o código acima é um scaffold de port. A estrutura de display-info, o stride, o alias/endereço de memória, o formato da palavra de pixel, o cálculo tiled e o flush usados aqui ainda não foram validados contra a versão de libXenon instalada nem em um Xbox 360. Trate esses pontos como a primeira tarefa do port, não como implementação comprovada.

## Toolchain

O README do projeto Free60 descreve a instalação do toolchain e da biblioteca, com prefixo padrão `/usr/local/xenon`, `DEVKITXENON` e os binários em `$DEVKITXENON/bin` e `$DEVKITXENON/usr/bin`.

```sh
export DEVKITXENON=/usr/local/xenon
export PATH="$PATH:$DEVKITXENON/bin:$DEVKITXENON/usr/bin"
make xenon
```

O `Makefile.xenon` procura `xenon-gcc` e `xenon-objcopy`, cria `build/xenon/sete_fragmentos.elf` e converte para `build/xenon/sete_fragmentos.elf32`. A convenção do payload e o carregamento via XeLL precisam ser conferidos para o ambiente/console usado; não é compatibilidade com dashboard retail.

## Inicialização e controle

O exemplo do Free60 demonstra os includes `<input/input.h>`, `<xenos/xenos.h>`, `<console/console.h>`, `xenos_init()`, `console_init()`, `kmem_init()`, `usb_init()`, `usb_do_poll()` e `get_controller_data(&c, 0)`. Ele também demonstra detecção de borda de botão comparando o estado atual com o anterior.

Mapeamento planejado:

- Stick esquerdo: movimento/strafe; direção do carro.
- Stick direito: câmera.
- A: interagir/selecionar.
- B: agachar/cancelar.
- X: lanterna.
- Y: mapa.
- Start: pausa.
- Back: diário.
- RT: acelerar/correr.
- LT: frear.
- D-pad: navegação auxiliar.

Confirme todos os nomes de campos e os tipos diretamente em `input/input.h` da versão usada. Calibre dead-zone e eixo Y com um pequeno teste visual antes de testar a campanha.

## Framebuffer e desempenho

O `xenon-soft3d` é uma referência pública para a abordagem de renderização por software no Xbox 360: backbuffer linear, depth buffer, conversão para tiled 32×32 e flush para scanout. Este projeto tem seu próprio rasterizador; não incorpora nem copia o código de outro repositório.

Checklist obrigatório:

1. Conferir o bloco de display-info e o modo de vídeo real da instalação.
2. Confirmar base, pitch/stride, dimensões, alinhamento e alias do framebuffer.
3. Comparar o tiled addressing e a ordem de canais com um padrão de cores de teste.
4. Confirmar que `memdcbst` cobre a faixa correta e incluir barreira de memória se o SDK exigir.
5. Testar em 480p primeiro. O backend amplia o backbuffer 320×200 para a dimensão de saída.
6. Medir tempo de frame e memória no hardware. 30 FPS é meta a validar, não resultado medido.
7. Se necessário, reduzir LOD, distância de árvores, frequência de underbrush ou subdivisão do terreno sem substituir o mundo orgânico por corredores.

## Bloqueios e limitações conhecidos

- O ambiente usado para criar o projeto não tinha `DEVKITXENON` nem `xenon-gcc`; por isso `make xenon` para na checagem de ambiente e não produz ELF.
- O smoke test da janela desktop passou em servidor virtual Xvfb (3 segundos de execução); interação manual de teclado/mouse e avaliação visual em uma sessão desktop real não foram validadas.
- O backend atual não tem áudio nem save persistente.
- `clock()` e o comportamento de frame pacing precisam ser verificados no runtime real.

## Próximas tarefas em ordem

1. Instalar/selecionar uma versão concreta de libXenon e compilar `make xenon`.
2. Resolver erros de headers/tipos contra os includes existentes, sem mudar o núcleo do jogo.
3. Fazer um programa de teste de framebuffer com barras RGB e um padrão quadriculado.
4. Validar modo de vídeo, pitch, tiled indexing, ordem de canais e flush.
5. Validar sticks, gatilhos, botões e D-pad.
6. Medir FPS, CPU e memória; ajustar renderer e LOD conforme medições.
7. Testar campanha inteira: carro, acidente, casa, pista, sete fragmentos, Slender, morte e final.
8. Só então integrar áudio e save com APIs comprovadas.
9. Atualizar esta documentação com versão de toolchain, comandos, resultados e hardware exato testado.

## Referências

- [Free60Project/libxenon — instalação do toolchain e biblioteca](https://github.com/Free60Project/libxenon)
- [Free60 Wiki — exemplos libXenon e controle](https://free60.org/Development/LibXenon/Examples/)
- [xenon-soft3d — framebuffer linear, depth buffer e tiled 32×32](https://github.com/xecli/xenon-soft3d)
