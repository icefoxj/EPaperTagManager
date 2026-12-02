// Gera os vetores de referência com o código ORIGINAL do uploader do atc1441.
//
// 1. Cria imagens de teste fixas (sempre iguais) e grava-as em Vetores/entrada-*.rgba.
// 2. Extrai as funções buf2hex, getPixelData e decodeTypes do HTML, sem lhes mexer.
// 3. Corre-as num contexto isolado (vm), com um "document" e um canvas falsos.
// 4. Grava o resultado em Vetores/atc1441-*.bin e Vetores/atc1441-tipos.json.
//
// Uso (na raiz do projeto):  node tools/vetores/gerar-atc1441.mjs

import { mkdirSync, readFileSync, writeFileSync } from 'node:fs';
import { dirname, join, resolve } from 'node:path';
import { fileURLToPath } from 'node:url';
import vm from 'node:vm';

const here = dirname(fileURLToPath(import.meta.url));
const root = resolve(here, '..', '..');
const htmlPath = join(root, 'referencias', 'atc1441', 'ATC_GICISKY_Paper_Image_Upload.html');
const outDir = join(root, 'tests', 'Etiquetas.Tests', 'Vetores');
mkdirSync(outDir, { recursive: true });

// ---------------------------------------------------------------- imagens de teste

// Gerador pseudoaleatório com semente (mulberry32), para as imagens serem sempre iguais.
function random(seed) {
  return () => {
    seed = (seed + 0x6d2b79f5) | 0;
    let t = Math.imul(seed ^ (seed >>> 15), 1 | seed);
    t = (t + Math.imul(t ^ (t >>> 7), 61 | t)) ^ t;
    return ((t ^ (t >>> 14)) >>> 0) / 4294967296;
  };
}

// Cores puras e cores mesmo em cima dos limiares do atc1441
// (luminância > 128 = branco; R > 170 e G < 170 = vermelho).
const edgeColors = [
  [0, 0, 0], [255, 255, 255], [255, 0, 0],
  [128, 128, 128], [129, 129, 129],
  [171, 169, 0], [170, 169, 0], [171, 170, 0],
  [255, 0, 255], [0, 0, 255], [0, 255, 0], [200, 100, 100],
];

// Imagem para os testes do atc1441: cores dos limiares e cores ao acaso.
function mixedImage(width, height, seed) {
  const next = random(seed);
  const data = new Uint8ClampedArray(width * height * 4);
  for (let i = 0; i < width * height; i++) {
    const color = next() < 0.8
      ? edgeColors[Math.floor(next() * edgeColors.length)]
      : [Math.floor(next() * 256), Math.floor(next() * 256), Math.floor(next() * 256)];
    data.set([...color, 255], i * 4);
  }
  return data;
}

// Imagem só com preto, branco e vermelho puros (para comparar com o hass-ble-esl e o
// gicisky-tag, que usam limiares diferentes dos do atc1441).
function pureImage(width, height, seed) {
  const next = random(seed);
  const data = new Uint8ClampedArray(width * height * 4);
  for (let i = 0; i < width * height; i++) {
    data.set([...edgeColors[Math.floor(next() * 3)], 255], i * 4);
  }
  return data;
}

const inputs = {
  'entrada-128x296.rgba': mixedImage(128, 296, 1),
  'entrada-128x250.rgba': mixedImage(128, 250, 2),
  'entrada-296x128.rgba': pureImage(296, 128, 3),
  'entrada-250x128.rgba': pureImage(250, 128, 4),
  'entrada-250x122.rgba': pureImage(250, 122, 5),
};
for (const [name, data] of Object.entries(inputs)) {
  writeFileSync(join(outDir, name), data);
}

// ---------------------------------------------------------------- código do atc1441

function extractFunction(source, name) {
  const start = source.indexOf(`function ${name}(`);
  if (start < 0) throw new Error(`Não encontrei a função ${name} no HTML.`);
  let depth = 0;
  for (let i = source.indexOf('{', start); i < source.length; i++) {
    if (source[i] === '{') depth++;
    if (source[i] === '}' && --depth === 0) return source.slice(start, i + 1);
  }
  throw new Error(`A função ${name} não fecha.`);
}

const html = readFileSync(htmlPath, 'utf8');
const code = ['buf2hex', 'getPixelData', 'decodeTypes'].map((name) => extractFunction(html, name)).join('\n\n');

// Canvas falso: guarda os pixels e suporta só o que o getPixelData usa, incluindo o
// espelho (translate(largura, 0) seguido de scale(-1, 1) e drawImage).
function fakeCanvas(width, height, pixels) {
  const canvas = { width, height, pixels };
  const ctx = {
    tx: 0,
    sx: 1,
    getImageData: () => ({ data: Uint8ClampedArray.from(canvas.pixels) }),
    translate(tx) { this.tx = tx; },
    scale(sx) { this.sx = sx; },
    drawImage(source) {
      if (this.sx !== -1 || this.tx !== source.width) throw new Error('Transformação não suportada pelo canvas falso.');
      const w = canvas.width;
      const h = canvas.height;
      canvas.pixels = new Uint8ClampedArray(w * h * 4);
      for (let y = 0; y < h; y++) {
        for (let x = 0; x < w; x++) {
          const from = (y * w + x) * 4;
          const to = (y * w + (w - 1 - x)) * 4;
          canvas.pixels.set(source.pixels.subarray(from, from + 4), to);
        }
      }
    },
  };
  canvas.getContext = () => ctx;
  return canvas;
}

const elements = {
  compressionCheckbox: { checked: false },
  secondColorCheckbox: { checked: false },
  mirrorCheckbox: { checked: false },
  ditherrin: { checked: false },
  widthInput: { value: '' },
  heightInput: { value: '' },
  pixelData: { value: '' },
  myCanvas: null,
};

const document = {
  getElementById(id) {
    if (!(id in elements)) throw new Error(`O código pediu o elemento ${id}, que o document falso não tem.`);
    return elements[id];
  },
  createElement: () => fakeCanvas(0, 0, new Uint8ClampedArray(0)),
};

// doAll() é chamada no fim do decodeTypes; aqui não faz nada.
const context = vm.createContext({ document, console: { log() {} }, doAll() {} });
vm.runInContext(code, context, { filename: 'atc1441-extraido.js' });

function decode(type) {
  elements.widthInput.value = '';
  elements.heightInput.value = '';
  for (const id of ['compressionCheckbox', 'secondColorCheckbox', 'mirrorCheckbox']) elements[id].checked = false;

  context.decodeTypes(Number('0x' + type)); // como o updateParameters do uploader
  return {
    tipo: type,
    largura: elements.widthInput.value,
    altura: elements.heightInput.value,
    espelho: elements.mirrorCheckbox.checked,
    segundaCor: elements.secondColorCheckbox.checked,
    compressao: elements.compressionCheckbox.checked,
  };
}

// ---------------------------------------------------------------- tipos

const types = ['402B', '410B', '4109', '0032', '0030', '0033', '010B', '000B', '0028',
  '40A0', '0049', '004B', '0129', '012B', '0FE0', 'FFFF'];
const decoded = types.map(decode);
writeFileSync(join(outDir, 'atc1441-tipos.json'), JSON.stringify(decoded, null, 2) + '\n');
console.log(`atc1441-tipos.json: ${decoded.length} tipos`);

// ---------------------------------------------------------------- codificação

for (const type of ['402B', '410B', '4109', '0032', '0030']) {
  const { largura, altura } = decode(type);
  const width = parseInt(largura, 10);
  const height = parseInt(altura, 10);
  const input = inputs[`entrada-${width}x${height}.rgba`];
  if (!input) throw new Error(`Não há imagem de entrada ${width}x${height}.`);

  elements.myCanvas = fakeCanvas(width, height, input);
  context.getPixelData();
  const bytes = Buffer.from(elements.pixelData.value, 'hex');
  writeFileSync(join(outDir, `atc1441-${type}.bin`), bytes);
  console.log(`atc1441-${type}.bin: ${bytes.length} bytes (canvas ${width}x${height})`);
}
