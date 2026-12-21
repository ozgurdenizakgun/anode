// The synth's complete control surface (every parameter of ParamSpec.h except the ones a page puts
// in its own header: voice mode, glide, bend range, voices). Shared by this page and Anode Studio.

export type ControlType = 'knob' | 'toggle' | 'select' | 'seg' | 'slider';
export type AddControl = (id: string, type: ControlType, label?: string) => HTMLElement;

export function section(title: string, cls: string, ...rows: HTMLElement[][]): HTMLElement {
  const s = document.createElement('section');
  s.className = `module ${cls}`.trim();
  const h = document.createElement('h2');
  h.lang = 'en'; // CSS uppercase with lang="tr" would turn "i" into "İ"
  h.textContent = title;
  s.append(h);
  for (const r of rows) {
    const row = document.createElement('div');
    row.className = 'row';
    row.append(...r);
    s.append(row);
  }
  return s;
}

/** `oscTools(osc)` adds page-specific elements (e.g. a WAV button) to an oscillator's first row. */
export function synthModules(add: AddControl, oscTools: (osc: 0 | 1) => HTMLElement[], thermionNote: HTMLElement): HTMLElement[] {
  const osc = (o: 0 | 1) => {
    const p = o === 0 ? 'a' : 'b';
    const s = section(`Osc ${p.toUpperCase()}`, `osc osc-${p}`,
      [add(`${p}_on`, 'toggle'), add(`${p}_table`, 'select', 'Table'), add(`${p}_warp`, 'select', 'Warp'), ...oscTools(o)],
      [add(`${p}_pos`, 'knob', 'WT Pos'), add(`${p}_warpamt`, 'knob', 'Warp'), add(`${p}_oct`, 'knob', 'Oct'), add(`${p}_semi`, 'knob', 'Semi')],
      [add(`${p}_fine`, 'knob', 'Fine'), add(`${p}_uni`, 'knob', 'Unison'), add(`${p}_detune`, 'knob', 'Detune'), add(`${p}_width`, 'knob', 'Width')],
      [add(`${p}_level`, 'knob', 'Level'), add(`${p}_pan`, 'knob', 'Pan')]);
    s.dataset.osc = String(o);
    return s;
  };
  const lfo = (n: 1 | 2) => section(`LFO ${n}`, '',
    [add(`lfo${n}_shape`, 'select', 'Shape'), add(`lfo${n}_div`, 'select', 'Div'), add(`lfo${n}_sync`, 'toggle', 'Sync'), add(`lfo${n}_retrig`, 'toggle', 'Retrig')],
    [add(`lfo${n}_rate`, 'knob', 'Rate')]);
  const slots = [1, 2, 3, 4, 5, 6].map((n) => [add(`m${n}_src`, 'select', ''), add(`m${n}_dst`, 'select', ''), add(`m${n}_amt`, 'slider', '')]);

  return [
    osc(0), osc(1),
    section('Sub / Noise', '',
      [add('sub_on', 'toggle', 'Sub'), add('sub_oct', 'select', 'Oct'), add('sub_shape', 'select', 'Shape'), add('sub_level', 'knob', 'Level')],
      [add('noise_on', 'toggle', 'Noise'), add('noise_type', 'select', 'Type'), add('noise_tone', 'knob', 'Tone'), add('noise_level', 'knob', 'Level')]),
    section('ZDF Filter', '', [add('flt_on', 'toggle'), add('flt_type', 'seg', 'Mode')],
      [add('flt_cutoff', 'knob', 'Cutoff'), add('flt_res', 'knob', 'Res'), add('flt_env', 'knob', 'Env'), add('flt_drive', 'knob', 'Drive'), add('flt_key', 'knob', 'Key')]),
    section('Amp Env', '', [add('amp_a', 'knob', 'A'), add('amp_d', 'knob', 'D'), add('amp_s', 'knob', 'S'), add('amp_r', 'knob', 'R'), add('amp_vel', 'knob', 'Vel')]),
    section('Mod Env', '', [add('menv_a', 'knob', 'A'), add('menv_d', 'knob', 'D'), add('menv_s', 'knob', 'S'), add('menv_r', 'knob', 'R')]),
    lfo(1), lfo(2),
    section('Mod Matrix', 'matrix', ...slots),
    section('Thermion', 'thermion', [add('th_on', 'toggle'), add('th_os', 'seg', 'OS'), add('th_osfilter', 'select', 'Filter')],
      [add('th_drive', 'knob', 'Drive'), add('th_tape', 'knob', 'Tape'), add('th_bias', 'knob', 'Bias'), add('th_mix', 'knob', 'Mix')], [thermionNote]),
    section('Chorus / Output', '', [add('ch_mix', 'knob', 'Mix'), add('ch_rate', 'knob', 'Rate'), add('ch_depth', 'knob', 'Depth'), add('width', 'knob', 'Width'), add('master', 'knob', 'Out')]),
  ];
}
