declare module 'chart.xkcd' {
  // chart.xkcd ships no TypeScript definitions; the chart constructors used
  // in components/benchmark-charts.tsx are the documented runtime API
  // (https://timqian.com/chart.xkcd).
  const chartXkcd: {
    Bar: new (svg: Element, config: unknown) => unknown;
    Pie: new (svg: Element, config: unknown) => unknown;
    config: { positionType: Record<string, string> };
  };
  export default chartXkcd;
}
