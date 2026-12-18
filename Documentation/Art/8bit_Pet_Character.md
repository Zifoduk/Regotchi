# Style Guide: @8bit_pastel_pet

**Display Name:** 8-Bit Pastel Virtual Pet  
**Handle:** `@8bit_pastel_pet`  
**Theme:** Retro Handheld Virtual Pet / Tamagotchi Sprite Art  
**Reference sprites:** [Sat.png](sprites/Sat.png) (idle), [Happy.png](sprites/Happy.png), [Activity.png](sprites/Activity.png)

---

## Canvas

| Property | Value |
| :--- | :--- |
| Size | **128 × 128 px**, drawn at native resolution (one art pixel = one image pixel, not upscaled) |
| Background | **Transparent** (alpha 0) |
| Anchor | The cat sits on the **bottom edge**: body from about y = 24 to y = 127, horizontally centred, with the tail reaching the right edge |
| Headroom | The top ~24 px is free space for effects (sparkles, sweat drops, props) |
| On the device | Shown at **192 × 192 px** (1.5×) on Home (scaled by `tools/png2c.py`, nearest-neighbour) on a black, round 466 × 466 screen, on a dark plum backdrop disc |
w
## Visual Characteristics & Texture

* **Art Style:** Clean 8-bit pixel art inspired by classic handheld virtual pets.
* **Linework:** Solid black outlines, **2 px thick** on the silhouette. Use 1 px only for small details such as eyes, mouth and diagonal steps. No anti-aliasing or blur.
* **Shading:** Flat pastel fills. The darker pink marks shadows, the inner ears, cheeks, paw pads and the belly edge in blocky shapes.
* **Proportions:** Chibi and round: a wide body, small ears with bows, short arms raised to the sides, big paws at the bottom.
* **Face:** Small dot eyes (3 × 3 plus shape with soft grey corners) and a tiny open "^" mouth with a white highlight. The face sits around x 47–77, y 47–58.

---

## Colour Palette

### Cat

| Role | Colour Name | Hex Code | Usage |
| :--- | :--- | :--- | :--- |
| **Primary Base** | Pastel Pink | `#FDDAE3` | Body fill |
| **Secondary Accent** | Darker Accent Pink | `#F38AAD` | Ear bows, inner ears, cheeks, paw pads, shading, sparkles |
| **Outlines & Details** | Pixel Black | `#000000` | Outlines, eyes, mouth |
| **Highlight** | White | `#FFFFFF` | Mouth highlight, shine |
| **Soft Grey** | Eye Grey | `#AD9B9E` | Softened corners of the dot eyes |
| **Background** | Transparent | — | Always transparent; the screen supplies the background |

### Props and effects

These colours come from [Activity.png](sprites/Activity.png) and the placeholder icons:

| Role | Hex Code | Usage |
| :--- | :--- | :--- |
| Prop Grey | `#736880` | Dumbbells, metal and stone objects, the boss |
| Prop Dark Grey | `#51425B` | Shading on props |
| Water Blue | `#3D86FF` | Sweat drops, tears, water |
| Light Blue | `#A8D4FF` | Water highlights, glass |
| Reward Gold | `#FFD966` | Coins, trophies, stars |
| Gold Shade | `#E0A93A` | Shading on gold |
| Alert Red | `#E8505B` | Thermometer, warnings |

---

## Generation & Asset Guidelines

When creating new sprites, animations, items or evolutions:

1. **Grid Alignment:** Keep every pixel on the grid; no rotated or sub-pixel elements.
2. **Exact Colours:** Use only the hex values above.
   - **Pure black only:** no near-blacks like `#070606`.
   - **No partly transparent pixels:** every pixel is either fully opaque or fully transparent.

   The build cleans up stray pixels automatically, but exact colours keep sprites consistent.
3. **Same Placement:** Keep the cat's body, face and paws in the same place as in `Sat.png`, so switching moods doesn't make the cat jump. Change only what the mood needs (face, props, effects).
4. **Simplicity:** Keep expressions readable at a glance. The screen is small and the art is shown at only 2×.
5. **Props in the Free Space:** Effects like sparkles and Zz go in the top headroom or beside the body, inside the 128 × 128 canvas.

---

## Sprites the game uses

Put finished art in `assets/sprites/art/` with these exact file names. Any sprite missing from there is replaced by a generated placeholder (`assets/sprites/placeholder/`). Rebuild to see changes.

### The cat: `cat_<mood>_s<stage>.png` (128 × 128)

| Mood | When it shows | Have it? |
| :--- | :--- | :--- |
| `idle` | Normal resting state | ✅ `Sat.png` → `cat_idle_s0.png` |
| `happy` | Stats high, rewards, petting, drinking | ✅ `Happy.png` → `cat_happy_s0.png` |
| `active` | After logging an activity | ✅ `Activity.png` → `cat_active_s0.png` |
| `sleep` | Night (23:00–07:00), alarm screen | Placeholder (closed eyes) |
| `sad` | Stats low | Placeholder (frown, tear) |
| `sick` | Vitamins missed (health low) | Placeholder (pale, frown) |

**Stages `s0`–`s4`** are the weight body stages:

- `s0` is the starting shape. Your current sprites are `s0`.
- `s4` is the goal-weight shape.
- Each stage is a little slimmer than the one before.

The placeholders only squash the sprite sideways. Real art should redraw the silhouette, for example:

- a narrower belly
- a visible waist
- the same face and the same size paws

### Icons: `icon_<name>.png` (32 × 32)

Drawn on a 16 × 16 grid and doubled to 32 × 32, so the 2-px outlines match the cat's.

`heart`, `glass`, `pill`, `zz`, `scale`, `alarm`, `coin`, `sparkle`, `thermo`, `dumbbell`, `check`

### Bosses: `boss_<name>.png` (32 × 32)

Currently `boss_blob` stands in for all four weekly bosses (Couch Goblin, Snack Slime, Sofa Dragon, Snooze Ghost).

### Wanted next

- Life-stage variants: kitten, elder
- Eating and drinking animation frames
- A second idle frame (blink)

The full list is in [Idea.md](../Idea.md).

## Tools

- `python3 tools/make_placeholders.py --sheet sheet.png` regenerates the placeholders and writes a contact sheet of every sprite.
- The build converts every PNG to C automatically ([tools/png2c.py](../../tools/png2c.py)).
