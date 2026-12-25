#!/usr/bin/env bash
# Shows and removes SaveMeshcore patches that a MeshCore release already contains.
#
#   bin/upstream-patches.sh check <release>   what to do with each patch for this release
#   bin/upstream-patches.sh drop <name>...    remove patches (one revert commit each)
#   bin/upstream-patches.sh sync <release>    remove what the release contains, then merge it
#
# <release> is a tag or commit that has been fetched, for example repeater-v1.20.0.
# KEEP_PATCHES="name name" tells sync to keep patches it would otherwise stop for.
set -euo pipefail

list="$(dirname "${BASH_SOURCE[0]}")/upstream-patches.txt"
rows=$(grep -vE '^(#|$)' "$list")   # read once: drop and merge change the working tree

die() { echo "$*" >&2; exit 1; }

has() { git merge-base --is-ancestor "$1" "$2" 2>/dev/null; }

has_all() {   # has_all <ref> <commit>...
  local ref="$1" c
  shift
  for c in "$@"; do has "$c" "$ref" || return 1; done
}

row() { awk -F'|' -v n="$1" '$1 == n' <<< "$rows"; }

# Prints one word for a patch in HEAD: absent, dropped, partial or installed.
state() {
  local ours="$1" name="$2" c found=0 total=0 last
  for c in $ours; do
    total=$((total + 1))
    if has "$c" HEAD; then found=$((found + 1)); fi
  done
  if [[ $found -eq 0 ]]; then echo absent; return; fi
  if [[ $found -lt $total ]]; then echo partial; return; fi
  last=$(git log -1 --format=%H --grep="^Dropped-patch: $name\$" HEAD)
  if [[ -n "$last" ]]; then echo dropped; else echo installed; fi
}

# True if a file matches the hint regex in <ref>. A leading "!" inverts the match.
hint_matches() {
  local ref="$1" file="${2%%::*}" regex="${2#*::}" text
  text=$(git show "$ref:$file" 2>/dev/null) || return 1
  if [[ "$regex" == '!'* ]]; then
    ! grep -qE -- "${regex#!}" <<< "$text"
  else
    grep -qE -- "$regex" <<< "$text"
  fi
}

# Prints the action for an installed patch: same, review or keep, and the reason.
action() {
  local ref="$1" upstream="$2" numbers="$3" hint="$4" base n hits=''
  if [[ "$upstream" != '-' ]] && has_all "$ref" $upstream; then
    echo 'same|the release contains the same commits'; return
  fi
  base=$(git merge-base HEAD "$ref")
  if [[ "$numbers" != '-' ]]; then
    local log
    log=$(git log --format='%s%n%b' "$base..$ref")
    for n in $numbers; do
      if grep -qE -- "$n([^0-9]|\$)" <<< "$log"; then hits="$hits $n"; fi
    done
  fi
  if [[ -n "$hits" ]]; then echo "review|the release mentions$hits"; return; fi
  if [[ "$hint" != '-' ]] && hint_matches "$ref" "$hint" && ! hint_matches "$base" "$hint"; then
    echo "review|the release changed this in ${hint%%::*}"; return
  fi
  echo 'keep|not found in the release'
}

check() {
  local ref="$1" name pr ours upstream numbers hint what st act
  printf '%-20s %-4s %-10s %s\n' PATCH PR ACTION WHY
  while IFS='|' read -r name pr ours upstream numbers hint what; do
    st=$(state "$ours" "$name")
    case "$st" in
      absent)  act='-|not in this firmware (or its PR was squash merged)' ;;
      partial) act='REVIEW|only some of its commits are in this firmware' ;;
      dropped) act='-|already removed' ;;
      *)
        if [[ "$upstream" != '-' ]] && has_all HEAD $upstream; then
          act='-|already comes from MeshCore, do not revert it'
        else
          act=$(action "$ref" "$upstream" "$numbers" "$hint")
          case "$act" in
            same*)   act="DROP|${act#*|}" ;;
            review*) act="REVIEW|${act#*|}" ;;
            keep*)   act="KEEP|${act#*|}" ;;
          esac
        fi ;;
    esac
    printf '%-20s #%-3s %-10s %s\n' "$name" "$pr" "${act%%|*}" "$what: ${act#*|}"
  done <<< "$rows"
}

drop() {
  local name pr ours upstream numbers hint what st
  [[ -z "$(git status --porcelain --untracked-files=no)" ]] || die 'Commit or stash your changes first.'
  for name in "$@"; do
    [[ -n "$(row "$name")" ]] || die "Unknown patch: $name"
    IFS='|' read -r _ pr ours upstream numbers hint what <<< "$(row "$name")"
    st=$(state "$ours" "$name")
    [[ "$st" == installed ]] || die "$name cannot be removed: it is $st."
    if [[ "$upstream" != '-' ]] && has_all HEAD $upstream; then
      die "$name already comes from MeshCore. Reverting it would remove MeshCore's own copy."
    fi
    if ! git revert --no-commit $ours; then
      git revert --abort 2>/dev/null || git reset -q --merge
      die "$name does not come out cleanly. Nothing was changed for it; it needs a manual edit."
    fi
    git commit -q -m "Drop SaveMeshcore patch $name" -m "$what (PR #$pr)." -m "Dropped-patch: $name"
    echo "Dropped $name."
  done
}

sync() {
  local ref="$1" name pr ours upstream numbers hint what act same='' review=''
  while IFS='|' read -r name pr ours upstream numbers hint what; do
    case "$(state "$ours" "$name")" in
      absent|dropped) continue ;;
      partial) review="$review $name"; continue ;;
    esac
    if [[ "$upstream" != '-' ]] && has_all HEAD $upstream; then continue; fi
    act=$(action "$ref" "$upstream" "$numbers" "$hint")
    case "$act" in
      same*) same="$same $name" ;;
      review*) [[ " ${KEEP_PATCHES:-} " == *" $name "* ]] || review="$review $name" ;;
    esac
  done <<< "$rows"

  if [[ -n "$review" ]]; then
    check "$ref" >&2
    echo >&2
    echo "Stopped: the release may contain its own version of:$review" >&2
    echo 'Compare them, then remove ours with "bin/upstream-patches.sh drop <name>",' >&2
    echo 'or run the sync again with those names in "keep".' >&2
    exit 1
  fi
  if [[ -n "$same" ]]; then drop $same; fi
  git merge --no-edit "$ref"
}

command="${1:-}"
[[ $# -ge 2 ]] || die "Usage: $0 check <release> | drop <name>... | sync <release>"
shift
if [[ "$command" != drop ]]; then
  git rev-parse -q --verify "$1^{commit}" > /dev/null || die "Unknown release: $1 (fetch it first)"
fi
case "$command" in
  check) check "$1" ;;
  drop) drop "$@" ;;
  sync) sync "$1" ;;
  *) die "Unknown command: $command" ;;
esac
