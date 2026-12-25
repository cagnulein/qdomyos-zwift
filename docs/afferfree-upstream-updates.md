# Keeping the AfferFree subset current

The official upstream is https://github.com/doudar/AfferFree, branch `main`.
`tools/afferfree/upstream.json` locks the full commit, source paths/checksums,
reviewed QZ patches and resulting checksums. The production protocol, SensorData,
passive binding, client keys, discovery helper and AIDL remain traceable to that source.

```bash
git clone https://github.com/doudar/AfferFree.git /tmp/afferfree
python3 tools/afferfree_upstream.py check-upstream --upstream /tmp/afferfree
python3 tools/afferfree_upstream.py update --upstream /tmp/afferfree
python3 tools/afferfree_upstream.py check
python3 -m unittest discover -s tools/afferfree/tests -v
```

The updater does not execute upstream build files. It copies only allowlisted files,
reapplies the recorded adaptations in an isolated directory and validates all patches
and MIT terms before replacing sources. It preserves the full new upstream license
in the repository and APK. Changed license terms, conflicting upstream edits and
unrecorded local vendor edits stop the update for review. A copyright-only change is
retained in full. Every import must pass the reader tests and Android APK build.

For an intentional QZ adaptation, check out the exact locked upstream commit, edit
and review the relevant sources, then run `record --upstream /path/to/locked-checkout`.
This records explicit patches and hashes; it never silently rewrites a dirty source
while importing a newer version.

The `AfferFree upstream updates` workflow checks daily and supports manual dispatch.
On a new compatible revision it opens or updates a draft dependency PR and explicitly
starts the reader and Android workflows on that branch. It never merges updates.
The repository must permit Actions to create pull requests. As with other GitHub
scheduled workflows, the daily schedule starts only after this workflow is on the
default branch. Before then, dispatch it on this feature branch or use the commands
above; the existing PR monitor also checks for upstream changes before tester delivery.

The CI reader workflow checks that vendored sources, patches and both license copies
match the lock and runs importer regression tests. The APK job independently compares
its embedded license against the complete repository copy.
