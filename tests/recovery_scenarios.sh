#!/usr/bin/env bash
set -eu

# Resolve the executable before changing to an isolated test directory.
project_dir="$(cd "$(dirname "$0")/.." && pwd)"
demo="$project_dir/commit_demo"
test_dir="$(mktemp -d)"

trap 'rm -rf "$test_dir"' EXIT
cd "$test_dir"

expect_read() {
    expected="$1"
    output="$("$demo" read)"

    case "$output" in
        *"$expected"*) printf 'PASS: %s\n' "$expected" ;;
        *) printf 'FAIL: expected %s, got %s\n' "$expected" "$output"
           exit 1 ;;
    esac
}

expect_failure() {
    if "$@"; then
        printf 'FAIL: command should have failed\n'
        exit 1
    fi
    printf 'PASS: command was rejected\n'
}

# A staged update without a commit must leave the old version active.
"$demo" init
"$demo" stage "First update"
expect_read "Old version"

# A completed commit must survive another program run.
"$demo" commit
expect_read "First update"

# The previous inactive record cannot be committed as a new update.
expect_failure "$demo" commit
expect_read "First update"

# Corrupted staged data must be rejected.
"$demo" stage "Second update"
"$demo" corrupt
expect_failure "$demo" commit
expect_read "First update"

# In a fresh scenario, a damaged newest marker falls back to the old one.
"$demo" init
"$demo" stage "Marker test"
"$demo" commit
expect_read "Marker test"
"$demo" corrupt-marker
expect_read "Old version"

printf '\nAll recovery scenarios passed.\n'