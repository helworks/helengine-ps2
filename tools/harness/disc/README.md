# ISO do PS2 para iterações de código

O player carrega `VIDMODE.BIN` e os arquivos de cena por `cdrom0:`. Para reproduzir o caminho do jogo completo, use a ISO. O ELF da mesma compilação continua disponível para símbolos e inspeção.

Prepare as variantes A e B antes da primeira prévia. Todos os caminhos de artefatos abaixo são relativos a `builds/helengine-ps2/ps2/harness`.

Para gerar a base offline após compilar `iteration/native/00/helengine_ps2.elf`, execute `python -B offline.py`. O script confere os arquivos de A e B com o mapeamento de nomes de cada `runtime_ps2_asset_path_manifest.cpp`, exige conteúdo idêntico, inclui o ELF de A e invoca o xorriso do SDK local sem rede. A pasta `iteration/disc/model` deve ser nova. A base é gravada nessa pasta com a respectiva árvore `disc/`.

Ao importar o módulo, a base offline tem prioridade. Na ausência dela, o modelo é `pair/A/package/game.iso` com a árvore `disc/` da CLI. Mudanças em assets, caminhos ou modo de vídeo exigem um novo preparo.

A partir desta pasta, use Python 3 com o caminho do ELF e uma pasta de saída já existente sem `game.iso`. Para o teste, forneça a imagem original e o caminho absoluto reservado pelo Sweet Storage.

```powershell
python -B test_disc.py $isoOriginal $env:HELWORKS_SWEET_TEMP
python -B package.py $elf $pasta
```

A chamada `preview(elf, folder)` recebe objetos `Path` e retorna o caminho de `game.iso`. A primeira chamada valida a estrutura ISO 9660 usada pelo builder, o arquivo `SYSTEM.CNF`, o registro de vídeo e cada arquivo do modelo contra a árvore de disco. A cópia em memória é reutilizada enquanto a data de modificação da ISO permanecer igual.

A prévia grava o ELF inteiro e confere o resultado. Se o arquivo não couber nos setores originais, a função reserva novos setores no fim do volume, limpa o espaço anterior e atualiza o descritor e o registro de diretório nas duas ordens de bytes. Os arquivos de conteúdo mantêm seus endereços.

`verify(image, elf)` relê a árvore do disco resultante e compara o executável e todos os arquivos com suas fontes. A linha de comando também executa essa verificação e imprime os hashes SHA-256. O teste exercita arquivos de mesmo tamanho, menores, maiores e corrompidos. Essas verificações não executam o jogo.
