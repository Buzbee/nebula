# Stereoscopic 3D (prototype mod for Nebula)

Stereoscopic 3D as a Nebula mod, with no change to the game.

## Try it

With LumaLink and an installed Nebula (2.0.1 or later), from the folder above this one:

    lumalink install stereoscopic-3d

Then turn the mod on in the Mods page and choose a 3D mode in its options. In a build of Nebula that has its own
stereoscopic 3D, leave that off.

## Options

- **3D mode**: half side by side, half top and bottom, anaglyph (red and cyan), row or column interlaced,
  checkerboard, or full side by side.
- **Depth**: the parallax of the far distance, in tenths of a percent of one eye's width.
- **Screen distance**: what stands at the screen, in game units. Nearer things come out of it.
- **Swap eyes**.

## How it works

Every mode but full side by side shifts the game's one picture by its depth (`post/stereo`, draw.post). It costs one
full-screen pass and keeps ray tracing, upscaling and frame generation as they are.

Full side by side draws the scene twice (viewport views), one real camera for each eye, on a screen or window twice as
wide as one eye's picture.

## Limits

- One picture has nothing behind a near object, so edges stretch a little at large Depth.
- Side by side and top and bottom run after the HUD, so each eye has it, but it bends with the depth behind it.
- The other one-picture modes run before the HUD, which stands flat at the screen.
- Full side by side draws the HUD once across both eyes, and viewport views turn off ray tracing and frame generation.
- No choice of HUD depth, and no rows in the game's own settings menus: the options are the mod's.
