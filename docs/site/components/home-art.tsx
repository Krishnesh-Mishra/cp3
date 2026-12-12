import styles from '@/app/home.module.css';

export function FeatureArt({ kind }: { kind: 'layers' | 'bridge' | 'blocks' }) {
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
      {kind === 'blocks' && [[100, 68], [56, 69], [144, 69], [100, 93], [100, 40]].map(([x,y]) =>
        <use key={y + '-' + x} href={`#${block}`} x={x} y={y} />)}
    </svg>
  );
}
