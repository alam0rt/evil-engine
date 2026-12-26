# Soar Head mist

In Soar Head Part 1, press **F3** to switch between PC and PSX mist.
In **Options → Picture**, adjust Mist Style, brightness, movement wakes and
wing push. The PC fluid also has grid size (64×32, 128×64 or 256×128), curl,
density retained per step and pressure passes. Higher grid sizes and more
passes cost more CPU time. **Custom Game → Mist Light** turns the effect off.
Klassic and demos keep the disc's original clouds.

The two repeating cloud strips are hidden at draw time while the effect is
active. The moon, platforms and game objects keep their original draw order.
Motion is measured in world pixels. A downstroke adds a separate downward
impulse once per animation frame change. The camera moves the field without
generating impulses.

The PC simulation transports density and velocity, restores small eddies and
solves for pressure. Its shader adds broad clouds with soft caustic lighting.
The PSX implementation moves short trails over a 10×8 grid of shaded quads.
On PC the same grid extends into the extra screen area. PC display colour
depth still applies. The real PSX build uses fixed settings.

To reuse the effect, supply a VapourField with the origin, game step, tint
and local impulses. Level selection and animation cues live in game/vapour.cc.
The PC solver and the shared console grid are independent of sprite IDs.

For scripted captures set PORT_LEVEL=18, PORT_STAGE=1 and PORT_VAPOUR to
0 (original), 1 (PC) or 2 (PSX). Klassic still takes precedence.
