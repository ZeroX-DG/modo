#!/usr/bin/env bash

set -euo pipefail
export LC_ALL=C
shopt -s nullglob

script_dir="$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd)"
repo_root="$(cd -- "$script_dir/.." && pwd)"
ladybird_dir="$repo_root/ladybird"
patch_dir="$repo_root/patches"
pin_file="$repo_root/ladybird-revision"
patch_branch=modo/patches
applied_ref=refs/modo/applied
upstream_url=https://github.com/LadybirdBrowser/ladybird.git
scratch_dir=""
keep_scratch=0
lock_dir=""
publish_dir=""

die() {
    printf '%s: %s\n' "${0##*/}" "$*" >&2
    exit 1
}

ladybird() {
    git -C "$ladybird_dir" "$@"
}

acquire_lock() {
    [[ -z "$lock_dir" ]] || return 0
    local path
    path="$(ladybird rev-parse --path-format=absolute --git-common-dir)/modo-patches.lock"
    mkdir -- "$path" || die "another Ladybird patch command holds $path"
    lock_dir="$path"
}

release_lock() {
    if [[ -n "$lock_dir" ]]; then
        rmdir -- "$lock_dir"
        lock_dir=""
    fi
}

read_series() {
    local patch number=0 expected
    base="$(cat "$pin_file")"
    [[ "$base" =~ ^[0-9a-f]{40}$ ]] || die "invalid Ladybird commit in $pin_file"
    patch_files=("$patch_dir"/*.patch)
    for patch in "${patch_files[@]}"; do
        number=$((number + 1))
        printf -v expected '%04d' "$number"
        [[ "${patch##*/}" == "$expected-"*.patch ]] || die "expected patch $expected, found ${patch##*/}"
    done

    # Include filenames as well as contents so the cache identifies the exact series.
    series_key="$(
        cd -- "$repo_root"
        git hash-object -- ladybird-revision "${patch_files[@]}"
        for patch in "${patch_files[@]}"; do
            printf '%s\n' "${patch##*/}"
        done
    )"
    series_key="$(printf '%s\n' "$series_key" | git hash-object --stdin)"
    series_ref="refs/modo/series/$series_key"
}

ensure_checkout() {
    if [[ ! -e "$ladybird_dir/.git" ]]; then
        git clone --branch master -- "$upstream_url" "$ladybird_dir"
    fi
}

ensure_base() {
    if ! ladybird cat-file -e "$base^{commit}" 2>/dev/null; then
        ladybird fetch origin "$base"
    fi
}

require_clean() {
    local checkout="$1" operation
    [[ -z "$(git -C "$checkout" status --porcelain --untracked-files=all)" ]] ||
        die "commit or stash local changes in $checkout first"
    for operation in MERGE_HEAD CHERRY_PICK_HEAD REVERT_HEAD rebase-merge rebase-apply sequencer; do
        [[ ! -e "$(git -C "$checkout" rev-parse --path-format=absolute --git-path "$operation")" ]] ||
            die "finish the existing Git operation in $checkout first"
    done
}

prepare_switch() {
    local branch_tip applied_tip
    require_clean "$ladybird_dir"
    branch_tip="$(ladybird rev-parse --verify "refs/heads/$patch_branch" 2>/dev/null || true)"
    applied_tip="$(ladybird rev-parse --verify "$applied_ref" 2>/dev/null || true)"
    [[ -z "$branch_tip" || "$branch_tip" == "$applied_tip" ]] ||
        die "$patch_branch has unpublished commits. Export them with scripts/patches.sh generate or save them on another branch first."
}

cleanup() {
    if [[ -n "$publish_dir" ]]; then
        rm -rf -- "$publish_dir"
    fi
    release_lock
    if [[ -n "$scratch_dir" ]] && (( ! keep_scratch )); then
        if [[ -e "$scratch_dir/ladybird/.git" ]]; then
            ladybird worktree remove --force "$scratch_dir/ladybird" || return
        fi
        rm -rf -- "$scratch_dir"
    fi
}

trap cleanup EXIT
trap 'exit 130' INT
trap 'exit 143' TERM

make_scratch() {
    scratch_dir="$(mktemp -d "${TMPDIR:-/tmp}/modo-ladybird.XXXXXX")"
}

patch_git() {
    git -C "$1" -c user.name='Modo Patch Series' -c user.email=patches@modo.invalid \
        -c commit.gpgSign=false "${@:2}"
}

replay_series() {
    local checkout="$1"
    ladybird worktree add --quiet --detach "$checkout" "$base"
    if (( ${#patch_files[@]} )); then
        patch_git "$checkout" am --quiet --3way --empty=keep --committer-date-is-author-date -- "${patch_files[@]}"
    fi
}

switch_to_series() {
    local tip="$1"
    ladybird update-ref "$series_ref" "$tip"
    ladybird switch --no-overwrite-ignore --force-create "$patch_branch" "$tip"
    ladybird symbolic-ref "$applied_ref" "$series_ref"
}

apply_series() {
    local tip
    ensure_checkout
    acquire_lock
    read_series
    if [[ "$(ladybird symbolic-ref -q HEAD || true)" == "refs/heads/$patch_branch" &&
          "$(ladybird symbolic-ref -q "$applied_ref" || true)" == "$series_ref" ]]; then
        return
    fi

    prepare_switch
    tip="$(ladybird rev-parse --verify "$series_ref" 2>/dev/null || true)"
    if [[ -z "$tip" ]]; then
        ensure_base
        make_scratch
        replay_series "$scratch_dir/ladybird"
        tip="$(git -C "$scratch_dir/ladybird" rev-parse HEAD)"
    fi
    switch_to_series "$tip"
}

export_series() {
    local checkout="$1" revision="$2" output_dir="$3"
    git -C "$checkout" merge-base --is-ancestor "$revision" HEAD ||
        die "Ladybird commits must start at $revision"
    [[ -z "$(git -C "$checkout" rev-list --merges "$revision..HEAD")" ]] ||
        die "the Ladybird patch series must have linear history"
    mkdir -- "$output_dir"
    git -C "$checkout" -c format.numbered=false -c format.coverLetter=false -c format.useAutoBase=false \
        format-patch --quiet --no-cover-letter --no-numbered --no-signature --zero-commit \
        --no-notes --no-thread --always --binary --start-number 1 --suffix=.patch \
        --filename-max-length=80 \
        -o "$output_dir" "$revision..HEAD"
}

publish_series() {
    local output_dir="$1" revision="$2" patch filename
    local -a exported=("$output_dir"/*.patch)
    mkdir -p -- "$patch_dir"
    publish_dir="$(mktemp -d "$patch_dir/.publish.XXXXXX")"
    for patch in "${exported[@]}"; do
        cp -- "$patch" "$publish_dir/"
    done
    printf '%s\n' "$revision" > "$publish_dir/revision"
    for patch in "$publish_dir"/*.patch; do
        filename="${patch##*/}"
        mv -f -- "$patch" "$patch_dir/$filename"
    done
    for patch in "$patch_dir"/*.patch; do
        [[ -f "$output_dir/${patch##*/}" ]] && continue
        rm -- "$patch"
    done
    mv -f -- "$publish_dir/revision" "$pin_file"
    rmdir -- "$publish_dir"
    publish_dir=""
}

generate_series() {
    local tip
    acquire_lock
    read_series
    [[ "$(ladybird symbolic-ref -q HEAD || true)" == "refs/heads/$patch_branch" ]] ||
        die "switch to $patch_branch before exporting"
    require_clean "$ladybird_dir"
    make_scratch
    export_series "$ladybird_dir" "$base" "$scratch_dir/export"
    publish_series "$scratch_dir/export" "$base"
    tip="$(ladybird rev-parse HEAD)"
    read_series
    ladybird update-ref "$series_ref" "$tip"
    ladybird symbolic-ref "$applied_ref" "$series_ref"
    printf 'Exported %s patches against %s\n' "${#patch_files[@]}" "$base"
}

if [[ "${BASH_SOURCE[0]}" == "$0" ]]; then
    case "${1:-help}" in
        apply) apply_series ;;
        generate) generate_series ;;
        list)
            read_series
            for patch in "${patch_files[@]}"; do
                printf '%s\n' "${patch##*/}"
            done
            ;;
        status) ladybird status --short --branch --untracked-files=all ;;
        help|--help|-h)
            printf '%s\n' 'Usage: scripts/patches.sh {apply|generate|list|status}'
            ;;
        *) die "unknown command: $1" ;;
    esac
fi
