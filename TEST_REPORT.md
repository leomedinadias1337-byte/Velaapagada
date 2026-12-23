# Relatório de build e testes — SETE FRAGMENTOS

## Ambiente desta sessão

- Compiladores desktop: GCC e Clang disponíveis no ambiente.
- Build desktop: C99, `-Wall -Wextra -Wpedantic -Werror` (GCC e Clang), após a última correção na fonte bitmap.
- Sanitizers: AddressSanitizer + UndefinedBehaviorSanitizer (GCC).
- Janela: backend X11 abriu corretamente em sessão virtual Xvfb e permaneceu em execução até o encerramento controlado pelo timeout; sem teste manual de entrada/visual interativo.
- Xbox: `DEVKITXENON` e `xenon-gcc` ausentes no ambiente.

## Resultados

| Verificação | Resultado | Observação |
|---|---|---|
| Build + `make test` com GCC (`-Werror`) | PASS | Build limpo, sem warnings; testes de campanha passaram. |
| Build + `make test` com Clang (`-Werror`) | PASS | Segunda compilação independente, sem warnings; testes de campanha passaram. |
| `make test` | PASS | Testes de progressão, condução/acidente, abertura e colisão da cabana, divisória interna, pista, sete fragmentos, saída e IA. |
| `make sanitize` | PASS | AddressSanitizer e UndefinedBehaviorSanitizer sem erros detectados nos testes. |
| `--self-test` | PASS | Teste interno da lógica de campanha. |
| `--snapshot` | PASS | Frame da cabana renderizado em PPM e PNG. |
| `--snapshot-forest` | PASS | Frame de floresta renderizado em PPM e PNG. |
| Revisão das capturas | PASS | Ajustados glifos `/` e `%` da fonte para exibir corretamente contador de fragmentos e carga da lanterna. |
| Janela desktop X11 | SMOKE TEST PASS | Inicializou sob Xvfb, ficou ativa por 3 segundos e foi encerrada pelo timeout; interação manual não validada. |
| `make xenon` | BLOQUEADO POR AMBIENTE | O alvo parou corretamente na checagem porque `DEVKITXENON` não está definido e `xenon-gcc` não está instalado. |
| Xbox 360 real | NÃO TESTADO | Nenhum ELF foi produzido nem executado no console. |

## Testes automatizados cobertos

1. Início no menu e inicialização da campanha.
2. Coleta única dos sete fragmentos e bloqueio de duplicatas/índices inválidos.
3. A introdução avança até o acidente com aceleração real.
4. O jogador sai do carro e entra no estado de exploração.
5. Não é possível recolher fragmento antes de ler a pista da cabana.
6. A parede frontal bloqueia a passagem sem abrir a porta.
7. A porta permite a entrada pelo vão correto.
8. A divisória entre sala e cozinha impede atravessar a parede, mas permite usar o vão.
9. As paredes laterais da cabana bloqueiam a saída lateral.
10. A pista habilita a missão; cada interação recolhe um dos sete fragmentos.
11. Os sete fragmentos permitem concluir na estrada de saída.
12. Eventos temporizados produzem porta batendo, interferência e primeira aparição.
13. A janela de revelação impede morte instantânea; o contato posterior com o inimigo leva à derrota.
14. O movimento mantém stamina e carga dentro dos limites.
15. A altura procedural do terreno permanece finita nos limites testados.
16. O clipping do plano próximo mantém triângulos parcialmente visíveis e descarta triângulos totalmente atrás da câmera.
17. ASan/UBSan não apontaram acesso inválido, undefined behavior ou vazamento nos testes.

## Bloqueador para o port

O código `src/platform/platform_xenon.c` e `Makefile.xenon` são o ponto de partida do port, não uma confirmação de compatibilidade. A estrutura de display-info, stride, memória de scanout, tiled index, ordem de canais e cache flush precisam ser verificados contra o fork libXenon escolhido. O primeiro teste no hardware deve ser um framebuffer de cores conhecido, antes de iniciar a campanha.
