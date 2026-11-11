#!/usr/bin/env bash

set -euo pipefail

script_dir="$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd)"
repo_root="$(cd -- "$script_dir/.." && pwd)"
ladybird_dir="$repo_root/ladybird"
patch_dir="$repo_root/patches"
patch_generation_temp_dir=""
patch_generation_temp_index=""

cleanup_patch_generation() {
    if [[ -n "$patch_generation_temp_dir" ]]; then
        rm -rf -- "$patch_generation_temp_dir"
        patch_generation_temp_dir=""
    fi
    if [[ -n "$patch_generation_temp_index" ]]; then
        rm -f -- "$patch_generation_temp_index"
        patch_generation_temp_index=""
    fi
}

trap cleanup_patch_generation EXIT

usage() {
    cat <<'EOF'
Usage:
  scripts/patches.sh generate         Save one patch per changed Ladybird file
  scripts/patches.sh apply             Apply all patches in filename order
  scripts/patches.sh list             List available patches
  scripts/patches.sh status           Show changes in both repositories
EOF
}

die() {
    printf 'patches: %s\n' "$*" >&2
    exit 2
}

require_repositories() {
    [[ -d "$ladybird_dir/.git" || -f "$ladybird_dir/.git" ]] || die "Ladybird checkout not found at $ladybird_dir"
    git -C "$repo_root" rev-parse --show-toplevel >/dev/null 2>&1 || die "not a Git repository: $repo_root"
    git -C "$ladybird_dir" rev-parse --show-toplevel >/dev/null 2>&1 || die "Ladybird is not a Git repository: $ladybird_dir"
}

generate_patch() {
    [[ $# -eq 0 ]] || { usage >&2; exit 2; }
    local relative_path filename output_file existing_file existing_name found
    local -a generated_patch_names=()
    mkdir -p -- "$patch_dir"
    find "$patch_dir" -mindepth 1 -maxdepth 1 -type d -name '.generate.*' -empty -delete
    patch_generation_temp_dir="$(mktemp -d "$patch_dir/.generate.XXXXXX")"
    patch_generation_temp_index="$(mktemp "${TMPDIR:-/tmp}/ladybird-index.XXXXXX")"
    rm -f -- "$patch_generation_temp_index"

    GIT_INDEX_FILE="$patch_generation_temp_index" git -C "$ladybird_dir" read-tree HEAD
    GIT_INDEX_FILE="$patch_generation_temp_index" git -C "$ladybird_dir" add -A

    if ! GIT_INDEX_FILE="$patch_generation_temp_index" git -C "$ladybird_dir" diff --cached --quiet HEAD; then
        while IFS= read -r -d '' relative_path; do
            filename="${relative_path//\//-}.patch"
            for existing_name in "${generated_patch_names[@]}"; do
                [[ "$filename" != "$existing_name" ]] || die "patch filename collision for '$filename'"
            done
            output_file="$patch_generation_temp_dir/$filename"
            GIT_INDEX_FILE="$patch_generation_temp_index" git -C "$ladybird_dir" diff --cached --binary \
                --src-prefix=a/ladybird/ --dst-prefix=b/ladybird/ HEAD -- "$relative_path" > "$output_file"
            generated_patch_names+=("$filename")
        done < <(GIT_INDEX_FILE="$patch_generation_temp_index" git -C "$ladybird_dir" diff --cached --name-only -z HEAD)
    else
        die "there are no Ladybird changes to save"
    fi

    for filename in "${generated_patch_names[@]}"; do
        mv -f -- "$patch_generation_temp_dir/$filename" "$patch_dir/$filename"
        printf 'Saved %s\n' "$filename"
    done

    while IFS= read -r existing_file; do
        filename="${existing_file##*/}"
        found=0
        for relative_path in "${generated_patch_names[@]}"; do
            [[ "$filename" == "$relative_path" ]] && found=1 && break
        done
        if (( ! found )); then
            rm -f -- "$existing_file"
            printf 'Removed stale %s\n' "$filename"
        fi
    done < <(find "$patch_dir" -maxdepth 1 -type f -name '*.patch' -print)

    cleanup_patch_generation
}

apply_patch_file() {
    local file="$1"
    [[ -f "$file" ]] || die "patch not found: $file"
    git -C "$repo_root" apply --check --unsafe-paths "$file" || die "patch does not apply cleanly: $file"
    git -C "$repo_root" apply --unsafe-paths "$file"
    printf 'Applied %s\n' "${file#"$patch_dir"/}"
}

apply_patches() {
    [[ $# -eq 0 ]] || { usage >&2; exit 2; }
    local file found=0

    [[ -d "$patch_dir" ]] || die "patch directory not found: $patch_dir"
    while IFS= read -r file; do
        found=1
        apply_patch_file "$file"
    done < <(find "$patch_dir" -maxdepth 1 -type f -name '*.patch' -print | sort)
    (( found )) || die "no patches found in $patch_dir"
}

list_patches() {
    [[ -d "$patch_dir" ]] || return 0
    find "$patch_dir" -maxdepth 1 -type f -name '*.patch' -print | sort | while IFS= read -r file; do
        printf '%s\n' "${file##*/}" | sed 's/\.patch$//'
    done
}

show_status() {
    git -C "$ladybird_dir" status --short --untracked-files=all
}

require_repositories
command="${1:-help}"
shift || true

case "$command" in
    generate) generate_patch "$@" ;;
    apply) apply_patches "$@" ;;
    list) list_patches ;;
    status) show_status ;;
    -h|--help|help) usage ;;
    *) usage >&2; die "unknown command '$command'" ;;
esac
