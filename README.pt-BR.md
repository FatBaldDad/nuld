# NULD — um launcher de jogos para o PlayStation 2

[English](README.md) · [Español](README.es.md) · **Português**

NULD é um launcher que roda num PS2 de verdade. Ele lista seus jogos com as capas, inicia-os pelo
[Neutrino](https://github.com/rickgaiser/neutrino) e acrescenta o que um menu de console moderno tem: capas baixadas
pelo próprio console, ícones 3D dos saves, memory cards virtuais por jogo, um menu dentro do jogo, jogos servidos de um
servidor da casa e RetroAchievements no hardware real. Em inglês, espanhol e português.

**Site, capturas de tela e vídeos:** https://danielnuld.github.io/nuld/
**Vídeos:** [trailer](https://youtu.be/w4V8aKWTCJw) · [guia de configuração](https://youtu.be/eqTNBGMIEXo)
**Download:** [versão mais recente](https://github.com/danielnuld/nuld/releases/latest)

Chamava-se ORBIT até a v1.1. Atualizar mantém tudo: a primeira inicialização move `orbit/` para `nuld/`, mantém
`BOOT/ORBIT.ELF` atualizado ao lado do novo `BOOT/NULD.ELF` e continua usando `VMC/ORBIT.bin` como memory card
compartilhado.

![Tela inicial](site/img/home-carousel.jpg)

## Recursos

- **Três vistas** da sua biblioteca (carrossel, grade, lista) a 60 quadros por segundo, com filtros (Tudo, Favoritos, PS2,
  PS1, Apps) e uma tela de abertura animada. Medido no console: um quadro mediano leva menos de 5 ms dos 16,7 ms
  disponíveis.
- **Capas baixadas pelo PS2**, por HTTPS de [xlenore/ps2-covers](https://github.com/xlenore/ps2-covers),
  decodificadas e com dithering no console, salvas na USB. Sem passar pelo PC.
- **Ícones 3D dos saves**: o save mais recente de cada jogo, lido do memory card, girando na ficha de detalhes.
- **Todas as origens que o Neutrino conhece**: USB, HDD interno (exFAT ou HD Loader), MX4SIO, iLink, MMCE, UDPBD e um
  **servidor de jogos da casa** (udpfs + o serviço de catálogo do NULD), cujos jogos aparecem na hora e mantêm todos
  os recursos.
- **Memory cards virtuais**, um por jogo (ou um compartilhado), criados ao jogar pela primeira vez, no próprio
  dispositivo do jogo.
- **Opções por jogo** (△): modo de vídeo forçado para 480p ou 1080i, modos de compatibilidade, memory card, cada um explicado na tela. Sem 720p:
  o GS só escala as linhas por números inteiros, então as ~448 linhas de um jogo sairiam achatadas ou cortadas; 1080i é
  o que melhor preenche uma HDTV.
- **Favoritos**: marque um jogo no painel △ (jogos de PS1 e apps também) e o filtro FAV junta todos.
- **Ajustes pelo celular ou PC**: a aba CELULAR do painel de configuração (START, com a rede conectada) mostra um
  endereço e um código QR. Abra-o num celular ou PC da mesma rede para mudar qualquer ajuste, marcar favoritos e
  escolher as opções de cada jogo; as mudanças aparecem na TV e são salvas na hora. Veja
  [Configuração web](https://github.com/danielnuld/nuld/wiki/Web-Config-pt) na wiki.
- **TVs CRT**: o menu é 720p, que uma CRT mostra como tela preta. Aperte **L2+R2** juntos (funciona sem imagem) para
  mudá-lo para 480i (576i em consoles PAL) e de volta; isso fica salvo como `[video] pantalla` no `config.ini`. Em
  480i, os jogos também passam a usar o modo nativo por padrão.
- **Menu dentro do jogo**: segure L1+L2+R1+R2+START+SELECT em qualquer jogo para pausá-lo e reiniciar ou desligar;
  além de combinações diretas para reiniciar e desligar (In Game Reset).
- **RetroAchievements no console**: o launcher identifica cada jogo (hash compatível com o rcheevos), mostra quantas
  conquistas ele tem (○ abre a lista completa com o seu progresso), e enquanto você joga um agente dentro do jogo
  transmite a memória dele ao cliente [xeRAbora](https://github.com/hacan359/xerabora) na sua rede de casa, que
  desbloqueia as conquistas no seu perfil.
- **Discos, PS1 e aplicativos**: inicia o disco que está no leitor, jogos de PS1 pelo POPStarter e homebrew de
  `APPS/`.
- **Inglês, espanhol ou português (Brasil)** (`config.ini [ui] idioma`), incluindo o menu dentro do jogo e os comentários do arquivo de
  configuração.
- Aplicativo complementar: [NULD Jellyfin](https://github.com/danielnuld/nuld-jellyfin), a sua biblioteca do
  Jellyfin no PS2.

## Início rápido

1. **Copie** o conteúdo do zip da versão para a raiz de uma USB em FAT32 ou exFAT: `launcher.elf` e `neutrino/`.
   Coloque seus ISOs de PS2 em `DVD/` (e os jogos de CD em `CD/`). Arquivos ZSO também servem e ocupam menos
   espaço (`maxcso --format=zso --block=2048`: blocos de 2048 bytes, como para o OPL).
2. **Abra** `mass0:/launcher.elf` pelo uLaunchELF ou pelo FreeMcBoot (por exemplo, como inicialização automática do
   FMCB).
3. **Configure**: a primeira inicialização abre o assistente de configuração (START o abre de novo): idioma, origens
   de jogos, memory card, vídeo, rede, o memory card para o `BOOT/NULD.ELF` e como o FreeMcBoot 1.966 o abre
   (inicialização automática, um botão ou o menu dele; o `FREEMCB.CNF` original é guardado como `.bak`). Todas as
   opções também estão em `nuld/config.ini`, comentadas.
4. **Jogue**: escolha um jogo e aperte ✕.

Opcional:
- **Capas**: conecte o cabo de rede; as capas que faltam são baixadas ao iniciar. Se você vir "Sem DNS", defina
  `[red] dns = 1.1.1.1` no config.ini. Suas próprias capas: `python3 tools/covers.py IN_DIR OUT_DIR` (numpy, Pillow)
  transforma arquivos PNG/JPG com o nome do serial (`SLUS-21376.png`) no par `.c16` que vai em `mass0:/covers/`.
- **Voltar ao NULD a partir de um jogo**: com o FMCB configurado para abrir automaticamente o `BOOT/NULD.ELF` (o
  assistente faz isso), "Reiniciar" no menu dentro do jogo traz você de volta.
- **MemCard PRO 2 / SD2PSX**: eles mudam para o memory card do próprio jogo quando um jogo inicia. Para salvar lá em
  vez de no memory card virtual da USB, defina o memory card do jogo como `fisica` (△, ou
  `[memorycard] modo = fisica` para todos os jogos).
- **Conquistas**: rode o cliente xeRAbora (conectado à sua conta do RetroAchievements) num PC ou servidor da mesma
  rede. Use a [v0.1.0-alpha.9](https://github.com/hacan359/xerabora/releases/tag/v0.1.0-alpha.9), a versão com que o
  NULD é testado: o xeRAbora está em desenvolvimento ativo e versões mais novas podem mudar o protocolo.
- **Servidor de jogos da casa**: numa máquina Linux, rode o `udpfs_server.py` do Neutrino e o
  `server/nuld_catalog.py` do NULD (zip, `server/`) sobre `<root>/DVD`; defina `[juegos] origen = usb, udpfs` e
  `servidor = <IP do servidor>`. Use cabo. Também serve arquivos ZSO (`maxcso --format=zso --block=2048`), que o
  servidor descomprime (`--enable-compression`, `lz4` do Python). Qualquer outro servidor udpfs (Server2PS2, ...): deixe `servidor` vazio e
  defina um `[red] ip` fixo; nesse caso, sem capas nem conquistas pela rede.
- **De um MMCE em vez de uma USB** (SD2PSX, MemCard PRO 2): copie os mesmos arquivos para o SD do cartão e abra
  `mmce0:/launcher.elf` (aponte a inicialização automática do FMCB direto para ele). Configuração, capas e Neutrino
  ficam no cartão; os jogos de PS1 precisam do NULD numa USB; o MX4SIO não pode ser usado junto.
- **Estado**: SELECT mostra cada origem de jogos (jogos encontrados, ou por que falhou) e a rede.

O guia completo está no [site](https://danielnuld.github.io/nuld/#guide) e no vídeo de configuração.

## Requisitos

- Um PS2 que rode homebrew (FreeMcBoot ou similar). Testado num slim SCPH-75001.
- Uma USB (FAT32; exFAT para ISOs com mais de 4 GB).
- Rede (opcional): Ethernet integrada nos modelos slim, o adaptador de rede nos fat. Com cabo.

## Compilação

Toolchain: [ps2dev](https://github.com/ps2dev/ps2dev) v2.0 (com os ports do wolfSSL e da libjpeg) no Linux ou no WSL.

```
./build.sh                       # launcher.elf
./build.sh test                  # autotestes no host
tools/build_neutrino.sh          # o fork do Neutrino: neutrino.elf, ee_core.elf, raagent.irx (dist/neutrino)
./build.sh nuld_hash             # o auxiliar do servidor de jogos (estático)
```

Organização: `src/` o launcher (`launcher.c` é o `main`; um arquivo por parte: config, saves, covers, games, views,
home, launch...), `src/data/` fontes, arte da interface e logo gerados por `tools/font.py`, `ui_art.py` e `logo.py`,
`boot/` o inicializador do memory card e o loader que inicia o Neutrino, `assets/` os sons e as fontes de onde eles
vêm, `tools/` scripts de versão e do servidor, `site/` o site, `docs/` guias e notas de versão (`docs/releases/`).

Mais na [wiki](https://github.com/danielnuld/nuld/wiki/Home-pt) (configuração, origens, servidor, arquitetura,
versões). Para contribuir, veja o [CONTRIBUTING.pt-BR.md](CONTRIBUTING.pt-BR.md); todos que participam seguem o
[Código de Conduta](CODE_OF_CONDUCT.pt-BR.md).

## Créditos

- [Neutrino](https://github.com/rickgaiser/neutrino), de Maximus32 (AFL-3.0), que carrega os jogos; o NULD inclui um
  fork com o menu dentro do jogo e o agente de conquistas (`third_party/neutrino-igr`, AFL-3.0).
- [Open PS2 Loader](https://github.com/ps2homebrew/Open-PS2-Loader) (AFL-3.0): a técnica de In Game Reset.
- [xeRAbora](https://github.com/hacan359/xerabora) (cliente MIT): o protocolo do RetroAchievements e o cliente para
  PC; [rcheevos](https://github.com/RetroAchievements/rcheevos) (MIT): o algoritmo de hash.
- [ps2sdk](https://github.com/ps2dev/ps2sdk), wolfSSL, libjpeg; capas de
  [xlenore/ps2-covers](https://github.com/xlenore/ps2-covers); fontes Unbounded, Sora, Space Mono (SIL OFL).
- Desenvolvido com o [Claude Code](https://claude.com/claude-code) (Anthropic) como assistente de programação, com os
  plugins OpenSpec, Ponytail e CodeGraph.

## Licença

GPL-3.0 (o launcher liga estaticamente o wolfSSL, GPL-3.0+). O fork do Neutrino em `third_party/neutrino-igr` é
AFL-3.0, como o Neutrino.
