import styles from '@/app/home.module.css';

type Illustration = 'syntax' | 'bridge' | 'speed' | 'blocks' | 'layers' | 'chip';

export function FeatureArt({ kind }: { kind: Illustration }) {
  const block = `block-${kind}`;
  return (
    <svg className={styles.art} viewBox="0 0 200 128" aria-hidden="true" fill="none"
      stroke="currentColor" strokeLinejoin="round" strokeWidth="1.3">
      <defs>
        <g id={block}>
          <path d="M0 -22 20 -11 20 11 0 22 -20 11 -20 -11Z" fill="var(--tint)" />
          <path d="M-20 -11 0 0 20 -11M0 0V22" />
        </g>
      </defs>
      <path opacity=".23" strokeDasharray="3 4" d="M14 28 174 116M26 116 186 28M14 65 115 121M85 121 186 65" />
      {kind === 'syntax' && (
        <g transform="translate(60 62) skewY(-26)">
          <path d="M0 0 7 -7H87V53L80 60H0Z" fill="var(--tint)" />
          <path d="M0 0H80V60M80 0 87 -7M0 13H80" />
          <path d="M8 6.5h2m4 0h2m4 0h2M28 27l-10 9 10 9M52 27l10 9-10 9M44 23l-8 26" strokeWidth="2" />
        </g>
      )}
      {kind === 'layers' && [88, 68, 48].map(y => (
        <g key={y} transform={`translate(100 ${y})`}>
          <path d="M-50 0 0 -27 50 0 0 27Z" fill="var(--tint)" />
          <path d="M-50 0V5L0 32 50 5V0M0 27V32" />
        </g>
      ))}
      {kind === 'bridge' && (
        <>
          {[45, 65, 85].map(y => (
            <path key={y} d={`M36 ${y}l32 18 64 -36 32 18`} />
          ))}
          <use href={`#${block}`} x="47" y="44" />
          <use href={`#${block}`} x="153" y="88" />
          <circle cx="100" cy="65" r="4" fill="currentColor" />
        </>
      )}
      {kind === 'speed' && (
        <>
          <path d="m28 86 34 -19m-23 34 48 -26m-23 38 39 -22" strokeLinecap="round" />
          <g>
            <path d="M43 57 163 25 105 107 91 76 68 88 75 68Z" fill="var(--tint)" />
            <path d="M68 88 163 25 75 68M91 76 163 25" />
          </g>
        </>
      )}
      {kind === 'blocks' && [[100, 68], [56, 69], [144, 69], [100, 93], [100, 40]].map(([x,y]) =>
        <use key={y + '-' + x} href={`#${block}`} x={x} y={y} />)}
      {kind === 'chip' && (
        <>
          {[1, -1].map(side => (
            <g key={side} transform={`translate(100 70) scale(${side} 1)`}>
              {[0, 1, 2, 3, 4].map(i => (
                <path key={i} d={`M${10 + i * 9} ${24 - i * 5}l16 9v5M${10 + i * 9} ${-37 + i * 5}l16 -9v5`} />
              ))}
            </g>
          ))}
          <g>
            <path d="M48 56 100 27 152 56V72L100 101 48 72Z" fill="var(--tint)" />
            <path d="M48 56 100 85 152 56M100 85V101M71 56 100 40 129 56 100 72Z" />
            <circle cx="100" cy="78" r="1.4" fill="currentColor" />
          </g>
        </>
      )}
    </svg>
  );
}
