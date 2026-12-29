# Super-duper NetHack's models

`package/superduper/models.sdm.gz` holds the 3D models behind Trimhack's Lamplit map style and 3D view. They
come from [Super-duper NetHack](https://github.com/trailmarkshq/super-duper-nethack) by Trailmarks HQ (commit
`df0fdda`), under the NetHack General Public License, as Trimhack is. It isn't endorsed by them.

That game builds each model in the browser with three.js. `export.js` runs its own model code in headless
Chromium, takes the finished triangles, and writes them out with one colour each. `list.py` says what to export,
from NetHack's own tile list and object data.

Changed for Trimhack: textures and materials became one colour a triangle, small things are larger, and armour,
food, potions, gems and drawbridges are simple models of Trimhack's own (in `export.html`). None of its sounds,
walls, floors or lighting code are used.

To export again (needs Node with Playwright's Chromium, and a checkout of their repository whose `game/web`
runs, its `vendor` folder built as its README says):

```bash
make superduper-models SUPERDUPER=/path/to/super-duper-nethack
```

The file, gzipped: `SDM1`, a count, then for each model its name, the floor it cuts away, its corners (16-bit,
2048 to a map square) and its triangles (three corners, a colour, flags).
