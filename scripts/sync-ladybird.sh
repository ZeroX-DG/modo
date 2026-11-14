#!/usr/bin/env bash

set -euo pipefail

script_dir="$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd)"
repo_root="$(cd -- "$script_dir/.." && pwd)"
ladybird_dir="$repo_root/ladybird"
build_after_sync=0
stash_oid=""
backup_ref=""
restore_attempted=0
restored=0

usage() {
    cat <<'EOF'
Usage: scripts/sync-ladybird.sh [--build]

Update Ladybird to origin/master, reapply Modo changes, and regenerate patches.
Keep the original commit and local changes as backups. Stop on conflicts.

  --build    Also build Ladybird after syncing (does not launch the browser)
  --help     Show this help
EOF
}

die() {
    printf 'sync-ladybird: %s\n' "$*" >&2
    exit 1
}

report_failure() {
    local status=$?
    if (( status != 0 )) && [[ -n "$backup_ref" ]]; then
        printf '\nOriginal Ladybird commit saved at %s\n' "$backup_ref" >&2
        if [[ -n "$stash_oid" ]]; then
            printf 'Modo changes remain backed up in stash %s\n' "$stash_oid" >&2
            if (( ! restore_attempted )); then
                printf 'To restore them, run: git -C ladybird stash apply %s\n' "$stash_oid" >&2
            elif (( ! restored )); then
                printf 'Resolve the reported conflicts and any untracked-file collisions, stage resolved files in ladybird, then run:\n  ./scripts/patches.sh generate\nDo not apply the stash again over the partially restored changes.\n' >&2
            fi
        fi
    fi
}

trap report_failure EXIT
trap 'exit 130' INT
trap 'exit 143' TERM

while (( $# )); do
    case "$1" in
        --build) build_after_sync=1 ;;
        --help|-h) usage; exit 0 ;;
        *) usage >&2; die "unknown argument: $1" ;;
    esac
    shift
done

[[ -d "$ladybird_dir/.git" || -f "$ladybird_dir/.git" ]] || die "Ladybird checkout not found: $ladybird_dir"
git -C "$repo_root" rev-parse --show-toplevel >/dev/null
git_dir="$(git -C "$ladybird_dir" rev-parse --absolute-git-dir)"
[[ -z "$(git -C "$ladybird_dir" ls-files --unmerged)" ]] || die "resolve existing Ladybird conflicts before syncing"
for operation in MERGE_HEAD CHERRY_PICK_HEAD REVERT_HEAD rebase-merge rebase-apply sequencer; do
    [[ ! -e "$git_dir/$operation" ]] || die "finish or abort the existing Ladybird Git operation ($operation) first"
done

# Fetch and verify the update before moving any local work into a stash.
git -C "$ladybird_dir" fetch origin
old_head="$(git -C "$ladybird_dir" rev-parse HEAD)"
new_head="$(git -C "$ladybird_dir" rev-parse refs/remotes/origin/master)"
git -C "$ladybird_dir" merge-base --is-ancestor "$old_head" "$new_head" || die "Ladybird HEAD is not an ancestor of origin/master; reconcile local commits before syncing"

shopt -s nullglob
patch_files=("$repo_root"/patches/*.patch)

# A clean checkout can have Modo's patches saved but not yet applied. Apply the
# whole set atomically at the old base so the stash can merge it onto upstream.
if [[ -z "$(git -C "$ladybird_dir" status --porcelain --untracked-files=all)" ]] && (( ${#patch_files[@]} )); then
    git -C "$ladybird_dir" apply --check -p2 -- "${patch_files[@]}"
    git -C "$ladybird_dir" apply -p2 -- "${patch_files[@]}"
fi

backup_ref="refs/modo-sync/backups/$(date -u +%Y%m%dT%H%M%SZ)-$$"
git -C "$ladybird_dir" update-ref "$backup_ref" "$old_head"

if [[ -n "$(git -C "$ladybird_dir" status --porcelain --untracked-files=all)" ]]; then
    "$script_dir/patches.sh" generate
    previous_stash="$(git -C "$ladybird_dir" rev-parse --quiet --verify refs/stash || true)"
    git -C "$ladybird_dir" stash push --include-untracked -m "Modo before upstream sync $old_head -> $new_head"
    created_stash="$(git -C "$ladybird_dir" rev-parse refs/stash)"
    [[ "$created_stash" != "$previous_stash" ]] || die "Git did not create a new backup stash"
    stash_oid="$created_stash"
    printf 'Saved Modo changes in stash %s\n' "$stash_oid"
fi

git -C "$ladybird_dir" merge --ff-only "$new_head"

if [[ -n "$stash_oid" ]]; then
    restore_attempted=1
    git -C "$ladybird_dir" stash apply "$stash_oid"
    restored=1
fi

if [[ -n "$(git -C "$ladybird_dir" status --porcelain --untracked-files=all)" ]]; then
    "$script_dir/patches.sh" generate
else
    # All of the previous patches may now be part of upstream. Their backups
    # remain in the stash, so remove obsolete patches from the saved set.
    patch_files=("$repo_root"/patches/*.patch)
    if (( ${#patch_files[@]} )); then
        rm -- "${patch_files[@]}"
    fi
    printf 'No Modo patches remain against the updated upstream.\n'
fi

printf '\nLadybird updated: %s -> %s\n' "$old_head" "$new_head"
printf 'Original commit backup: %s\n' "$backup_ref"
if [[ -n "$stash_oid" ]]; then
    printf 'Local changes backup (retained): %s\n' "$stash_oid"
fi
printf 'Review and commit the regenerated patches in the Modo repository.\n'

if (( build_after_sync )); then
    cd -- "$ladybird_dir"
    ./Meta/ladybird.py build
fi
