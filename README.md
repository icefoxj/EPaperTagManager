# Etiquetas e-paper Gicisky/Picksmart por Bluetooth LE

Aplicação de consola em C# (.NET 10, Windows) que escreve texto e imagens em etiquetas
de papel eletrónico Gicisky/Picksmart, diretamente por Bluetooth LE, com as APIs WinRT
do Windows. Não precisa de access point nem da app oficial, e não mexe no firmware das
etiquetas.

## Requisitos

- Windows 10 versão 2004 (19041) ou mais recente, com Bluetooth LE.
- SDK do .NET 10 (o `global.json` fixa o 10.0.401 e aceita versões 10.0.x mais recentes).
- Para regenerar os vetores de teste (opcional): Node.js e Python 3.

## Compilar e testar

```powershell
dotnet build
dotnet test
```

O executável fica em `src\Etiquetas.Cli\bin\Debug\net10.0-windows10.0.19041.0\etiquetas.exe`.
Também se pode correr com `dotnet run --project src/Etiquetas.Cli -- <comando>`.

Para um executável numa pasta à parte:

```powershell
dotnet publish src/Etiquetas.Cli -c Release -o publicar
```

## Comandos

| Comando | O que faz |
| --- | --- |
| `listar` | Procura etiquetas e mostra nome, endereço, RSSI, bateria e tipo. |
| `texto --linhas "L1\|!L2"` | Escreve texto. `\|` separa linhas; `!` no início põe a linha a vermelho. O tamanho da letra ajusta-se. |
| `imagem --arquivo foto.png` | Envia uma imagem, redimensionada para caber. `--dither` liga o Floyd-Steinberg. |
| `teste` | Envia um padrão para acertar a rotação e o espelho. |
| `ajuda` | Mostra todas as opções. |

Opções principais: `--nome`, `--endereco`, `--tipo`, `--resolucao`, `--espelho auto|sim|nao`,
`--inverter`, `--deslocar N`, `--previa ficheiro.png`, `--sem-enviar`, `--simular`,
`--verbose` e `--segundos N`.

## As duas etiquetas

O ficheiro `etiquetas.json` (copiado para junto do executável) já associa cada etiqueta
ao seu tipo, por isso basta o nome:

```json
"NEMR92943940": { "descricao": "Etiqueta A, 2,9\" BWR", "tipo": "0033" },
"NEMR92129491": { "descricao": "Etiqueta B, 2,1\" BWR", "tipo": "410B" }
```

### Etiqueta A (2,9", 296×128, BWR)

```powershell
etiquetas teste --nome NEMR92943940 --previa teste-A.png
etiquetas texto --nome NEMR92943940 --linhas "Olá mundo|!Promoção|3,99 €"
etiquetas imagem --nome NEMR92943940 --arquivo foto.png --dither
```

O tipo `0033` é o 2,9" BWR do catálogo do hass-ble-esl: rotação 90°, sem espelho, sem
compressão. Foi confirmado na etiqueta com o comando `teste`: TOPO legível, no canto
superior esquerdo, e moldura completa. O tipo `402B`, que equivale ao que se fez no
uploader do atc1441 (0x410B com canvas 128×296), dá a mesma imagem mas espelhada.

### Etiqueta B (2,1", 250×128 com 122 linhas visíveis, BWR)

```powershell
etiquetas teste --nome NEMR92129491 --previa teste-B.png
etiquetas texto --nome NEMR92129491 --linhas "Sala 3|!Ocupada"
```

O tipo `410B` corresponde ao modelo 0x010B do catálogo do hass-ble-esl: rotação 270° com
espelho, a mesma ordem que o gicisky-tag usa. As 6 linhas de baixo ficam fora do ecrã,
por isso o texto e as imagens usam só as 122 de cima. Foi confirmado na etiqueta com o
comando `teste`.

### Sem Bluetooth

```powershell
etiquetas teste --tipo 0033 --sem-enviar --previa teste.png
etiquetas texto --tipo 410B --simular --linhas "Olá" --verbose
```

`--sem-enviar` só gera a imagem. `--simular` envia para uma etiqueta simulada e mostra a
sequência de pacotes que seria enviada.

## Acertar a orientação com o comando `teste`

O padrão de teste tem uma moldura no limite do canvas, réguas de 8 em 8 px (traço longo
de 32 em 32), a palavra **TOPO** no canto superior esquerdo, uma seta para cima e um
bloco vermelho no canto inferior direito. Na etiqueta B há também uma linha tracejada no
limite das 122 linhas visíveis.

1. Envie o teste e grave a prévia: `etiquetas teste --nome NEMR92943940 --previa teste-A.png`.
2. Compare a etiqueta com a prévia, com a etiqueta deitada:
   - **TOPO legível no canto superior esquerdo e bloco vermelho em baixo à direita:** está certo.
   - **TOPO escrito ao contrário (espelhado):** experimente `--espelho sim` (ou `nao`, se já
     estava ligado). Na etiqueta A, também pode usar `--tipo 402B`.
   - **Tudo de pernas para o ar:** use `--inverter`.
   - **Imagem baralhada, às riscas ou inclinada:** o tamanho ou o tipo estão errados.
     Experimente outro `--tipo` ou `--resolucao`.
   - **Um lado da moldura não aparece:** essas linhas estão fora do ecrã. Conte os traços
     da régua e corrija com `--deslocar N` (positivo desce, negativo sobe).
3. Quando estiver certo, guarde as opções no `etiquetas.json`, por exemplo
   `"espelho": true`, para não as repetir.

## Se a etiqueta não atualizar

A etiqueta guarda a imagem, responde `05 08` e só atualiza o ecrã quando a ligação
Bluetooth fecha. No Windows a ligação só fecha quando nenhum programa tem objetos dessa
etiqueta. Se outro programa já esteve ligado a ela, por exemplo o uploader do atc1441
aberto no Chrome, o Windows mantém a ligação aberta depois do envio:

- a aplicação avisa no fim do envio ("o Windows ainda tem a ligação à etiqueta aberta");
- enquanto a ligação estiver aberta, a etiqueta não se anuncia e a aplicação diz porquê.

Feche esse programa, ou desligue e volte a ligar o Bluetooth do Windows. A etiqueta
atualiza logo que a ligação fecha (numa BWR o ecrã pisca durante 15 a 30 s).

Depois de atualizar, a etiqueta pode demorar a voltar a anunciar-se. Se não aparecer em
`listar`, tire e volte a pôr a pilha: ao arrancar anuncia-se como "PICKSMART".

## Como funciona

O protocolo foi confirmado em quatro fontes, clonadas em `referencias/` (que não faz
parte do repositório):

```powershell
git clone --depth 1 https://github.com/atc1441/atc1441.github.io.git referencias/atc1441
git clone --depth 1 https://github.com/fpoli/gicisky-tag.git referencias/gicisky-tag
git clone --depth 1 https://github.com/eigger/hass-ble-esl.git referencias/hass-ble-esl
git clone --depth 1 --filter=blob:none --sparse https://github.com/OpenEPaperLink/OpenEPaperLink.git referencias/openepaperlink
```

Resumo:

1. Serviço FEF0. A FEF1 recebe os comandos e notifica as respostas; a FEF2 recebe a imagem.
2. `01` → a etiqueta responde `01 F4 00` (mensagens de 244 bytes, ou seja, partes de 240).
   A aplicação espera 0,2 s depois de ativar as notificações e tenta o `01` até 3 vezes.
3. `02` + tamanho (uint32 LE) + `00 00 00` → `02 00`.
4. `03` → a etiqueta pede `05 00` + número da parte; cada parte vai na FEF2 como número
   (uint32 LE) + até 240 bytes. Se a etiqueta pedir a mesma parte, reenvia-se; ao 6.º
   pedido seguido desiste-se.
5. `05 08` = fim; outro `05 xx` = erro.
6. A etiqueta só atualiza o ecrã quando a ligação Bluetooth fecha (confirmado na etiqueta A).
   No fim de cada envio, a aplicação espera até 18 s e confirma que o Windows fechou a ligação.
   Lê o estado poucas vezes, porque cada leitura cria uma referência à etiqueta e o Windows
   só fecha a ligação quando passa algum tempo sem nenhuma.

A imagem é desenhada deitada, reduzida a preto, branco e vermelho, rodada e espelhada
conforme o perfil, e codificada linha a linha com o bit mais significativo primeiro:
uma camada branca (1 = branco) seguida de uma camada vermelha (1 = vermelho).

A organização do código:

- `src/Etiquetas.Core`: imagem, perfis, codificação, protocolo, etiqueta simulada e anúncio.
  Não depende do Windows.
- `src/Etiquetas.Cli`: linha de comando, Bluetooth WinRT e desenho com System.Drawing.
- `tests/Etiquetas.Tests`: testes xUnit e vetores de referência.
- `tools/vetores`: scripts que geram os vetores com o código original das fontes.

## Testes e vetores de referência

Os ficheiros de `tests/Etiquetas.Tests/Vetores` foram gerados pelo código original:
o `getPixelData` e o `decodeTypes` do atc1441, corridos em Node, e o `encode_image` do
hass-ble-esl e do gicisky-tag, corridos em Python. Os testes comparam o codificador byte
a byte com esses ficheiros. Para os regenerar (com as fontes em `referencias/`):

```powershell
node tools/vetores/gerar-atc1441.mjs
python -m venv tools/vetores/.venv
tools/vetores/.venv/Scripts/python.exe -m pip install -r tools/vetores/requirements.txt
tools/vetores/.venv/Scripts/python.exe -I tools/vetores/gerar-referencias.py
```

## Divergências entre as fontes e o que se decidiu

1. Camada vermelha no formato comprimido: o atc1441 lê para lá do fim da camada preta e
   envia zeros, por isso nunca mostra vermelho. Aqui usa-se a camada vermelha certa.
2. Tamanho no cabeçalho comprimido: o atc1441, o hass-ble-esl e o OpenEPaperLink incluem
   os 4 bytes do cabeçalho; o gicisky-tag não. Aqui incluem-se.
3. Comando 02: 8 bytes (atc1441, hass-ble-esl), 6 (OpenEPaperLink) ou 5 (gicisky-tag).
   Aqui usam-se 8, como o atc1441.
4. Tipo de escrita: com resposta se a característica o permitir, senão sem resposta.
5. Espelho: o atc1441 decide pelo tipo de ecrã, o OpenEPaperLink pelo bit 0x100 e o
   hass-ble-esl por modelo. Aqui usa-se o catálogo do hass-ble-esl e, para tipos que não
   estão no catálogo, o `decodeTypes` do atc1441.
6. Bit 0x4000 (compressão): o hass-ble-esl ignora-o e decide o formato por modelo. O
   2,9" BWR vai sem compressão, o que bate certo com o que se viu na etiqueta A.
7. Tabela de resoluções: os índices 0, 5 e 9 diferem entre o atc1441 e o OpenEPaperLink;
   segue-se o atc1441.
8. Tamanho da parte: usa-se o valor que a etiqueta indica menos 4, com aviso se não der 240.
9. Reenvio: envia-se a parte que a etiqueta pede, como o gicisky-tag e o hass-ble-esl.
10. Primeiro `01` perdido: espera e até 3 tentativas, como o hass-ble-esl.
11. Linhas visíveis do 2,1": 122 de 128 (gicisky-tag).
12. Divisão em linhas no formato comprimido: o atc1441 e o hass-ble-esl dividem por
    "largura do canvas" linhas de "altura ÷ 8" bytes; o gicisky-tag e o OpenEPaperLink
    fazem uma linha por cada linha do canvas. O total de dados é igual, mas o número de
    cabeçalhos muda. Aqui segue-se o atc1441 e o hass-ble-esl. Nenhuma das duas etiquetas
    usa este formato.

## Limitações conhecidas

- As duas etiquetas estão testadas com o comando `teste`: envio sem reenvios (40 partes
  na A, 34 na B), atualização do ecrã quando a ligação fecha, e orientação certa com os
  tipos `0033` (A) e `410B` (B). Os comandos `texto` e `imagem` só foram testados sem
  enviar (prévias e etiqueta simulada).
- A verificação do fim da ligação (pausas de 4, 6 e 8 s) ainda não foi experimentada
  numa etiqueta; a versão anterior, que lia o estado de meio em meio segundo, impedia o
  Windows de fechar a ligação enquanto a aplicação corria.
- As etiquetas não anunciam o tipo (não se viram dados de fabricante na nRF Connect),
  por isso o tipo vem do `etiquetas.json` ou de `--tipo`.
- O Windows só liga a etiquetas não emparelhadas que viu numa procura recente; por isso
  cada envio começa com uma procura (até `--segundos`, 8 s por omissão).
- É preciso um MTU de pelo menos 247; se o Windows negociar menos, a aplicação para com
  uma mensagem de erro.
- Não suporta etiquetas de 4 cores (BWRY), a compressão QuickLZ verdadeira (7,5" e
  10,2") nem o TFT de 2,1".
- O amarelo das etiquetas BWY usaria a segunda camada, mas não foi testado.
- Os comandos 04 (cancelar), 40 (configurações) e 19 (mudar endereço) não estão
  implementados de propósito, para não alterar as etiquetas.

## Ordem para digitar os ficheiros

Do que não depende de nada para o que depende de tudo. Os `.csproj` de origem foram
criados com `dotnet new` e depois ajustados.

1. `src/Etiquetas.Core/Imaging/RgbaImage.cs`
2. `src/Etiquetas.Core/Imaging/ImageTransforms.cs`
3. `src/Etiquetas.Core/Imaging/BwrQuantizer.cs`
4. `src/Etiquetas.Core/Encoding/TagProfile.cs`
5. `src/Etiquetas.Core/Encoding/TypeDecoder.cs`
6. `src/Etiquetas.Core/Encoding/ProfileCatalog.cs`
7. `src/Etiquetas.Core/Encoding/ImageEncoder.cs`
8. `src/Etiquetas.Core/Protocol/ITagTransport.cs`
9. `src/Etiquetas.Core/Protocol/Packets.cs`
10. `src/Etiquetas.Core/Protocol/ImageUploader.cs`
11. `src/Etiquetas.Core/Protocol/SimulatedTag.cs`
12. `src/Etiquetas.Core/Advertising/TagAdvertisement.cs`
13. `tests/Etiquetas.Tests/Etiquetas.Tests.csproj` e a pasta `Vetores` (copiada ou regenerada)
14. `tests/Etiquetas.Tests/GoldenFiles.cs`
15. `tests/Etiquetas.Tests/ImageTransformsTests.cs`
16. `tests/Etiquetas.Tests/TypeDecoderTests.cs`
17. `tests/Etiquetas.Tests/AdvertisementTests.cs`
18. `tests/Etiquetas.Tests/Atc1441EncoderTests.cs`
19. `tests/Etiquetas.Tests/ReferenceEncoderTests.cs`
20. `tests/Etiquetas.Tests/ImageUploaderTests.cs`
21. `src/Etiquetas.Cli/Etiquetas.Cli.csproj`
22. `src/Etiquetas.Cli/etiquetas.json`
23. `src/Etiquetas.Cli/Config/TagSettings.cs`
24. `src/Etiquetas.Cli/Cli/Options.cs`
25. `src/Etiquetas.Cli/Rendering/LandscapeRenderer.cs`
26. `src/Etiquetas.Cli/Bluetooth/WinRtTagTransport.cs`
27. `src/Etiquetas.Cli/Bluetooth/TagScanner.cs`
28. `src/Etiquetas.Cli/Cli/CommandRunner.cs`
29. `src/Etiquetas.Cli/Program.cs`
30. Opcional: `tools/vetores/gerar-atc1441.mjs`, `gerar-referencias.py` e `requirements.txt`

Com os passos 1 a 20 já se pode correr `dotnet test` e ver o Core a funcionar antes de
haver Bluetooth.
