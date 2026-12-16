# PS2 · medições locais do Demo Disc

A matriz mede dois custos emulados. O multiplicador de CPU reduz o débito
dos blocos executados pelo interpretador EE. O multiplicador de GPU reduz
os prazos positivos de transferência DMA GIF e MFIFO encaminhados a CPU_INT.
Esses prazos não cobrem toda a rasterização do GS. As partidas usam modo
ilimitado, com instrumentação ativa. Nenhuma contagem equivale a FPS no
host e nenhuma partida é elegível para ranking.

## Execução privada

A partir de `helengine-ps2` no WSL Ubuntu-24.04, defina
`HELWORKS_SWEET_TEMP` com o caminho da sua reserva Sweet Storage privada
e verificada. Use exclusivamente o launcher. Ele separa rede, Xvfb, áudio,
arquivos da sessão e diretório de sockets. `trial.py` verifica os hashes
do host, sidecar e lock e só substitui as cópias no tmpfs descartável.
A via padrão monta o ISO de replay já verificado pelo runtime.

Exemplo de uma medição com nome novo

```sh
bash tools/harness/runtime/run.sh -- tools/harness/tuning/trial.py Example both 256
```

O coletor começa congelado antes da primeira instrução, confirma o RTC fixo,
libera a velocidade do host e mantém os botões soltos. Em cada observação
confere a geração, o quadro de `pcsx2.frame`, duas leituras RGB estáveis de
824 × 568 no recorte privado e um recibo de 32 bytes da EE. As imagens
ficam apenas em memória. O relatório retém os hashes RGB. Os bytes de EE,
logs completos e dados GIF permanecem na pasta privada de resultados.

## Verificação offline

```sh
m=../builds/helengine-ps2/ps2/harness/tuning/measurements
python3 -B tools/harness/tuning/test_review.py
python3 -B tools/harness/tuning/review.py "$m" --groups Stock32 Gpu32 --summary
python3 -B tools/harness/tuning/review.py "$m" --summary
```

Cada nome junta o perfil, a capacidade e o sufixo da partida. O argumento
de perfil usa letras minúsculas. Os sufixos em geral são A e B. Em
MaxCpu32, B e C formam a dupla até F340. O revisor verifica separadamente
a execução A até F400 e exige correspondência com a dupla em F340.
`--pilot` seleciona quadros de diagnóstico e exclui a sessão da matriz.
`--save` cria o relatório privado completo uma única vez.

O revisor exige a mesma sequência de comandos GS, os mesmos totais e
amostras de custo, leituras congeladas e hashes RGB entre as duas partidas
de um perfil. Recalcula o débito acumulado da EE com divisão inteira e
verifica os limites do arredondamento para cima por prazo GIF. As amostras
chegam em potências de dois. A última é parcial e pode anteceder o quadro
final. O revisor não soma registros cumulativos.

O corte comum de GS termina na linha VSync de F340. A validação usa
`trace/validate.py` com `partial=True` porque a parada gerenciada pode
encerrar o processo sem uma linha end. Falta de VSync, evento de perda
ou erro, comando truncado dentro do trecho e totais inconsistentes invalidam
a revisão. O SHA-256 do arquivo bruto e a quantidade de bytes posteriores
ao último VSync são preservados à parte.

Os pilotos Pilot e ProbeBoot detectaram o deslocamento de um quadro no
primeiro binário e foram rejeitados. O pacote instrumentado corrigido
incorpora a mudança de pausa frame-native-3. O verificador continua
exigindo correspondência exata entre os avanços e o quadro informado.

## Replay de 16/12/2026

As 14 duplas passaram. Cada linha foi medida em 32 e em 256 MiB.
Para o mesmo par de multiplicadores, os dois tamanhos reproduziram
as mesmas amostras de custos, contagens, hashes de comandos e RGB.
`replay-summary.json` contém esses resultados. Os totais são acumulados
desde o início de cada execução.

| EE % | GIF % | Comandos F340 | Draws F340 | Draws F400 em dupla |
|---:|---:|---:|---:|---:|
| 100 | 100 | 965 | 157 | 850 |
| 800 | 100 | 16235 | 2701 | 7765 |
| 100 | 800 | 965 | 157 | 850 |
| 800 | 800 | 16289 | 2710 | 7801 |
| 8000 | 100 | 94241 | 15703 | — |
| 100 | 8000 | 965 | 157 | 850 |
| 8000 | 8000 | 95579 | 15925 | — |

A dupla com EE a 8000% termina em F340 por custo de execução.
A única partida adicional a 8000/100 com 32 MiB chegou a F400 com
43681 draws e 262109 comandos. A comparação com a dupla vale até F340.
Com EE a 100%, a amostra de 1024 prazos GIF acumulou 230282 ciclos
de base, reduzidos a 29121 em 800% e 3515 em 8000%. A contagem de
draws permaneceu igual nos dois cortes. As capturas GS foram parciais
e não houve bytes descartados após o VSync final nas duplas.

## Sonda de RAM do Demo Disc

A sonda usa outro ISO, com manifesto e hash verificados. Use nomes inéditos
para coleta. A revisão da matriz de RAM espera Ram32A/B e Ram256A/B.

```sh
bash tools/harness/runtime/run.sh -- tools/harness/tuning/trial.py ExampleRam stock 256 --probe
python3 -B tools/harness/tuning/review.py "$m" --probe --summary
```

As quatro tentativas iniciais até F400 ainda mostravam status zero.
O piloto com 256 MiB confirmou a conclusão em F900. As duplas finais
observaram F340, F400 e F720 e leram o relatório de 64 bytes da EE em
F720. O revisor comparou os 16 campos ao manifesto e conferiu os eventos
do host. Os resultados estão em `ram-summary.json`.

* Em 32 MiB, ambos os controles marcaram status 3 na primeira submissão,
  sem escrita em memória expandida.
* Em 256 MiB, ambas as partidas marcaram status 2 na segunda submissão.
  A sonda verificou 56 palavras nas sete fatias adicionais de 32 MiB
  com zero erros e máscara 0xfe tanto na escrita quanto na leitura.
  O teste cobre esses endereços via EE. A cobertura integral dos bytes
  e o acesso por DMA seguem sem verificação.
