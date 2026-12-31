# Writing CP3 documentation

Read [Networking](../docs/content/standard-library/13-network/index.md) first.
Follow **Server → Response → Sending a response** and compare the section
indexes, individual pages and nearby `meta.json` files. Use this chapter as
the model for vocabulary, scope and reading order.

## Teach the operation

- Start with what the reader wants to do. Define unfamiliar terms when they
  first appear. Name sections after tasks or concepts. Avoid labels such as
  "easy", "basic" or "advanced".
- Show a working CP3 example with the imports and setup the reader needs.
  Explain the result, then the constraints that affect it. For example,
  explain when to set a status code and what happens after sending the body.
- When behavior changes, update the owning language or library page, affected
  examples and API reference together. Check defaults, return values and
  errors against the implementation and tests.

## Organize the chapter

Extend the existing page when the reader is still doing the same task.
Give a distinct task its own page. Group related pages under a section when
they share concepts or setup. Networking groups by role first, then by topic,
then by operation.

Use the neighboring numbered filenames and title front matter. Give each
new section an `index.md` that introduces the topic and links to its parts.
List child slugs in the parent's `meta.json` under `pages` in reading order.
Follow local index conventions. Preview the sidebar, relative links and
previous/next navigation with `.\cp3dev.cmd docs dev`.

## Record optimizations

Update the relevant topic in the [optimization inventory](../docs/content/internal-engineering/06-optimization-inventory/index.md).
Describe the work saved, the proof or runtime guard that permits it, when
the ordinary path runs and which observable behavior must stay the same.
Point to the regression cases. Include measurements and conditions for any
performance figures. See the [site workflow](cp3dev-usage.md#documentation-site)
for preview and verification commands.
