#!/usr/bin/env bash
set -euo pipefail

script_dir="$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd)"
"$script_dir/patches.sh" apply
cd -- "$script_dir/../ladybird"
exec ./Meta/ladybird.py run "$@"
