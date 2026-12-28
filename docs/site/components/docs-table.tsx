'use client';

import { Table } from '@heroui/react/table';
import { Card } from '@heroui/react/card';
import type { ReactNode } from 'react';

import styles from './benchmark-case-results.module.css';

export function DocsCard({ title, subtitle, children }: { title?: string; subtitle?: string; children: ReactNode }) {
  return (
    <Card className={`${styles.root} not-prose`}>
      {(title || subtitle) && (
        <Card.Header>
          <Card.Title className="text-xs leading-4">{title}</Card.Title>
          {subtitle && <Card.Description className="text-[11px] leading-4">{subtitle}</Card.Description>}
        </Card.Header>
      )}
      <Card.Content>{children}</Card.Content>
    </Card>
  );
}

export interface DocsColumn {
  key: string;
  label: ReactNode;
}

interface DocsTableProps {
  label: string;
  singleLine?: boolean;
  columns: DocsColumn[];
  rows: { id: string; cells: ReactNode[] }[];
}

export function DocsTable({ label, columns, rows, singleLine = false }: DocsTableProps) {
  return (
    <Table className="not-prose">
      <Table.ScrollContainer>
        <Table.Content aria-label={label} className={singleLine ? 'whitespace-nowrap' : undefined}>
          <Table.Header>
            {columns.map((column, index) => (
              <Table.Column key={`column-${column.key}`} id={`column-${column.key}`}
                isRowHeader={index === 0} className="text-[10px]">
                {column.label}
              </Table.Column>
            ))}
          </Table.Header>
          <Table.Body>
            {rows.map(row => (
              <Table.Row key={`row-${row.id}`} id={`row-${row.id}`}>
                {columns.map((column, index) => (
                  <Table.Cell key={column.key} className="text-[11px]">
                    {row.cells[index]}
                  </Table.Cell>
                ))}
              </Table.Row>
            ))}
          </Table.Body>
        </Table.Content>
      </Table.ScrollContainer>
    </Table>
  );
}
