// Minimal RIFF/WAVE reader. The file is read at its own sample rate (decodeAudioData would
// resample to the AudioContext's rate and change the 2048-sample frame length that wavetable
// files rely on). Channels are averaged to mono, as the plug-in does.

import { L } from '../ui/i18n';

export interface WavData { mono: Float32Array; sampleRate: number; channels: number; frames: number; truncated: boolean; }

/** The plug-in reads at most 64 frames x 2048 samples. */
export const MAX_WAV_SAMPLES = 64 * 2048;

export function parseWav(buf: ArrayBuffer): WavData {
  const v = new DataView(buf);
  const tag = (o: number) => String.fromCharCode(v.getUint8(o), v.getUint8(o + 1), v.getUint8(o + 2), v.getUint8(o + 3));
  if (buf.byteLength < 12 || tag(0) !== 'RIFF' || tag(8) !== 'WAVE') throw new Error(L('Bu bir WAV dosyası değil (RIFF/WAVE başlığı yok).', 'This is not a WAV file (no RIFF/WAVE header).'));

  let format = 0, channels = 0, rate = 0, bits = 0, dataOff = -1, dataLen = 0;
  for (let o = 12; o + 8 <= buf.byteLength;) {
    const id = tag(o), size = v.getUint32(o + 4, true), body = o + 8;
    if (id === 'fmt ') {
      format = v.getUint16(body, true);
      channels = v.getUint16(body + 2, true);
      rate = v.getUint32(body + 4, true);
      bits = v.getUint16(body + 14, true);
      if (format === 0xfffe && size >= 26) format = v.getUint16(body + 24, true); // WAVE_FORMAT_EXTENSIBLE: sub-format GUID
    } else if (id === 'data') {
      dataOff = body;
      dataLen = Math.min(size, buf.byteLength - body);
    }
    o = body + size + (size & 1);
  }
  if (dataOff < 0 || channels < 1) throw new Error(L('WAV dosyasında fmt veya data bölümü bulunamadı.', 'The WAV file has no fmt or data chunk.'));

  const bytes = bits / 8;
  const isFloat = format === 3;
  if (!(format === 1 || isFloat) || !(isFloat ? bits === 32 || bits === 64 : [8, 16, 24, 32].includes(bits)))
    throw new Error(L(`Desteklenmeyen WAV biçimi (format ${format}, ${bits} bit). PCM 8/16/24/32 bit veya 32/64 bit float kullanın.`,
      `Unsupported WAV format (format ${format}, ${bits} bit). Use 8/16/24/32-bit PCM or 32/64-bit float.`));

  const totalFrames = Math.floor(dataLen / (bytes * channels));
  const frames = Math.min(totalFrames, MAX_WAV_SAMPLES);
  const mono = new Float32Array(frames);
  const read = (o: number): number => {
    switch (bits) {
      case 8: return (v.getUint8(o) - 128) / 128;
      case 16: return v.getInt16(o, true) / 32768;
      case 24: { const x = v.getUint8(o) | (v.getUint8(o + 1) << 8) | (v.getInt8(o + 2) << 16); return x / 8388608; }
      case 32: return isFloat ? v.getFloat32(o, true) : v.getInt32(o, true) / 2147483648;
      default: return v.getFloat64(o, true);
    }
  };
  for (let i = 0; i < frames; i++) {
    let sum = 0;
    for (let c = 0; c < channels; c++) sum += read(dataOff + (i * channels + c) * bytes);
    const s = sum / channels;
    mono[i] = Number.isFinite(s) ? s : 0;
  }
  return { mono, sampleRate: rate, channels, frames, truncated: totalFrames > frames };
}
