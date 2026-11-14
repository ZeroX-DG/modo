# Modo Browser

Modo browser is a web browser that focuses on simplicity and user experience. Its core engine is powered by Ladybird browser engine.

Tabs opened from a page appear beneath that page's tab as a tree. Click a parent's
arrow to collapse or expand its descendants, or use its tab context menu. When
the tab bar has keyboard focus, Left/Right collapse or expand branches and Up/Down
select visible tabs. Selecting a hidden tab through shortcuts or the all-tabs
list reveals its ancestors.

Closing a parent keeps its children open at the next level up. Dragging a tab
within the sidebar moves its branch and makes it a root. Moving it to another
window leaves its children in the original window. Pinned parents display as
rows so their children can be collapsed. Tree relationships currently last for
the lifetime of the window; restored sessions start with a flat list.

Update Ladybird to the latest upstream `master` with `mise run sync-ladybird`.
The script backs up local Ladybird changes, fast-forwards upstream, reapplies
Modo's changes, and regenerates `patches/`. It retains the backup commit and
stash, and stops if changes conflict. Resolve any reported conflicts and stage
the resolved files in `ladybird/`, then run `./scripts/patches.sh generate`.
Review and commit the updated patches in the Modo repository.
The custom code in `src/UI/` may also need adapting to upstream API changes.

Use `mise run sync-ladybird --build` to build afterward, or run `mise run dev`
separately to build and launch the browser.

