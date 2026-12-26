# CP3 documentation

Readers switch between releases, look up signatures, and follow examples while writing code. Keep page navigation in the same place across guides, reference pages, benchmarks, and releases.

## Layout and type

Keep the version beside the CP3 mark. The first row selects the part of the site. The second row selects the section. Chapters stay in the left sidebar. Long chapter names wrap so that readers can distinguish similar entries. At narrow widths, keep the section tabs on one scrollable line and open the sidebar as a modal drawer.

Align the page title, summary, headings, and paragraphs to one edge. Use Inter for prose and navigation and JetBrains Mono for code. At the default font size, use 32/40 px for the page title, 16–17 px for prose with 1.65 line spacing, and 13–14 px for navigation. Use relative units so browser font settings apply.

## Surfaces and states

| Role | Light | Dark |
| --- | --- | --- |
| Page | #fff | #111 |
| Primary text and focus | #171717 | #f5f5f5 |
| Secondary text | #616161 | #b3b3b3 |
| Code surface | #f5f5f5 | #1d1d1d |

Keep navigation controls transparent in both themes. Use weight for the current part, an underline for the selected tab, a vertical stroke for the current page, and a checkmark for the selected version. Underline links within prose. Use GitHub light and dark syntax colors in code blocks. Keep the same palette across Next and archived Markdown. Charts can use semantic colors independently of the interface.

Use translucency and continuous corners on the header and temporary overlays where appropriate. Reserve shadows for floating surfaces. Keep the text beneath an open menu indistinct. Provide opaque surfaces when the reader requests reduced transparency or greater contrast.

## Interaction checks

- Open the version picker with the keyboard. Check arrow navigation, search, Backspace, and Escape. Keep the search field in place as the release list changes.
- Keep focus visible. When a drawer closes, return focus to its trigger. Allow the keyboard to scroll the article, wide tables, and code independently.
- Keep page changes immediate. Animate the switch thumb, disclosure arrows, and version list within their existing bounds. Respect reduced motion. Opening a menu or jumping to a heading must leave the surrounding navigation steady.
- Test both themes at 320 px, at the sidebar and contents breakpoints, and on a wide desktop. Check a released page and a Next page.

## Design references

The type scale and spacing draw on VoltAgent’s [Apple analysis](https://getdesign.md/apple/design-md). The grayscale hierarchy and compact controls draw on its [Vercel analysis](https://getdesign.md/vercel/design-md). The CP3 documentation uses plain controls and monochrome selection indicators throughout.
