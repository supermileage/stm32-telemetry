# Making a release

Release a useful, tested feature or milestone. Build from a committed revision
and keep published tags attached to the commit used to produce their files.
See the [versioning policy](README.md#releases) when choosing a version.

## Build and publish

1. Make the tree clean, commit what you want to include, stash or take care of the rest
2. Create an annotated tag, replacing `v0.x.x` with the next version:

   ```bash
   git tag -a v0.x.x -m "v0.x.x"
   ```

4. Build with Release config, find output in [releases](firmware/releases/)
    - Make sure it says "v0.x.x" (your version) with no -dirty at the end or -gXXXXXXX so that the release matches the current commit
	- If it's dirty (uncommited changes) then discard or stash changes. Or commit them, delete tag and make it again
	- If you see a hash (-gXXXXXXX) then there are commits past the tag, if you want to include them then delete the tag and make it again.
	- If you already pushed the tag then the move will need to be forced, do not move if you've already made the release with the files, just make a new release
5. Ideally flash the Release build and check it on the board as optimization can expose problems that do not appear in Debug.
6. Push the tag with `git push origin v0.x.x`.
7. In GitHub, open **Releases > Draft a new release**, select the tag, and attach
   the matching `.elf` and `.bin` from `firmware/Release/`.

Mark it as a prerelease until it has been tested on the car. Write down what changed, any breaking changes or required wiring, and the tests actually run (tried Release or just Debug).

Template, feel free to modify or use what is most clear:

```markdown
## Changes
- Features added, fixes, and anything removed.

## Compatibility
- Breaking changes, required wiring, or "None".

## Testing
- Build configuration, hardware used, checks run, and results.
```