# P1.1 Home and New-Tab Audit

Date: 2026-12-24  
Scope: static review of the current built-in home/new-tab path.

## Current implementation

- `about:home` is rendered offline through `BuildHomeHtml` and `RenderStaticPage`.
- Tiles are derived from bookmarks first, then history, with a maximum of eight entries.
- Empty state shows four hard-coded example sites.
- The page uses a light gradient hero and a two/four-column grid.
- A custom home URL is supported through settings.

## Gaps against the SPEC

- No search/address input exists inside the home page; the user must use the native address bar.
- Shortcuts are read-only projections of bookmarks/history; there is no add, rename, remove, or reorder flow.
- No theme adaptation exists; the built-in page is always light.
- No privacy-aware empty state exists because private browsing is not implemented.
- New tab, home, and startup restore are not separately defined.
- The hero is promotional rather than task-oriented.
- Default example sites are static content, not real local data.

## Safe incremental plan

1. Keep the offline static-page renderer and local asset path.
2. Add a native home action area or a real local search/address route that reuses `NormalizeUrl` and `CommitUrlNavigation`; do not inject remote scripts.
3. Add a versioned local shortcut store with stable IDs and explicit add/rename/remove/reorder operations.
4. Separate bookmark/history suggestions from user-managed shortcuts and provide truthful empty states.
5. Apply the existing light/dark theme and localization resources without changing the engine ABI.
6. Define new-tab, home-button, custom-home, and startup behavior explicitly.
7. Add fixtures for empty/populated/corrupt shortcut data, offline rendering, localization, and privacy state once private mode exists.

## Acceptance boundary

This work can be delivered without a multi-session engine rewrite. Private-mode behavior must wait for real storage/history isolation; a visual private flag alone is not acceptable.

## Home search entry branch

`fix/p1-home-search-entry` adds an offline home-page search action that focuses and selects the native address bar through `about:search`, avoiding a second input stack on the static page. It also adds a dark color-scheme media query. Shortcut management, privacy-aware empty states, and distinct home/new-tab/startup behavior remain follow-up work.
