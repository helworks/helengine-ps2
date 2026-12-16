# Mídia do PCSX2

Execute `python3 -B apply.py PATH_PCSX2` na cópia de compilação com o patch EmuCap já instalado. O script confere quatro arquivos antes da escrita e aceita reaplicação. Cada multiplicador é lido uma vez por processo. Aceita inteiros de 1 a 16 sem sinal nem zeros à esquerda. A ausência mantém 1 e um valor inválido produz um aviso e usa 1 nesse campo.

| Variável | Efeito |
| --- | --- |
| HELWORKS_PS2_DVD_READ | Divide os ciclos de leitura por setor e de DMA do buffer de CD/DVD, inclusive com leitura antecipada. |
| HELWORKS_PS2_DVD_SEEK | Divide o deslocamento rápido, o completo e a espera média de rotação do CD/DVD. Preserva a partida do motor e a mudança de RPM. |
| HELWORKS_PS2_DVD_CAPACITY | Em 1× vale a política original. Acima de 1× valida o tamanho de imagens reconhecidas como DVD e normaliza a posição usada nos cálculos CLV e CAV de discos grandes. |
| HELWORKS_PS2_CARD_READ | Divide a parcela de ciclos do DMA11 atribuída a READ_DATA do cartão PS2. |
| HELWORKS_PS2_CARD_WRITE | Divide a parcela do DMA11 atribuída a WRITE_DATA e ERASE_BLOCK do cartão PS2. |

Os ciclos inteiros arredondam para cima. O fastCDVD nativo ainda age sobre eventos elegíveis. O código contabiliza os comandos de cartão por bloco SIO2 e mantém a parcela dos demais dispositivos no mesmo lote. A resposta do DMA12, os acessos diretos da CPU e as operações de arquivo no host conservam os tempos originais. A imagem de cartão não é redimensionada.

O limite ampliado é o menor entre 2.298.496 setores vezes o fator e 16.580.608 setores. Esse teto conservador mantém o cabeçalho de DVD bruto em 24 bits com a base 0x30000. Os fatores 8 a 16 têm o mesmo teto. O tamanho real continua vindo do leitor da imagem. O patch rejeita DVDs maiores que o limite selecionado e não cria setores, altera volumes ISO9660 ou garante que o software convidado enderece discos ampliados.

## Verificação

Rode `python3 -B test_apply.py PATH_PCSX2` com asserções habilitadas para verificar as transformações em memória. Compile `test_media.cpp` em C++20 com asserções habilitadas no diretório fixo de build. O teste cobre os dezesseis fatores, o teto do DVD e a divisão de ciclos em lotes mistos. Seis avisos são esperados para entradas inválidas.

## Demo Disc Replay

Em WSL, use a raiz de `helengine-ps2` e uma reserva Sweet Storage válida em `HELWORKS_SWEET_TEMP`. Cada repetição substitui o seu próprio conjunto de evidências em `builds/helengine-ps2/ps2/harness/tuning/media` após a parada da sessão.

```bash
for rep in A B; do
  for speed in 1 4 16; do
    bash tools/harness/runtime/run.sh -- tools/harness/tuning/media/boot.py "$speed" "$rep" || exit 1
  done
done
python3 -B tools/harness/tuning/media/review_boot.py ../builds/helengine-ps2/ps2/harness/tuning/media
```

O ensaio varia leitura e busca juntas, mantendo EE e GPU a 100%, 32 MiB e entrada neutra. O launcher usa Xvfb isolado e áudio desativado. A presença de `HELWORKS_PS2_MEDIA_TRACE` registra até 32 amostras por operação e thread em stderr. Cada linha informa operação, ciclos originais, fator e ciclos ajustados antes do agendamento. A revisão recalcula todos os valores e confere os hashes dos arquivos, o identificador de cada lançamento e os avanços registrados.

As duas repetições no host `9ca22f2c` produziram os mesmos valores por perfil. Os três avanços de 150 quadros chegaram aos estados nativos 150, 300 e 450. Os 450 registros VSync vieram em sequência e os hashes RGB de cada ponto coincidiram entre as réplicas.

| Leitura e busca | Primeiro campo GS com desenho | Desenhos acumulados em F450 | Primeiro cálculo de leitura em ciclos IOP | Primeira busca em ciclos IOP |
| --- | --- | --- | --- | --- |
| 1× | 156 | 1.429 | 34.133 | 1.105.920 |
| 4× | 55 | 3.961 | 8.534 | 276.480 |
| 16× | 31 | 4.573 | 2.134 | 69.120 |

O primeiro desenho GS chegou 101 campos antes em 4× e 125 antes em 16×. A atividade GS pode incluir a inicialização da plataforma. A métrica não identifica quando o menu está pronto nem fornece vazão em bytes por segundo. O ensaio não separa os efeitos da leitura e da busca. O ajuste de cartão e o teto de DVD foram verificados por testes de código, sem prova de operação no convidado.
