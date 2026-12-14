# Key Buddy shell files

The 3D-printed case for the **Waveshare ESP32-S3-CAM-OV5640** build of Key Buddy: the body, the back cover and the two buttons. They're exported from the same Fusion 360 model as the Key Buddy we sell.

![CAD preview of the Key Buddy case: a small robot with a screen window in its head and two buttons on its belly](images/case-preview.png)

*CAD preview of the body and buttons (not a photo).*

## Files

All sizes are in millimeters.

| File | Part | Size (mm) | Print |
|---|---|---|---|
| [`stl/body.stl`](stl/body.stl) | The robot's body: head with the screen window, chest, arms and feet | 85.4 × 54.5 × 22.4 | 1 |
| [`stl/back-cover.stl`](stl/back-cover.stl) | The back cover, which snaps into the body | 45.2 × 37.1 × 16.3 | 1 |
| [`stl/button-1.stl`](stl/button-1.stl) | Button (one of two) | 7.3 × 8.6 × 4.1 | 1 |
| [`stl/button-2.stl`](stl/button-2.stl) | The other button (the same shape) | 7.3 × 8.6 × 4.1 | 1 |
| [`step/key-buddy-case.step`](step/key-buddy-case.step) | All four parts, assembled, as editable solids | 85.4 × 54.5 × 22.4 | For remixing |

The STL files are closed, watertight meshes. They keep the positions the parts have in the assembled robot, so lay each one flat in your slicer before printing (see below). Use the STEP file to change the design in Fusion 360, FreeCAD, Onshape or SolidWorks.

## Print settings

These are starting points for FDM printers with a 0.4 mm nozzle.

| Setting | Value |
|---|---|
| Material | Clear or frosted **PETG** for the see-through Key Buddy look; PLA works too |
| Layer height | 0.20 mm (0.12–0.16 mm for smoother bevels and buttons) |
| Walls | 3 (1.2 mm) |
| Infill | 15–20 % gyroid |
| Supports | Body only, and only where your slicer needs them (screen ledge, side slots) |

How to lay the parts on the bed:
- **Body:** front face down for the cleanest front, or back face down for fewer supports inside.
- **Back cover:** flat outer face down. It needs few or no supports.
- **Buttons:** flat top face down, no supports. Add a 3–5 mm brim if they don't stick.

## Assembly

1. Drop the two buttons into the button holes from inside the body.
2. Seat the board, the OLED in the head window, the speaker and the battery (the parts list is in the [main README](../README.md#build-it-with-the-waveshare-board)).
3. Check that both buttons move freely and press the board's buttons.
4. Snap the back cover in. No screws or glue needed.

If a button sticks, sand off the small lip at its base ("elephant's foot") or print it with a slower first layer.

## Show us your print

Post your build in our [Discord](https://discord.gg/DgcJ95b4z) or tag [@botacleofficial](https://www.instagram.com/botacleofficial/). Remixes (new shapes, colors, costumes of your own design) are welcome.

## License

[CC BY-NC-SA 4.0](LICENSE.md): free to download, print, remix and share with credit, but not for sale. Please credit "Key Buddy shell by Botacle" with a link to this repository. The firmware in this repository has its own license (MIT); because these shell files can't be sold, their license isn't an open-source license.
