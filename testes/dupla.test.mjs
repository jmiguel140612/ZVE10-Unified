// Rodar: node --test testes/dupla.test.mjs
import assert from "node:assert/strict";
import { readFileSync } from "node:fs";
import test from "node:test";

const html = readFileSync(new URL("../ferramentas/dupla-exposicao.html", import.meta.url), "utf8");
const codigo = html.match(/<script id="nucleo">([\s\S]*?)<\/script>/)[1];
const m = new Function(codigo + "; return { criarTabela, misturar, extrairExif, inserirExif };")();
const par = (modo, a, b, { p = 0.5, e1 = 0, e2 = 0 } = {}) => m.criarTabela(modo, p, e1, e2).par[a << 8 | b];

test("misturas", () => {
  assert.equal(par("clarear", 10, 200), 200);
  assert.equal(par("escurecer", 10, 200), 10);
  assert.equal(par("multiplicar", 255, 77), 77);
  assert.equal(par("multiplicar", 0, 77), 0);
  assert.equal(par("tela", 0, 77), 77);
  assert.equal(par("tela", 255, 77), 255);
  assert.equal(par("media", 100, 200), 150);
  assert.equal(par("media", 100, 200, { p: 0.75 }), 125);
  assert.equal(par("luz", 0, 77), 77);
  assert.equal(par("luz", 255, 255), 255);
});

test("soma de luz: a mesma foto duas vezes com -1 EV volta ao original", () => {
  for (let v = 0; v < 256; v++)
    assert.ok(Math.abs(par("luz", v, v, { e1: -1, e2: -1 }) - v) <= 1, `valor ${v}`);
});

test("fora da segunda foto fica só a primeira", () => {
  const a = Uint8ClampedArray.of(100, 100, 100, 255, 100, 100, 100, 255, 100, 100, 100, 255);
  const b = Uint8ClampedArray.of(200, 200, 200, 255, 0, 0, 0, 0, 200, 200, 200, 128);
  m.misturar(a, b, m.criarTabela("clarear", 0.5, 0, 0));
  assert.deepEqual([...a], [200, 200, 200, 255, 100, 100, 100, 255, 150, 150, 150, 255]);
});

function jpegComExif(le) {
  const t = new DataView(new ArrayBuffer(80));
  const u16 = (p, v) => t.setUint16(p, v, le), u32 = (p, v) => t.setUint32(p, v, le);
  t.setUint16(0, le ? 0x4949 : 0x4d4d); u16(2, 42); u32(4, 8);
  u16(8, 2);
  u16(10, 0x0112); u16(12, 3); u32(14, 1); u16(18, 6);
  u16(22, 0x8769); u16(24, 4); u32(26, 1); u32(30, 38);
  u32(34, 70); // aponta para a miniatura
  u16(38, 2);
  u16(40, 0xa001); u16(42, 3); u32(44, 1); u16(48, 0xffff);
  u16(52, 0xa002); u16(54, 4); u32(56, 1); u32(60, 1);
  const tiff = new Uint8Array(t.buffer), n = tiff.length + 8;
  return Uint8Array.of(0xff, 0xd8, 0xff, 0xe0, 0, 4, 9, 9, 0xff, 0xe1, n >> 8, n & 255,
    0x45, 0x78, 0x69, 0x66, 0, 0, ...tiff, 0xff, 0xda, 0, 2);
}

test("EXIF copiado e corrigido", () => {
  for (const le of [true, false]) {
    const seg = m.extrairExif(jpegComExif(le), 6000, 4000);
    const t = new DataView(seg.buffer, 10);
    assert.equal(t.getUint16(18, le), 1, "posição");
    assert.equal(t.getUint32(34, le), 0, "miniatura antiga");
    assert.equal(t.getUint16(48, le), 1, "sRGB");
    assert.equal(t.getUint32(60, le), 6000, "largura");
  }
});

test("EXIF ausente ou quebrado não impede salvar", () => {
  assert.equal(m.extrairExif(new Uint8Array(0), 1, 1), null);
  assert.equal(m.extrairExif(Uint8Array.of(0xff, 0xd8, 0xff, 0xda, 0, 2), 1, 1), null);
  const ruim = jpegComExif(true);
  ruim[8 + 10 + 4] = 0xff; ruim[8 + 10 + 5] = 0xff; // início da lista fora do bloco
  assert.equal(m.extrairExif(ruim, 1, 1), null);
  const saida = Uint8Array.of(0xff, 0xd8, 0xff, 0xe0, 0, 4, 7, 7, 0xff, 0xdb);
  assert.deepEqual(m.inserirExif(saida, null), [saida]);
  const juntos = m.inserirExif(saida, Uint8Array.of(0xff, 0xe1)).flatMap(p => [...p]);
  assert.deepEqual(juntos, [0xff, 0xd8, 0xff, 0xe1, 0xff, 0xdb]);
});
