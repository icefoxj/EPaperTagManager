// Makes the reference vectors with the ORIGINAL code of atc1441's uploader.
//
// 1. Makes fixed test images (always the same) and writes them to testdata/vectors/input-*.rgba.
// 2. Takes the functions buf2hex, getPixelData and decodeTypes out of the HTML, unchanged.
// 3. Runs them in an isolated context (vm), with a fake "document" and canvas.
// 4. Writes the results to testdata/vectors/atc1441-*.bin and testdata/vectors/atc1441-types.json.
//
// Use (at the repository root, with the sources cloned in references/, see the README):
//   node tools/vectors/gen-atc1441.mjs

import { mkdirSync, readFileSync, writeFileSync } from 'node:fs';
import { dirname, join, resolve } from 'node:path';
import { fileURLToPath } from 'node:url';
import vm from 'node:vm';

const here = dirname(fileURLToPath(import.meta.url));
const root = resolve(here, '..', '..');
const htmlPath = join(root, 'references', 'atc1441', 'ATC_GICISKY_Paper_Image_Upload.html');
const outDir = join(root, 'testdata', 'vectors');
mkdirSync(outDir, { recursive: true });

// ---------------------------------------------------------------- test images

// Seeded pseudo-random generator (mulberry32), so the images are always the same.
function random(seed) {
  return () => {
    seed = (seed + 0x6d2b79f5) | 0;
    let t = Math.imul(seed ^ (seed >>> 15), 1 | seed);
    t = (t + Math.imul(t ^ (t >>> 7), 61 | t)) ^ t;
    return ((t ^ (t >>> 14)) >>> 0) / 4294967296;
  };
}

// Pure colours and colours right at atc1441's thresholds
// (luminance > 128 = white; R > 170 and G < 170 = red).
const edgeColors = [
  [0, 0, 0], [255, 255, 255], [255, 0, 0],
  [128, 128, 128], [129, 129, 129],
  [171, 169, 0], [170, 169, 0], [171, 170, 0],
  [255, 0, 255], [0, 0, 255], [0, 255, 0], [200, 100, 100],
];

// Image for the atc1441 tests: threshold colours and random colours.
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

// Image of pure black, white and red only (to compare with hass-ble-esl and gicisky-tag, which
// use other thresholds than atc1441).
function pureImage(width, height, seed) {
  const next = random(seed);
  const data = new Uint8ClampedArray(width * height * 4);
  for (let i = 0; i < width * height; i++) {
    data.set([...edgeColors[Math.floor(next() * 3)], 255], i * 4);
  }
  return data;
}

const inputs = {
  'input-128x296.rgba': mixedImage(128, 296, 1),
  'input-128x250.rgba': mixedImage(128, 250, 2),
  'input-296x128.rgba': pureImage(296, 128, 3),
  'input-250x128.rgba': pureImage(250, 128, 4),
  'input-250x122.rgba': pureImage(250, 122, 5),
};
for (const [name, data] of Object.entries(inputs)) {
  writeFileSync(join(outDir, name), data);
}

// ---------------------------------------------------------------- atc1441's code

function extractFunction(source, name) {
  const start = source.indexOf(`function ${name}(`);
  if (start < 0) throw new Error(`Function ${name} not found in the HTML.`);
  let depth = 0;
  for (let i = source.indexOf('{', start); i < source.length; i++) {
    if (source[i] === '{') depth++;
    if (source[i] === '}' && --depth === 0) return source.slice(start, i + 1);
  }
  throw new Error(`Function ${name} does not close.`);
}

const html = readFileSync(htmlPath, 'utf8');
const code = ['buf2hex', 'getPixelData', 'decodeTypes'].map((name) => extractFunction(html, name)).join('\n\n');

// Fake canvas: keeps the pixels and supports only what getPixelData uses, mirror included
// (translate(width, 0), then scale(-1, 1) and drawImage).
function fakeCanvas(width, height, pixels) {
  const canvas = { width, height, pixels };
  const ctx = {
    tx: 0,
    sx: 1,
    getImageData: () => ({ data: Uint8ClampedArray.from(canvas.pixels) }),
    translate(tx) { this.tx = tx; },
    scale(sx) { this.sx = sx; },
    drawImage(source) {
      if (this.sx !== -1 || this.tx !== source.width) throw new Error('Transform not supported by the fake canvas.');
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
    if (!(id in elements)) throw new Error(`The code asked for element ${id}, which the fake document lacks.`);
    return elements[id];
  },
  createElement: () => fakeCanvas(0, 0, new Uint8ClampedArray(0)),
};

// doAll() is called at the end of decodeTypes; here it does nothing.
const context = vm.createContext({ document, console: { log() {} }, doAll() {} });
vm.runInContext(code, context, { filename: 'atc1441-extracted.js' });

function decode(type) {
  elements.widthInput.value = '';
  elements.heightInput.value = '';
  for (const id of ['compressionCheckbox', 'secondColorCheckbox', 'mirrorCheckbox']) elements[id].checked = false;

  context.decodeTypes(Number('0x' + type)); // as the uploader's updateParameters does
  return {
    type,
    width: elements.widthInput.value,
    height: elements.heightInput.value,
    mirror: elements.mirrorCheckbox.checked,
    secondColor: elements.secondColorCheckbox.checked,
    compression: elements.compressionCheckbox.checked,
  };
}

// ---------------------------------------------------------------- types

const types = ['402B', '410B', '4109', '0032', '0030', '0033', '010B', '000B', '0028',
  '40A0', '0049', '004B', '0129', '012B', '0FE0', 'FFFF'];
const decoded = types.map(decode);
writeFileSync(join(outDir, 'atc1441-types.json'), JSON.stringify(decoded, null, 2) + '\n');
console.log(`atc1441-types.json: ${decoded.length} types`);

// ---------------------------------------------------------------- encoding

for (const type of ['402B', '410B', '4109', '0032', '0030']) {
  const decodedType = decode(type);
  const width = parseInt(decodedType.width, 10);
  const height = parseInt(decodedType.height, 10);
  const input = inputs[`input-${width}x${height}.rgba`];
  if (!input) throw new Error(`No input image ${width}x${height}.`);

  elements.myCanvas = fakeCanvas(width, height, input);
  context.getPixelData();
  const bytes = Buffer.from(elements.pixelData.value, 'hex');
  writeFileSync(join(outDir, `atc1441-${type}.bin`), bytes);
  console.log(`atc1441-${type}.bin: ${bytes.length} bytes (canvas ${width}x${height})`);
}
