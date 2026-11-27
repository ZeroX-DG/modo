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

The sidebar's profile switcher sits at the bottom of the tab bar as a horizontal
row of colored circles. Hover a circle to see its profile name. The current
profile has an outer ring; click another circle to open its profile in a separate
window. Scroll over the row when the circles do not all fit. The collapsed rail
shows the current profile's circle. The list refreshes automatically. Create a
profile by launching Ladybird with `--profile <name>`.
Custom-path and temporary profiles appear as the current profile when in use;
they are not registered for discovery in other windows.

## Working on Ladybird

`mise run setup-ladybird` checks out the upstream commit in
`ladybird-revision` and applies the numbered patches in `patches/` to the
local `modo/patches` branch. `mise run dev` runs setup before building and
launching Modo. You can build with local edits on that branch as long as the
saved series stays the same. Setup preserves local changes and unpublished
commits when switching between saved series.

Make Ladybird changes in `ladybird/` and commit them on `modo/patches`.
Use `git -C ladybird rebase -i "$(cat ladybird-revision)"` to reorder or squash
commits. Run `./scripts/patches.sh generate` from Modo to export the whole
series. Git numbers the patches in commit order, and setup applies them in
that order. Commit the exported patches along with any related Modo source
changes.

If you have an older checkout with the file-based patches applied, save the
Ladybird changes with `git -C ladybird stash push --include-untracked` before
running setup. Compare the stash with the new branch if you had additional
Ladybird edits.

## Updating Ladybird

`mise run sync-ladybird` fetches upstream `master` and rebases the saved
patches in a temporary worktree. If a conflict occurs, edit and stage the
files in the reported worktree and run the printed `git rebase --continue`
command until the rebase finishes. Then run the printed sync command to save
the result. The custom code in `src/UI/` may also need adapting to upstream
API changes.

Pass `--build` to build Modo and run the profile tests before saving the
updated series. A failed build leaves the temporary worktree available. Once
the changes are ready, review and commit `ladybird-revision` and `patches/`
together. [Profile test commands](docs/ProfileContexts.md)

