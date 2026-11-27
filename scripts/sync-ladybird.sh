#!/usr/bin/env bash

source "$(dirname -- "${BASH_SOURCE[0]}")/patches.sh"

usage() {
    cat <<'USAGE'
Usage: scripts/sync-ladybird.sh [--build] [--continue SYNC_DIRECTORY]

Rebase the saved Modo patches onto Ladybird's origin/master in a temporary
worktree. Update the pin and patches after a successful rebase.
  --build                     Build Modo and run the profile tests before saving
  --continue SYNC_DIRECTORY   Save a rebase after resolving its conflicts
USAGE
}

build_after_rebase=0
continue_dir=""
while (( $# )); do
    case "$1" in
        --build) build_after_rebase=1 ;;
        --continue)
            (( $# >= 2 )) || die "--continue requires a sync directory"
            continue_dir="$2"
            shift
            ;;
        --help|-h) usage; exit 0 ;;
        *) die "unknown argument: $1" ;;
    esac
    shift
done

ensure_checkout
acquire_lock
read_series
original_series="$series_key"
prepare_switch

if [[ -n "$continue_dir" ]]; then
    keep_scratch=1
    scratch_dir="$(cd -- "$continue_dir" && pwd)"
    worktree="$scratch_dir/ladybird"
    [[ -f "$scratch_dir/series-key" && -f "$scratch_dir/revision" && -f "$worktree/.git" ]] ||
        die "no pending sync in $scratch_dir"
    [[ "$(cat "$scratch_dir/series-key")" == "$original_series" ]] ||
        die "the pin or saved patches changed since this sync started"
    common_dir="$(git -C "$worktree" rev-parse --path-format=absolute --git-common-dir)"
    [[ "$common_dir" == "$(ladybird rev-parse --path-format=absolute --git-common-dir)" ]] ||
        die "this sync belongs to a different Ladybird checkout"
    new_base="$(cat "$scratch_dir/revision")"
else
    ensure_base
    ladybird fetch origin master
    new_base="$(ladybird rev-parse FETCH_HEAD)"
    if [[ "$new_base" == "$base" ]]; then
        printf 'Ladybird is already pinned to %s\n' "$base"
        apply_series
        if (( build_after_rebase )); then
            "$script_dir/test-ladybird-build.sh" "$ladybird_dir"
        fi
        exit 0
    fi

    make_scratch
    worktree="$scratch_dir/ladybird"
    replay_series "$worktree"
    printf '%s\n' "$original_series" > "$scratch_dir/series-key"
    printf '%s\n' "$new_base" > "$scratch_dir/revision"
    keep_scratch=1
    release_lock
    if ! patch_git "$worktree" rebase --no-update-refs --no-autostash --no-autosquash --onto "$new_base" "$base"; then
        printf '\nResolve the conflicts in %s, then run:\n' "$worktree" >&2
        printf '  git -C %q rebase --continue\n' "$worktree" >&2
        printf '  %q --continue %q' "$0" "$scratch_dir" >&2
        if (( build_after_rebase )); then
            printf ' --build' >&2
        fi
        printf '\n' >&2
        exit 1
    fi
fi

release_lock
require_clean "$worktree"
if [[ "$(git -C "$worktree" merge-base HEAD "$new_base")" != "$new_base" ]]; then
    die "finish rebasing the worktree onto $new_base before resuming"
fi

if (( build_after_rebase )); then
    [[ -e "$scratch_dir/src" ]] || ln -s -- "$repo_root/src" "$scratch_dir/src"
    [[ -e "$scratch_dir/tests" ]] || ln -s -- "$repo_root/tests" "$scratch_dir/tests"
    printf 'Building and testing in %s\n' "$worktree"
    if ! "$script_dir/test-ladybird-build.sh" "$worktree"; then
        printf 'After fixing the build or test failure, resume with:\n  %q --continue %q --build\n' \
            "$0" "$scratch_dir" >&2
        exit 1
    fi
fi

acquire_lock
read_series
[[ "$series_key" == "$original_series" ]] || die "the pin or saved patches changed during sync"
prepare_switch
export_dir="$(mktemp -d "$scratch_dir/export.XXXXXX")"
export_series "$worktree" "$new_base" "$export_dir/patches"
tip="$(git -C "$worktree" rev-parse HEAD)"
publish_series "$export_dir/patches" "$new_base"
read_series
switch_to_series "$tip"
keep_scratch=0
printf 'Ladybird pinned to %s with %s patches. Review and commit the pin and patches together.\n' \
    "$base" "${#patch_files[@]}"
