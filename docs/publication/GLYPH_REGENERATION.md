# Optional glyph regeneration

The normal browser and public Host procedures use the checked-in `webapp/`
runtime and the checked-in 297-glyph fixture. They do not need Node.js for
browser use and the normal Host runner does not regenerate glyphs.

For maintainers only, regeneration requires an approved local PixelMplus
checkout containing the four pinned inputs. The generator verifies their
SHA-256 values before writing `webapp/glyph-data.js` and
`tests/webapp/web5_glyph_fixture.h`:

```sh
node tools/generate_web5_glyphs.mjs /path/to/approved/pixelmplus out/glyph-regeneration
```

Review the generated diff, rerun `tests/publication/run_public_host.sh`, and
repeat the dependency/licence review. The checkout is not part of either
public package, and regeneration is not a release gate for the checked-in
package.
