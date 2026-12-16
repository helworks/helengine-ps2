# Orçamentos do EE e de transferências ao GS

Antes de compilar, aplique `python -B tools/harness/tuning/clocks/apply.py PATH_PCSX2`
a uma cópia isolada do PCSX2 `fd9d310ccbb6b8b62c976da8886a3c8fd3a10ff3`
preparada pelo EmuCap. O instalador verifica as âncoras antes de escrever
e recusa uma segunda instalação.

Inicie um processo novo por ensaio, sem restaurar estados. Defina
`HELWORKS_PS2_CPU` e `HELWORKS_PS2_GPU` como inteiros decimais entre
100 e 8000, sem sinal, espaços ou zeros iniciais. Uma variável ausente
vale 100. Sem ambas, permanecem as configurações nativas, sem telemetria.
Um valor inválido encerra o processo com erro e fase `invalid`.

## O que muda

* **EE** — Todo perfil ativo, inclusive 100/100, seleciona o intérprete
  e neutraliza EECycleRate na configuração em memória. Use 100/100 como
  referência. Em `intUpdateCPUCycles`, o custo original de cada bloco
  inclui o mínimo nativo de um ciclo. O intérprete conserva o resto da
  divisão entre blocos. O custo acumulado é `floor(base × 100 / CPU)`.
  Assim, 80 blocos de um ciclo podem gastar juntos apenas um ciclo a 8000%.
  Saltos de espera e outras atualizações externas do contador continuam
  nativos. O intérprete pode aumentar muito o tempo de execução no host.
* **GS** — O PCSX2 modela o prazo de entrega via GIF. Para leituras do FIFO,
  GIFchain e MFIFO, `GifDMAInt` compara `ceil(base × 100 / GPU)` com o
  evento pendente. A amostra inclui somente prazos positivos encaminhados
  a `CPU_INT`. Repetições de espera com prazo fixo permanecem intactas.
  A rotina nativa pode executar imediatamente pedidos abaixo de quatro
  ciclos ou substituir o prazo por oito com EETimingHack. O percentual
  controla esse orçamento de transferência, sem escalar a rasterização,
  a frequência de vídeo ou o limitador de velocidade do EmuCap.

## Evidência

Cada linha em stderr com prefixo `HELWORKS_PS2_CLOCKS ` contém JSON.
`cpu` e `gpu` identificam o perfil. Os vetores `ee` e `gs` mostram, nessa
ordem, quantidade, custo base e custo ajustado em ciclos. A fase `config`
indica seleção da implementação da CPU. As fases `ee` e `gs` publicam
quando a contagem do domínio alcança uma potência de dois. Use a última
amostra acumulada. Pode haver trabalho posterior sem nova publicação.
Confira atividade nos dois domínios e redução do custo do domínio acelerado.
O ganho efetivo de desempenho requer medição separada.

## Teste sintético

Nesta pasta, com TMPDIR apontando para uma reserva própria do Sweet Storage,
execute em Bash

```sh
g++ -std=c++20 -O2 -Wall -Wextra -Werror -pedantic -fno-exceptions \
  test_clocks.cpp -o "$TMPDIR/test_clocks"
"$TMPDIR/test_clocks"
for p in 100 101 800 7999 8000; do
  HELWORKS_PS2_CPU=$p HELWORKS_PS2_GPU=$p "$TMPDIR/test_clocks" || exit 1
done
```

O teste percorre as 7.901 entradas válidas do parser e verifica, no perfil
ativo, progresso em blocos curtos, arredondamento e custos extremos.
