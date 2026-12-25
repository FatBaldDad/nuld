The first release built from community pull requests: in-game 480p switches work with the in-game menu on, server
games show their save icons without achievements, clearer English text and a new small font.

<!-- notice
en: In-game 480p switches work with the menu on.
en: Server games' save icons without achievements.
en: Clearer English text, new small font.
es: El cambio a 480p dentro del juego funciona con el menú.
es: Íconos de guardado de juegos del servidor sin logros.
es: Textos en inglés más claros y nueva fuente pequeña.
pt: A troca para 480p no jogo funciona com o menu ativo.
pt: Ícones de save dos jogos do servidor sem conquistas.
pt: Textos em inglês mais claros e nova fonte pequena.
-->

## Thanks

This release is the work of people who use NULD and sent their fixes. Thank you!

- **@MGThePro**: the in-game 480p switch fix (#87) and the save icons of server games without achievements (#82).
- **@KliffDesaix**: the English interface text rewritten in plain English (#92) and the Fira Mono Bold font (#94).

## Fixed

- **Switching a game to 480p or 576p with the in-game menu on lost the picture.** With the menu on and no video mode
  forced, NULD's Neutrino recorded the game's display writes but did not let the game's own mode change through, so
  the picture never came back after an in-game 480i to 480p toggle. The mode change now reaches the console as the
  game asked. Tested on Beyond Good & Evil, Burnout 3 and Burnout Revenge (#85, #87).
- **A server game's save icon only showed with achievements on.** With `[logros] activos = no`, every game from the
  game server showed the placeholder icon. The saves card and its 3D icon now load either way. Launching a game also
  waits for a card being read from the server, so no connection is left open under the game (#82).

## Changed

- **Clearer English text.** About a hundred of the English menu texts are shorter and plainer, for example
  **In-game restart** instead of *Restart from a game*, and **Sources** instead of *Games from*. The Spanish and
  Portuguese texts did not change (#92).
- **The small mono text uses Fira Mono Bold** instead of IBM Plex Mono Regular: easier to read on a TV, same size and
  the same characters (#94).

## Updating

With the network cable in, START at the update notice. Otherwise copy `launcher.elf` and `neutrino/` from the zip over
the ones on your drive (`neutrino/modules/ee_core.elf` changed).
