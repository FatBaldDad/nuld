# NULD — un lanzador de juegos para PlayStation 2

[English](README.md) · **Español** · [Português](README.pt-BR.md)

NULD es un launcher que corre en una PS2 real. Muestra tus juegos con sus portadas, los inicia con
[Neutrino](https://github.com/rickgaiser/neutrino) y suma lo que tiene el menú de una consola moderna: portadas que
descarga la propia consola, iconos 3D de las partidas guardadas, memory cards virtuales por juego, un menú dentro del
juego, juegos servidos desde un servidor de casa y RetroAchievements en hardware real. En inglés, español y portugués.

**Sitio web, capturas y videos:** https://danielnuld.github.io/nuld/
**Videos:** [tráiler](https://youtu.be/w4V8aKWTCJw) · [guía de configuración](https://youtu.be/eqTNBGMIEXo)
**Descarga:** [última versión](https://github.com/danielnuld/nuld/releases/latest)

Se llamaba ORBIT hasta la v1.1. Al actualizar se conserva todo: el primer arranque mueve `orbit/` a `nuld/`, mantiene
actualizado `BOOT/ORBIT.ELF` junto al nuevo `BOOT/NULD.ELF` y sigue usando `VMC/ORBIT.bin` como memory card
compartida.

![Pantalla principal](site/img/home-carousel.jpg)

## Funciones

- **Tres vistas** de tu biblioteca (carrusel, cuadrícula, lista) a 60 cuadros por segundo, con filtros (Todo, Favoritos,
  PS2, PS1, Apps) y una pantalla de carga animada. Medido en la consola: un cuadro mediano tarda menos de 5 ms de los
  16.7 ms disponibles.
- **Portadas descargadas por la PS2**, por HTTPS desde [xlenore/ps2-covers](https://github.com/xlenore/ps2-covers),
  decodificadas y con tramado en la consola, y guardadas en la USB. Sin pasar por la PC.
- **Iconos 3D de las partidas**: la partida más reciente de cada juego, leída de la memory card, girando en la ficha
  del juego.
- **Todos los orígenes que conoce Neutrino**: USB, disco duro interno (exFAT o HD Loader), MX4SIO, iLink, MMCE,
  UDPBD y un **servidor de juegos en casa** (udpfs + el servicio de catálogo de NULD) cuyos juegos aparecen al
  instante y conservan todas las funciones.
- **Memory cards virtuales**, una por juego (o una compartida), creadas la primera vez que juegas, en el mismo
  dispositivo del juego.
- **Opciones por juego** (△): modo de video forzado a 480p o 1080i, modos de compatibilidad, memory card, cada uno explicado en pantalla. Sin 720p:
  el GS solo escala líneas por números enteros, así que las ~448 líneas de un juego saldrían aplastadas o recortadas;
  1080i es lo que mejor llena un televisor HD.
- **Favoritos**: marca un juego desde su panel △ (también juegos de PS1 y apps) y el filtro FAV los reúne.
- **Ajustes desde el móvil o el PC**: la pestaña MÓVIL del panel de configuración (START, con la red conectada)
  muestra una dirección y un código QR. Ábrela en un móvil o PC de la misma red para cambiar cualquier ajuste,
  marcar favoritos y elegir las opciones de cada juego; los cambios se ven en la tele y se guardan al momento.
  Consulta [Configuración web](https://github.com/danielnuld/nuld/wiki/Web-Config-es) en la wiki.
- **Televisores CRT**: el menú es 720p, que un CRT muestra como pantalla negra. Presiona **L2+R2** a la vez (funciona
  sin ver la pantalla) para cambiarlo a 480i (576i en consolas PAL) y de vuelta; se guarda como `[video] pantalla` en
  `config.ini`. En 480i los juegos también van por defecto en su modo nativo.
- **Menú dentro del juego**: mantén L1+L2+R1+R2+START+SELECT en cualquier juego para pausarlo y reiniciar o apagar;
  además hay combinaciones directas para reiniciar y apagar (In Game Reset).
- **RetroAchievements en la consola**: el launcher identifica cada juego (hash compatible con rcheevos), muestra
  cuántos logros tiene (○ abre la lista completa con tu progreso), y mientras juegas un agente dentro del juego envía
  su memoria al cliente [xeRAbora](https://github.com/hacan359/xerabora) de tu red de casa, que desbloquea los logros
  en tu perfil.
- **Discos, PS1 y aplicaciones**: inicia el disco de la unidad, juegos de PS1 con POPStarter y homebrew desde `APPS/`.
- **Inglés, español o portugués (Brasil)** (`config.ini [ui] idioma`), incluidos el menú dentro del juego y los comentarios del archivo de
  configuración.
- Aplicación complementaria: [NULD Jellyfin](https://github.com/danielnuld/nuld-jellyfin), tu biblioteca de
  Jellyfin en la PS2.

## Inicio rápido

1. **Copia** el contenido del zip de la versión a la raíz de una USB en FAT32 o exFAT: `launcher.elf` y `neutrino/`.
   Pon tus ISOs de PS2 en `DVD/` (y los juegos en CD en `CD/`). También sirven archivos ZSO, que ocupan menos
   (`maxcso --format=zso --block=2048`: bloques de 2048 bytes, como para OPL).
2. **Inicia** `mass0:/launcher.elf` desde uLaunchELF o FreeMcBoot (por ejemplo, como autoarranque de FMCB).
3. **Configura**: el primer arranque abre el asistente de configuración (START lo vuelve a abrir): idioma, orígenes de
   juegos, memory card, video, red, la memory card para `BOOT/NULD.ELF` y cómo lo inicia FreeMcBoot 1.966
   (autoarranque, un botón o su menú; el `FREEMCB.CNF` original se guarda como `.bak`). Todos los ajustes también
   están en `nuld/config.ini`, comentados.
4. **Juega**: elige un juego y presiona ✕.

Opcional:
- **Portadas**: conecta el cable de red; las portadas que falten se descargan al arrancar. Si ves "SIN DNS", pon
  `[red] dns = 1.1.1.1` en config.ini. Tus propias portadas: `python3 tools/covers.py IN_DIR OUT_DIR` (numpy, Pillow)
  convierte archivos PNG/JPG nombrados por serial (`SLUS-21376.png`) en el par `.c16` que va en `mass0:/covers/`.
- **Volver a NULD desde un juego**: con FMCB configurado para iniciar automáticamente `BOOT/NULD.ELF` (lo hace el
  asistente), "Reiniciar" en el menú dentro del juego te trae de vuelta.
- **MemCard PRO 2 / SD2PSX**: cambian a la memory card del propio juego cuando un juego arranca. Para guardar ahí en
  lugar de en la memory card virtual de la USB, pon la memory card del juego en `fisica` (△, o
  `[memorycard] modo = fisica` para todos los juegos).
- **Logros**: ejecuta el cliente xeRAbora (con la sesión iniciada en tu cuenta de RetroAchievements) en una PC o
  servidor de la misma red. Usa la [v0.1.0-alpha.9](https://github.com/hacan359/xerabora/releases/tag/v0.1.0-alpha.9),
  la versión con la que se prueba NULD: xeRAbora está en desarrollo activo y las versiones más nuevas pueden cambiar el
  protocolo.
- **Servidor de juegos en casa**: en una máquina Linux, ejecuta `udpfs_server.py` de Neutrino y `server/nuld_catalog.py`
  de NULD (zip, `server/`) sobre `<root>/DVD`; pon `[juegos] origen = usb, udpfs` y `servidor = <IP del servidor>`.
  Usa cable. También sirve archivos ZSO (`maxcso --format=zso --block=2048`), que descomprime el servidor
  (`--enable-compression`, `lz4` de Python). Cualquier otro servidor udpfs (Server2PS2, ...): deja `servidor` vacío y pon una `[red] ip` fija; en ese
  caso no hay portadas ni logros por red.
- **Desde un MMCE en vez de una USB** (SD2PSX, MemCard PRO 2): copia los mismos archivos a la SD de la tarjeta e
  inicia `mmce0:/launcher.elf` (apunta el autoarranque de FMCB directo a él). La configuración, las portadas y Neutrino
  viven en la tarjeta; los juegos de PS1 necesitan NULD en una USB; MX4SIO no se puede usar a la vez.
- **Estado**: SELECT muestra cada origen de juegos (juegos encontrados, o por qué falló) y la red.

La guía completa está en el [sitio web](https://danielnuld.github.io/nuld/#guide) y en el video de configuración.

## Requisitos

- Una PS2 que pueda correr homebrew (FreeMcBoot o similar). Probado en una slim SCPH-75001.
- Una USB (FAT32; exFAT para ISOs de más de 4 GB).
- Red (opcional): Ethernet integrada en los modelos slim, el adaptador de red en los fat. Por cable.

## Compilación

Toolchain: [ps2dev](https://github.com/ps2dev/ps2dev) v2.0 (con los ports de wolfSSL y libjpeg) en Linux o WSL.

```
./build.sh                       # launcher.elf
./build.sh test                  # autopruebas en el host
tools/build_neutrino.sh          # el fork de Neutrino: neutrino.elf, ee_core.elf, raagent.irx (dist/neutrino)
./build.sh nuld_hash             # el ayudante del servidor de juegos (estático)
```

Estructura: `src/` el launcher (`launcher.c` es `main`; un archivo por parte: config, saves, covers, games, views,
home, launch...), `src/data/` fuentes, arte de la interfaz y logo generados por `tools/font.py`, `ui_art.py` y
`logo.py`, `boot/` el arrancador de la memory card y el cargador que inicia Neutrino, `assets/` los sonidos y fuentes
de los que salen, `tools/` scripts de publicación y del servidor, `site/` el sitio web, `docs/` guías y notas de las
versiones (`docs/releases/`).

Más en la [wiki](https://github.com/danielnuld/nuld/wiki/Home-es) (configuración, orígenes, servidor, arquitectura,
publicación de versiones). Para contribuir, consulta [CONTRIBUTING.es.md](CONTRIBUTING.es.md); todas las personas que
participan siguen el [Código de Conducta](CODE_OF_CONDUCT.es.md).

## Créditos

- [Neutrino](https://github.com/rickgaiser/neutrino) de Maximus32 (AFL-3.0), que carga los juegos; NULD incluye un
  fork con el menú dentro del juego y el agente de logros (`third_party/neutrino-igr`, AFL-3.0).
- [Open PS2 Loader](https://github.com/ps2homebrew/Open-PS2-Loader) (AFL-3.0): la técnica de In Game Reset.
- [xeRAbora](https://github.com/hacan359/xerabora) (cliente MIT): el protocolo de RetroAchievements y el cliente de PC;
  [rcheevos](https://github.com/RetroAchievements/rcheevos) (MIT): el algoritmo de hash.
- [ps2sdk](https://github.com/ps2dev/ps2sdk), wolfSSL, libjpeg; portadas de
  [xlenore/ps2-covers](https://github.com/xlenore/ps2-covers); fuentes Unbounded, Sora, Space Mono (SIL OFL).
- Desarrollado con [Claude Code](https://claude.com/claude-code) (Anthropic) como asistente de programación, con los
  plugins OpenSpec, Ponytail y CodeGraph.

## Licencia

GPL-3.0 (el launcher enlaza estáticamente wolfSSL, GPL-3.0+). El fork de Neutrino en `third_party/neutrino-igr` es
AFL-3.0, como Neutrino.
