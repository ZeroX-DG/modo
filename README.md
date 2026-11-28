# Modo Browser

Modo browser is a web browser that focuses on simplicity and user experience. Its core engine is powered by Ladybird browser engine.

Tabs opened from a page appear beneath that page's tab as a tree. Click a parent's
arrow to collapse or expand its descendants, or use its tab context menu. When
the tab bar has keyboard focus, Left/Right collapse or expand branches and Up/Down
select visible tabs. Selecting a hidden tab through shortcuts or the all-tabs
list reveals its ancestors.

Closing a parent keeps its children open at the next level up. Dragging a tab
within the sidebar moves its branch and makes it a root. Moving it to another
window leaves its children in the original window. When a page in a pinned tab
opens a new tab, its destination opens in the pinned slot. Tree relationships
currently last for the lifetime of the window; restored sessions start with a
flat list.

Click an emoji at the bottom of the sidebar to switch spaces. A shaded button
marks the current space, and hovering an emoji shows its space and profile
names. Scroll over the row when the spaces do not all fit. Spaces in the same
profile share sign-ins, bookmarks, history, and settings.

Click **+** to start a space in the current profile or another existing profile
and choose its emoji. Right-click the active emoji to change it, rename the
space, or delete it. Choose **Automatic** to use Modo’s assigned emoji. Each
profile keeps a default space. Create a new profile by launching Modo with
`--profile <name>`.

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

