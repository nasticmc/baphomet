#!/usr/bin/env bash
# Raw GitHub serves release images with CORS. Build the tree without changing
# the checkout, and only fast-forward a branch managed by this workflow.
set -euo pipefail
assets=$1
tag=$2
[[ $tag =~ ^v[0-9]+\.[0-9]+\.[0-9]+-[0-9]+\.[0-9]+\.[0-9]+$ ]]
parent=()
remote=$(git ls-remote --heads origin refs/heads/ota)
if [[ -n $remote ]]; then
  git fetch --depth=1 origin refs/heads/ota
  git cat-file -e FETCH_HEAD:.baphomet-ota || { echo 'Unrelated ota branch'; exit 1; }
  parent=(-p FETCH_HEAD)
fi
tree=$(
  {
    printf '100644 blob %s\t.baphomet-ota\n' "$(echo "$tag" | git hash-object -w --stdin)"
    for image in "$assets"/baphomet-*_companion_radio_web.bin; do
      test -s "$image"
      printf '100644 blob %s\t%s\n' "$(git hash-object -w "$image")" "${image##*/}"
    done
  } | git mktree
)
if [[ -n $remote && $tree == "$(git rev-parse FETCH_HEAD^{tree})" ]]; then exit 0; fi
commit=$(git -c user.name='github-actions[bot]' -c user.email='41898282+github-actions[bot]@users.noreply.github.com' \
  commit-tree "$tree" "${parent[@]}" -m "OTA images for $tag")
git push origin "$commit:refs/heads/ota"
