import { Funnel, Sigma } from 'lucide-react';
import { Cp3Logo } from './cp3-logo';
import styles from '@/app/home.module.css';

function StackPlate({ y }: { y: number }) {
  return (
    <g transform={`translate(0 ${y})`}>
      <path d="M-68 0 0 35 68 0V9L0 44-68 9Z" fill="var(--shade)" />
      <path d="M-68 0 0 35V44L-68 9Z" fill="var(--tint)" />
      <path d="M-68 0 0-35 68 0 0 35Z" fill="var(--surface)" />
      <path d="M-58 9l13 7M47 15l3-1.5m4-2 3-1.5" />
    </g>
  );
}

export function EscapeArt() {
  return (
    <>
      <g transform="translate(160 0)">
        <StackPlate y={108} />
        <StackPlate y={94} />
        <StackPlate y={80} />
        <path d="M-29 80 0 65 29 80 0 95Z" fill="var(--tint)" />
        <path d="M-29 50V80M0 65V95M29 50V80" strokeDasharray="2 4" />
      </g>
      <g className={styles.lift}>
        <path d="M131 27 160 12 189 27V55L160 70 131 55Z" fill="var(--gold)" />
        <path d="M131 27 160 42V70L131 55Z" fill="var(--shade)" />
        <path d="M131 27 160 12 189 27 160 42Z" fill="var(--tint)" />
        <text transform="translate(146 54) skewY(27)">x</text>
        <text transform="translate(174 54) skewY(-27)">y</text>
        <path d="M193 35h17l10-10h14" />
        <circle cx="193" cy="35" r="2" fill="currentColor" />
        <text x="258" y="29">Point</text>
      </g>
      <path d="M110 127H83l-13 13H57" />
      <circle cx="110" cy="127" r="2" fill="currentColor" />
      <text x="35" y="144">stack</text>
    </>
  );
}

export function VectorArt() {
  return (
    <g transform="translate(78 51) skewY(-12)">
      <path d="M0 0V80M40 0V80M80 0V80M120 0V80M160 0V80" strokeDasharray="2 4" opacity=".5" />
      <path d="M-24 53h12m-6-6v12m-6 32h12m-12 5h12" strokeWidth="1.8" />
      {[[1, 2, 3, 4], [5, 6, 7, 8], [6, 8, 10, 12]].map((row, i) => (
        <g key={i} className={i === 0 ? styles.lift : undefined} transform={`translate(0 ${40 * i})`}>
          <path d="M0 0 10-6H170V20L160 26H0Z" fill="var(--shade)" />
          <path d="M0 0 10-6H170L160 0Z" fill="var(--tint)" />
          <path d="M0 0H160V26H0Z" fill={i === 2 ? 'var(--gold)' : 'var(--surface)'} />
          {row.map((value, lane) => (
            <g key={lane} transform={`translate(${40 * lane} 0)`}>
              <path d="M40 26V0L50-6" />
              <text x="20" y="18" className={styles.lane}>{value}</text>
            </g>
          ))}
        </g>
      ))}
    </g>
  );
}

const libraries = [
  ['libuv', 'OpenSSL'],
  ['simdjson', 'libsodium'],
  ['Glaze', 'xxHash'],
  ['Dragonbox', 'oneTBB'],
];

export const runtimeDiagramLabel = libraries.flat().join(', ');

export function RuntimeArt() {
  return (
    <>
      {libraries.map(([left, right], i) => (
        <g key={left} transform={`translate(0 ${36 + i * 32})`}>
          <text x="76" y="4" textAnchor="end">{left}</text>
          <text x="244" y="4" textAnchor="start">{right}</text>
        </g>
      ))}
      {[1, -1].map(side => (
        <g key={side} transform={`translate(160 84) scale(${side} 1)`}>
          <path d="M41-24h11l24-24M41-8h17l8-8h10M41 8h17l8 8h10M41 24h11l24 24" />
          {[-48, -16, 16, 48].map(y => <circle key={y} cx="76" cy={y} r="2.5" fill="var(--gold)" />)}
          <path d="M10-37v-13l12-12M22-37v-9l9-9M10 37v13l12 12M22 37v9l9 9" opacity=".4" />
        </g>
      ))}
      <rect x="118" y="48" width="84" height="72" rx="9" fill="var(--gold)" />
      <g className={styles.lift}>
        <rect x="118" y="44" width="84" height="71" rx="9" fill="var(--tint)" />
        <rect x="124" y="50" width="72" height="59" rx="5" fill="var(--surface)" />
        <circle cx="131" cy="57" r="1.5" fill="currentColor" />
        <svg x="134" y="72" width="52" height="17" stroke="none">
          <Cp3Logo className={styles.chipLogo} />
        </svg>
      </g>
    </>
  );
}

export function FusionArt() {
  return (
    <>
      <path d="M91 71h31m-5-5 5 5-5 5m73-5h31m-5-5 5 5-5 5" />
      <path className={styles.trace} d="M260 120v5q0 12-12 12H72q-12 0-12-12v-5" strokeDasharray="4 5" />
      <path d="M55 125l5-5 5 5" />
      {['map', 'filter', 'reduce'].map((name, i) => (
        <g key={name} transform={`translate(${60 + i * 100} 0)`}>
          <g className={styles.lift}>
            <path d="M-29 44-20 37H29V83L20 90H-29Z" fill="var(--shade)" />
            <path d="M-29 44-20 37H29L20 44Z" fill="var(--tint)" />
            <path d="M-29 44H20V90H-29Z" fill={i === 2 ? 'var(--gold)' : 'var(--surface)'} />
            {i === 0 && <path d="M6 56C-9 49-1 84-15 77M-12 65H1" strokeWidth="2" />}
            {i === 1 && <Funnel x="-17" y="55" strokeWidth={1.6} />}
            {i === 2 && <Sigma x="-17" y="55" strokeWidth={1.8} />}
          </g>
          <text x="0" y="111">{name}</text>
        </g>
      ))}
    </>
  );
}

export function EventLoopArt() {
  return (
    <>
      <ellipse cx="160" cy="85" rx="98" ry="48" strokeDasharray="3 5" opacity=".55" />
      <path d="M77 85a83 40 0 0 1 166 0 83 40 0 0 1-166 0" />
      <path d="M163 40l6 5-6 5m-6 70-6 5 6 5" />
      <path d="M120 79v13a40 17 0 0 0 80 0V79" fill="var(--shade)" />
      <ellipse cx="160" cy="79" rx="40" ry="17" fill="var(--tint)" />
      <text x="160" y="83">libuv</text>
      <g className={styles.lift}>
        <path d="M96 60V29H75" />
        <text x="67" y="33" textAnchor="end">waiting</text>
        <circle cx="96" cy="60" r="12" fill="var(--surface)" />
        <path d="M96 53v7l5 3" />
      </g>
      <g className={styles.advance}>
        <path d="M224 110v29h21" />
        <text x="253" y="143" textAnchor="start">ready</text>
        <circle cx="224" cy="110" r="12" fill="var(--gold)" />
        <path d="M219 110l4 4 7-8" strokeWidth="1.8" />
      </g>
    </>
  );
}

export function TextArt() {
  return (
    <>
      <path d="M43 39H115M205 39H277M43 58H115M205 58H277M43 98H115M205 98H277" strokeDasharray="3 4" opacity=".5" />
      <text className={styles.glyph} x="80" y="98" fill="var(--tint)">a</text>
      <g className={styles.advance}>
        <path d="M131 75h58m-8-8 8 8-8 8" strokeWidth="1.8" />
      </g>
      <text className={styles.glyph} x="240" y="98" fill="var(--gold)">A</text>
      <path d="M48 113H272V125H48Z" fill="var(--shade)" />
      <path d="M48 113h56v12H48Zm112 0h56v12h-56Z" fill="var(--gold)" stroke="none" />
      {Array.from({ length: 32 }, (_, i) => (
        <path key={i} d={`M${48 + 7 * i} 113v12`} strokeWidth=".8" />
      ))}
      <path d="M48 133v5h74m76 0h74v-5" />
      <text x="160" y="142">32 bytes</text>
    </>
  );
}

export function WorkerArt() {
  return (
    <>
      <path d="M76 81H244m-6-6 6 6-6 6" strokeDasharray="3 4" />
      {[['main', 65], ['worker', 255]].map(([label, x]) => (
        <g key={label} transform={`translate(${x} 0)`}>
          <g transform="translate(0 79) scale(.55)">
            <StackPlate y={19} />
            <StackPlate y={0} />
            <StackPlate y={-19} />
          </g>
          <text x="0" y="138">{label}</text>
        </g>
      ))}
      <g className={styles.advance}>
        <path d="M90 48h32m-21 7h21M87 62h35" />
        <g transform="translate(132 35) skewY(-12)">
          <rect x="5" y="-4" width="54" height="36" rx="3" fill="var(--gold)" />
          <rect width="54" height="36" rx="3" fill="var(--tint)" />
          <path d="M2 34 22 16M52 34 32 16M1 2 27 21 53 2" />
        </g>
      </g>
      <path d="M119 95h76m-7-6 7 6-7 6" strokeWidth="1.6" />
    </>
  );
}

export function DispatchArt() {
  return (
    <>
      <g opacity=".7">
        <path d="M52 111V72q0-21 21-21h35m104 0h35q21 0 21 21v39" strokeDasharray="3 5" />
        <rect x="108" y="18" width="104" height="66" rx="5" fill="var(--surface)" />
        <path d="M108 40h104M108 62h104M133 18v66M145 29h33m-33 22h54m-54 22h21" />
        {[29, 51, 73].map(y => <circle key={y} cx="121" cy={y} r="2" fill="currentColor" />)}
      </g>
      <text x="160" y="103">vtable</text>
      <circle cx="52" cy="119" r="8" fill="var(--tint)" />
      <circle cx="268" cy="119" r="8" fill="var(--gold)" />
      <path d="M60 119h200" strokeWidth="1.8" />
      <path className={styles.advance} d="M151 112l8 7-8 7m10-14 8 7-8 7" strokeWidth="2" />
      <text x="52" y="149">call</text>
      <text x="256" y="149">area()</text>
    </>
  );
}

export function IcebergArt() {
  return (
    <>
      <defs>
        <pattern id="submerged" width="5" height="5" patternUnits="userSpaceOnUse" patternTransform="rotate(32)">
          <path d="M0 0V5" strokeWidth="1.5" opacity=".5" />
        </pattern>
      </defs>
      <circle cx="202" cy="47" r="28" fill="var(--gold)" stroke="none" />
      <path d="M54 65h212M30 73h58m-19 8h32m140-7h42m-59 8h32M65 92h22m135 6h37m-58 20h19m-126-1h15" opacity=".6" />
      <g className={styles.lift}>
        <path d="M82 68 116 39 130 44 159 11 186 35 196 32 235 68Z" fill="var(--surface)" />
        <path d="M82 68 116 39 105 68M113 68 159 11 143 58 123 68M159 11 186 35 196 32 235 68H180Z" fill="var(--shade)" />
        <path d="M159 11 167 43 181 65M186 35 178 65M196 32 208 67M145 52l9-6 12 16" />
        <path d="M82 68 235 68 209 98 198 126 158 154 125 115 107 106Z" fill="var(--tint)" />
        <path d="M82 68 145 68 125 115 107 106ZM171 99 209 98 198 126 158 154Z" fill="var(--shade)" />
        <path d="M145 68 181 68 171 99 158 154 125 115ZM209 98 235 68H181Z" fill="url(#submerged)" />
        <path d="M107 106 145 68 171 99 125 115M158 154 209 98M171 99 235 68" />
      </g>
      <path d="M33 66H287" strokeWidth="2.5" stroke="var(--tint)" />
      <path d="M33 66H287" />
    </>
  );
}
