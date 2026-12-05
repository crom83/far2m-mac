#!/bin/bash
# Tests tools/after-merge.sh in throwaway repos (a bare "origin" and a
# clone in mktemp dirs; the real repo and GitHub are not touched).
# Usage: tools/after-merge-test.sh
set -u
NEW=$(cd "$(dirname "$0")" && pwd)/after-merge.sh
export GIT_AUTHOR_NAME=t GIT_AUTHOR_EMAIL=t@t GIT_COMMITTER_NAME=t GIT_COMMITTER_EMAIL=t@t
export GIT_CONFIG_GLOBAL=/dev/null GIT_CONFIG_NOSYSTEM=1
pass=0; fail=0
ok(){ echo "  PASS: $1"; pass=$((pass+1)); }
bad(){ echo "  FAIL: $1"; fail=$((fail+1)); }
c(){ echo "$1" > "f_$1"; git add "f_$1"; git commit -qm "$1"; }

# origin: master; dev = master + feature merged; feature branch merged into master by "PR"
dirs=()
trap 'rm -rf "${dirs[@]}"' EXIT
setup(){
  R=$(mktemp -d); dirs+=("$R"); cd "$R"
  git init -q --bare -b master origin.git
  git clone -q origin.git seed 2>/dev/null; cd seed
  c base; git push -q origin master
  git switch -qc dev; c devonly; git push -q origin dev
  git switch -qc feature master; c feat; git push -q origin feature
  # the PR is merged on "GitHub" and the branch deleted
  git switch -q master; git merge -q --no-ff --no-edit feature; git push -q origin master
  git push -q origin --delete feature
  cd "$R"; git clone -q origin.git local 2>/dev/null; cd local
  git branch -q dev origin/dev; git branch -q feature 'origin/master^2'
}
# someone else pushes dev (like a temp worktree), local dev stays behind
advance_origin_dev(){
  ( cd "$R"; rm -rf other; git clone -q origin.git other 2>/dev/null; cd other
    git switch -q dev; c "other$1"; git push -q origin dev )
  git fetch -q origin
}
dev_has(){ git -C "$R/origin.git" merge-base --is-ancestor "$1" dev; }

echo "1. local dev behind origin/dev"
setup; advance_origin_dev 1; o1=$(git rev-parse origin/dev); git switch -qc wip master; c wip
if bash "$NEW" > "$R/out.txt" 2>&1; then ok "script succeeds"; else bad "script failed: $(tail -2 "$R/out.txt")"; fi
dev_has "$o1" && ok "origin/dev keeps the commit pushed from elsewhere" || bad "lost origin/dev commit"
dev_has "$(git rev-parse origin/master)" && ok "origin/dev has master" || bad "master not in dev"
[ "$(git rev-parse dev)" = "$(git -C "$R/origin.git" rev-parse dev)" ] && ok "local dev = origin/dev" || bad "local dev differs"
git show-ref -q --verify refs/heads/feature && bad "merged branch kept" || ok "merged local branch deleted"
git show-ref -q --verify refs/heads/wip && [ "$(git branch --show-current)" = wip ] && ok "current unmerged branch kept" || bad "wip lost"
[ "$(git rev-parse master)" = "$(git rev-parse origin/master)" ] && ok "master fast-forwarded" || bad "master not updated"
[ -z "$(git worktree list | sed 1d)" ] && ok "no worktree left" || bad "worktree left"

echo "2. current branch is dev, behind origin/dev"
setup; advance_origin_dev 2; o1=$(git rev-parse origin/dev); git switch -q dev
if bash "$NEW" > "$R/out.txt" 2>&1; then ok "script succeeds"; else bad "script failed: $(tail -2 "$R/out.txt")"; fi
dev_has "$o1" && dev_has "$(git rev-parse origin/master)" && ok "origin/dev has both" || bad "origin/dev wrong"
[ "$(git branch --show-current)" = dev ] && [ -z "$(git status --porcelain)" ] && ok "still on clean dev" || bad "working tree changed"

echo "3. local dev up to date"
setup; git switch -q feature
if bash "$NEW" > "$R/out.txt" 2>&1; then ok "script succeeds"; else bad "script failed: $(tail -2 "$R/out.txt")"; fi
dev_has "$(git rev-parse origin/master)" && ok "origin/dev has master" || bad "master not in dev"

echo "4. dev already has master once caught up"
setup; ( cd "$R/seed"; git switch -q dev; git pull -q --no-rebase --no-edit origin dev; git merge -q --no-edit origin/master 2>/dev/null || git merge -q --no-edit master; git push -q origin dev )
git fetch -q origin; before=$(git -C "$R/origin.git" rev-parse dev); git switch -q feature
if bash "$NEW" > "$R/out.txt" 2>&1; then ok "script succeeds"; else bad "script failed: $(tail -2 "$R/out.txt")"; fi
grep -q "dev already has origin/master" "$R/out.txt" && ok "reports nothing to merge" || bad "did not report"
[ "$(git -C "$R/origin.git" rev-parse dev)" = "$before" ] && ok "origin/dev untouched" || bad "origin/dev changed"
[ "$(git rev-parse dev)" = "$before" ] && ok "local dev caught up" || bad "local dev not caught up"

echo "5. dev diverged (local commit + origin/dev moved)"
setup; git switch -q dev; c localdev; mine=$(git rev-parse dev); git switch -q feature; advance_origin_dev 5
odev=$(git -C "$R/origin.git" rev-parse dev)
if bash "$NEW" > "$R/out.txt" 2>&1; then bad "script passed on diverged dev"; else ok "script stops"; fi
sed "s/^/    | /" "$R/out.txt" | tail -4
[ "$(git rev-parse dev)" = "$mine" ] && ok "local dev commit kept" || bad "local dev changed"
[ "$(git -C "$R/origin.git" rev-parse dev)" = "$odev" ] && ok "origin/dev untouched" || bad "origin/dev changed"

echo "6. dry run changes nothing"
setup; advance_origin_dev 6; git switch -q feature
refs_before=$(git for-each-ref | md5); orig_before=$(git -C "$R/origin.git" for-each-ref | md5)
bash "$NEW" -n > "$R/out.txt" 2>&1 || bad "dry run failed: $(tail -2 "$R/out.txt")"
[ "$(git for-each-ref | md5)" = "$refs_before" ] && ok "local refs unchanged" || bad "local refs changed"
[ "$(git -C "$R/origin.git" for-each-ref | md5)" = "$orig_before" ] && ok "origin unchanged" || bad "origin changed"
grep -q "git fetch . origin/dev:dev" "$R/out.txt" && ok "shows the catch-up" || bad "catch-up not shown"

echo; echo "passed $pass, failed $fail"
[ "$fail" = 0 ]
