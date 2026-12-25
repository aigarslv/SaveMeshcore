#!/usr/bin/env bash
# Shows and removes SaveMeshcore patches that a MeshCore release already contains.
#
#   bin/upstream-patches.sh check <release>   what to do with each patch for this release
#   bin/upstream-patches.sh drop <name>...    atomically remove independently revertible patches
#   bin/upstream-patches.sh sync <release>    remove safe matches, then merge the release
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

validate_removal() {
  [[ "$1" == auto || "$1" == manual ]] || die "Bad removal mode in $list: $1"
}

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
  local ref="$1" upstream="$2" review_commits="$3" numbers="$4" hint="$5" removal="$6"
  local base n hits=''
  validate_removal "$removal"
  if [[ "$upstream" != '-' ]] && has_all "$ref" $upstream; then
    if [[ "$removal" == auto ]]; then
      echo 'same|the release contains the safely removable upstream commits'
    else
      echo 'review|the release contains matching commits, but this group requires manual removal'
    fi
    return
  fi
  if [[ "$review_commits" != '-' ]] && has_all "$ref" $review_commits; then
    echo 'review|the release contains an earlier or review-only upstream version'
    return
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
  local ref="$1" name pr ours upstream review_commits numbers hint removal what st act
  printf '%-24s %-4s %-8s %-10s %s\n' PATCH PR REMOVAL ACTION WHY
  while IFS='|' read -r name pr ours upstream review_commits numbers hint removal what; do
    validate_removal "$removal"
    st=$(state "$ours" "$name")
    case "$st" in
      absent)  act='-|not in this firmware (or its PR was squash merged)' ;;
      partial) act='REVIEW|only some of its commits are in this firmware' ;;
      dropped) act='-|already removed' ;;
      *)
        if [[ "$upstream" != '-' ]] && has_all HEAD $upstream; then
          act='-|already comes from MeshCore, do not revert it'
        else
          act=$(action "$ref" "$upstream" "$review_commits" "$numbers" "$hint" "$removal")
          case "$act" in
            same*)   act="DROP|${act#*|}" ;;
            review*) act="REVIEW|${act#*|}" ;;
            keep*)   act="KEEP|${act#*|}" ;;
          esac
        fi ;;
    esac
    printf '%-24s #%-3s %-8s %-10s %s\n' "$name" "$pr" "$removal" "${act%%|*}" "$what: ${act#*|}"
  done <<< "$rows"
}

rollback_drop() {
  local start="$1"
  git revert --abort 2>/dev/null || true
  git restore --source="$start" --staged --worktree :/
}

drop() {
  local name pr ours upstream review_commits numbers hint removal what st start before after check
  local count=0 details='' entry
  local -a names=("$@") commit_args
  [[ -z "$(git status --porcelain --untracked-files=no)" ]] || die 'Commit or stash your changes first.'

  # Validate every request before changing anything. Manual groups deliberately cannot use this command.
  for name in "${names[@]}"; do
    entry=$(row "$name")
    [[ -n "$entry" ]] || die "Unknown patch: $name"
    IFS='|' read -r _ pr ours upstream review_commits numbers hint removal what <<< "$entry"
    validate_removal "$removal"
    st=$(state "$ours" "$name")
    [[ "$st" == installed ]] || die "$name cannot be removed: it is $st."
    [[ "$removal" == auto ]] || die "$name shares later corrections or merge resolutions; remove it manually after review."
    if [[ "$upstream" != '-' ]] && has_all HEAD $upstream; then
      die "$name already comes from MeshCore. Reverting it would remove MeshCore's own copy."
    fi
  done

  # Stage every revert before committing any of them. A conflict or whitespace error restores the start tree.
  start=$(git rev-parse HEAD)
  for name in "${names[@]}"; do
    IFS='|' read -r _ pr ours upstream review_commits numbers hint removal what <<< "$(row "$name")"
    before=$(git write-tree)
    if ! git revert --no-commit $ours; then
      rollback_drop "$start"
      die "$name does not come out cleanly. No requested patch was removed; it needs manual review."
    fi
    after=$(git write-tree)
    if [[ "$before" == "$after" ]]; then
      rollback_drop "$start"
      die "$name produced no change. No requested patch was removed; review its registry group."
    fi
    if ! check=$(git diff --cached --check); then
      rollback_drop "$start"
      die "$name fails git diff --cached --check. No requested patch was removed."$'\n'"$check"
    fi
    count=$((count + 1))
    details+="$what (PR #$pr)."$'\n'
  done

  if [[ $count -eq 1 ]]; then
    commit_args=(-q -m "Drop SaveMeshcore patch ${names[0]}" -m "${details%$'\n'}")
  else
    commit_args=(-q -m 'Drop upstreamed SaveMeshcore patches' -m "${details%$'\n'}")
  fi
  for name in "${names[@]}"; do commit_args+=(-m "Dropped-patch: $name"); done
  git commit "${commit_args[@]}"
  for name in "${names[@]}"; do echo "Dropped $name."; done
}

sync() {
  local ref="$1" name pr ours upstream review_commits numbers hint removal what act same='' review=''
  while IFS='|' read -r name pr ours upstream review_commits numbers hint removal what; do
    validate_removal "$removal"
    case "$(state "$ours" "$name")" in
      absent|dropped) continue ;;
      partial) review="$review $name"; continue ;;
    esac
    if [[ "$upstream" != '-' ]] && has_all HEAD $upstream; then continue; fi
    act=$(action "$ref" "$upstream" "$review_commits" "$numbers" "$hint" "$removal")
    case "$act" in
      same*) same="$same $name" ;;
      review*) [[ " ${KEEP_PATCHES:-} " == *" $name "* ]] || review="$review $name" ;;
    esac
  done <<< "$rows"

  if [[ -n "$review" ]]; then
    check "$ref" >&2
    echo >&2
    echo "Stopped: the release may contain its own version of:$review" >&2
    echo 'Compare the versions. Use "drop" only for rows marked auto;' >&2
    echo 'rows marked manual need a reviewed manual removal, or add the name to "keep".' >&2
    exit 1
  fi
  if [[ -n "$same" ]]; then drop $same; fi
  git merge --no-edit "$ref"
}

main() {
  local command="${1:-}"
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
}

if [[ "${BASH_SOURCE[0]}" == "$0" ]]; then
  main "$@"
fi
