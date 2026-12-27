What the game loads: models, images, sounds, fonts, materials and scenes, each named by its path from this folder. A
client refuses to start without it.

- `scenes/main.scene`: the scene the editor opens and the game loads. It holds a camera, a sun and a sky; right-click
  in the editor's Hierarchy to add the rest. For a 2D game, delete the three of them and make a **Camera 2D**.
- `fonts/`: Orbitron, for the first texts and buttons (its license is `OFL.txt`; ship it with the font). Other fonts:
  the page "Text" of the manual.
