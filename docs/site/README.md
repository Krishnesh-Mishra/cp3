# CP3 documentation site

Run `./cp3dev docs install` from the repository root with Node.js 24 and a full Git checkout including tags.
Use `./cp3dev docs dev` for the local preview. The normal production command is
`./cp3dev docs build`. Set `CP3_BASE_PATH` to override the default production prefix
`/cp3`. Run `./cp3dev docs verify` after exporting with the same prefix.

## Editing and releases

Edit the repository README to change the introduction. The preparation step
parses Markdown, rewrites repository links and refreshes the checked-in
`docs/content/introduction.md` used by offline documentation. Run
`./cp3dev docs prepare-docs` to refresh it without regenerating benchmarks.

The default `/latest/docs/`, `/latest/api-reference/` and `/latest/benchmarks/`
routes follow the highest stable release in the archive. Choose **Next** in
the version picker to read the current checkout under `/next/docs/`,
`/next/api-reference/` and `/next/benchmarks/`. Next updates on each site build.
A URL starting with a release number,
such as `/v0.3.1/docs/introduction/`, reads the documentation at that revision.
The homepage and release notes are shared. The export emits small redirects for
unversioned bookmarks.

Each stable `vMAJOR.MINOR.PATCH` tag reachable from the checkout supplies a
snapshot. Two historical releases have explicit commit fallbacks in
`scripts/history.mjs`. If a tag arrives after the documentation build, rerun
the Documentation workflow on master. A shallow clone lacks the data needed
to assemble older releases.

Snapshots use the Markdown and benchmark data from the release. Release
MDX is read as data, with tabular results in place of interactive charts.
Release search matches page names and paths. Next uses full-text search and
interactive charts. The build shares identical
article bodies during preparation and exports standalone pages for direct
links. The size check covers the full output directory including navigation
payloads, search, assets and redirects.
