'use client';

import { Card } from '@heroui/react/card';
import { Tabs } from '@heroui/react/tabs';
import { useState, type ReactNode } from 'react';

interface BenchmarkTabsProps {
  label: string;
  options: readonly string[];
  children: (selected: string) => ReactNode;
}

export function BenchmarkTabs({ label, options, children }: BenchmarkTabsProps) {
  const [selection, setSelection] = useState(options[0]);
  const selected = options.includes(selection) ? selection : options[0];
  if (selected == null) return null;
  if (options.length === 1) return children(selected);

  return (
    <Card className="not-prose">
      <Card.Content>
        <Tabs variant="secondary" align="start" selectedKey={selected}
          onSelectionChange={key => setSelection(String(key))}>
          <Tabs.ListContainer>
            <Tabs.List aria-label={label}>
              {options.map(option => (
                <Tabs.Tab key={option} id={option}>
                  {option}
                  <Tabs.Indicator />
                </Tabs.Tab>
              ))}
            </Tabs.List>
          </Tabs.ListContainer>
          {/* Keep one panel mounted so the charts can animate from their previous widths. */}
          <Tabs.Panel id={selected} className="mt-0 p-0">{children(selected)}</Tabs.Panel>
        </Tabs>
      </Card.Content>
    </Card>
  );
}
