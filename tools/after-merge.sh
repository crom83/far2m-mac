#!/bin/bash
# After a pull request is merged on GitHub: tidy up the local clone.
#
# - fetches origin and prunes remote branches that are gone (GitHub deletes a
#   PR's branch on merge);
# - deletes local branches already merged into origin/master
#   (master, dev and the current branch stay);
# - deletes branches on origin that are merged into master but still there;
# - fast-forwards local master to origin/master;
# - fast-forwards local dev to origin/dev (dev is also pushed from other
#   places), merges origin/master into it and pushes dev (dev is merge-only:
#   never rebased or force-pushed; if local dev has commits origin/dev lacks
#   and origin/dev moved on too, the script stops before touching dev).
#
# Unmerged branches are never touched. -n shows what would be done.
set -euo pipefail

dry=
[ "${1:-}" = "-n" ] && dry=echo

cd "$(git rev-parse --show-toplevel)"
current=$(git branch --show-current)

git fetch --prune origin

echo "== local branches merged into origin/master"
for b in $(git branch --format='%(refname:short)' --merged origin/master); do
	case "$b" in master|dev|"$current") continue;; esac
	# -D: merged into origin/master is checked above; -d would compare with
	# HEAD or with the branch's upstream, which is gone after the merge
	$dry git branch -D "$b"
done

echo "== branches on origin merged into master"
for b in $(git branch -r --format='%(refname:short)' --merged origin/master | grep '^origin/'); do
	name=${b#origin/}
	case "$name" in master|dev|HEAD|origin) continue;; esac
	$dry git push origin --delete "$name"
done

echo "== master"
if [ "$current" = master ]; then
	$dry git merge --ff-only origin/master
else
	$dry git fetch . origin/master:master
fi

echo "== dev"
# dev is also pushed from elsewhere (other clones, temporary worktrees):
# catch up with origin/dev first, or the push below is rejected
if git show-ref -q --verify refs/heads/dev && git show-ref -q --verify refs/remotes/origin/dev \
		&& [ -n "$(git rev-list -1 dev..origin/dev)" ]; then
	if ! git merge-base --is-ancestor dev origin/dev; then
		echo "local dev and origin/dev have both moved on: merge origin/dev into dev by hand, then rerun" >&2
		exit 1
	fi
	if [ "$current" = dev ]; then
		$dry git merge --ff-only origin/dev
	else
		$dry git fetch . origin/dev:dev
	fi
fi
if git show-ref -q --verify refs/heads/dev && [ -n "$(git rev-list -1 dev..origin/master)" ]; then
	if [ "$current" = dev ]; then
		$dry git merge --no-edit origin/master
	else
		# merge in a temporary worktree, so the current branch and files stay as they are
		wt=$(mktemp -d)
		$dry git worktree add -q "$wt" dev
		$dry git -C "$wt" merge --no-edit origin/master
		$dry git worktree remove "$wt"
		[ -z "$dry" ] || rmdir "$wt"
	fi
	$dry git push origin dev
else
	echo "dev already has origin/master"
fi
