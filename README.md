<p align="center">
  <img src="images/cover.jpg" alt="Well Dweller" width="100%">
</p>

<h1 align="center">Well Dweller FPS Unlock</h1>

<h3 align="center">
  <a href="https://github.com/Vevo999/well-dweller-fps-unlock/raw/main/WellDweller-FPS-Unlock.zip">⬇ Download / Baixar (.zip)</a>
</h3>

<p align="center">
  <b><a href="#english">English</a></b> · <b><a href="#português">Português</a></b>
</p>

---

## English

An FPS unlock mod for [**Well Dweller**](https://store.steampowered.com/app/3699590/Well_Dweller/) on PC. The game normally runs at 60 FPS. This mod draws extra frames above 60 while the game keeps its original speed.

### What it does

- **Unlocks the frame rate.** Use the automatic limit, set your own (120, 144, 165, 240...), or run with no limit.
- **Includes an FPS limiter for VRR (G-Sync / FreeSync).** By default it reads your monitor's refresh rate and limits the game to 5% below it. A 144 Hz monitor gives about 137 FPS. VRR must be turned on in your monitor and graphics driver.
- **Keeps the game speed the same.** Enemies, attacks, timers and random events still run at the original 60 steps per second.
- **Smooths the motion.** Characters, camera and scenery are interpolated between game steps, so extra frames show real movement and not repeated images.
- **Calculates player movement more often.** The player's movement and collision can run at 120 or 240 times per second, with the same running speed and jump height as the original.
- **Leaves the game files alone.** It adds two files to the game folder and replaces nothing.

### Install

1. Close the game.
2. [**Download the mod (.zip)**](https://github.com/Vevo999/well-dweller-fps-unlock/raw/main/WellDweller-FPS-Unlock.zip) and extract it.
3. Put `version.dll` and `wdfps.ini` in the game folder, next to `WellDweller.exe`. On Steam: right-click the game > **Manage** > **Browse local files**.
4. Start the game.

To check that it is working, look for a file named `wdfps.log` in the game folder. It should start with `Active`.

**Uninstall:** delete `version.dll`, `wdfps.ini` and `wdfps.log`.

### Settings (`wdfps.ini`)

| Option | Values | What it does |
|---|---|---|
| `Limit` | `auto`, `0`, or 30 and above | FPS limit. `auto` (default) is 5% below the refresh rate of the monitor the game is on. `0` means no limit. Decimals are accepted. |
| `VSync` | `0`, `1` | `0` (default) keeps the game's VSync off, for use with VRR. `1` follows the VSync option in the game. |
| `Physics` | `60`, `120`, `240` | How many times per second the player's movement and collision are calculated. `60` is the original. |
| `Interpolate` | `0`, `1` | `1` smooths motion between game steps. |
| `Log` | `0`, `1` | `1` writes FPS, frame times and game speed to `wdfps.log` every 5 seconds. |

Restart the game after changing a setting.

### Good to know

- Made for the 64-bit Windows version **1.0.2.0**. On an unsupported version the mod does nothing and says so in `wdfps.log`.
- If your monitor has no VRR, or VRR is turned off, you may see tearing. In that case, set `VSync=1` and turn VSync on in the game.
- The FPS limiter is new and has not been tested on a VRR monitor yet.
- Fixed on December 23, 2026: the player could keep sliding without moving their legs after a dash. If you downloaded the mod before that, download it again. The fix passed our tests but is still being confirmed in normal play.
- Particles are not smoothed and still move at 60.
- With `Physics=120` or `240`, the player can stop about 8 pixels closer to a wall than in the original.
- A full playthrough has not been tested yet. If something looks wrong, open an issue and say which room you were in.

### Build from source

Install MinGW-w64 (`apt install g++-mingw-w64-x86-64`) and run `sh src/build.sh`.

---

## Português

Um mod que destrava o FPS de [**Well Dweller**](https://store.steampowered.com/app/3699590/Well_Dweller/) no PC. O jogo normalmente roda a 60 FPS. Este mod desenha quadros extras acima de 60, e o jogo continua na velocidade original.

### O que ele faz

- **Destrava o FPS.** Use o limite automático, escolha o seu (120, 144, 165, 240...) ou jogue sem limite.
- **Tem limitador de FPS para VRR (G-Sync / FreeSync).** Por padrão, ele lê a taxa de atualização do monitor e limita o jogo a 5% abaixo dela. Um monitor de 144 Hz fica em cerca de 137 FPS. O VRR precisa estar ligado no monitor e no driver da placa de vídeo.
- **Mantém a velocidade do jogo.** Inimigos, ataques, tempos e eventos aleatórios continuam nos 60 passos por segundo do original.
- **Suaviza o movimento.** Personagens, câmera e cenário são interpolados entre os passos do jogo, então os quadros extras mostram movimento real, e não imagens repetidas.
- **Calcula o movimento do personagem mais vezes.** O movimento e a colisão do personagem podem rodar 120 ou 240 vezes por segundo, com a mesma velocidade de corrida e altura de pulo do original.
- **Não altera os arquivos do jogo.** Ele adiciona dois arquivos à pasta do jogo e não substitui nenhum.

### Como instalar

1. Feche o jogo.
2. [**Baixe o mod (.zip)**](https://github.com/Vevo999/well-dweller-fps-unlock/raw/main/WellDweller-FPS-Unlock.zip) e extraia.
3. Coloque `version.dll` e `wdfps.ini` na pasta do jogo, ao lado de `WellDweller.exe`. Na Steam: clique com o botão direito no jogo > **Gerenciar** > **Explorar arquivos locais**.
4. Abra o jogo.

Para conferir se funcionou, procure o arquivo `wdfps.log` na pasta do jogo. Ele deve começar com `Active`.

**Para desinstalar:** apague `version.dll`, `wdfps.ini` e `wdfps.log`.

### Configurações (`wdfps.ini`)

| Opção | Valores | O que faz |
|---|---|---|
| `Limit` | `auto`, `0`, ou 30 para cima | Limite de FPS. `auto` (padrão) fica 5% abaixo da taxa de atualização do monitor onde o jogo está. `0` significa sem limite. Aceita decimais. |
| `VSync` | `0`, `1` | `0` (padrão) mantém o VSync do jogo desligado, para usar com VRR. `1` segue a opção de VSync do jogo. |
| `Physics` | `60`, `120`, `240` | Quantas vezes por segundo o movimento e a colisão do personagem são calculados. `60` é o original. |
| `Interpolate` | `0`, `1` | `1` suaviza o movimento entre os passos do jogo. |
| `Log` | `0`, `1` | `1` grava o FPS, o tempo dos quadros e a velocidade do jogo em `wdfps.log` a cada 5 segundos. |

Reinicie o jogo depois de mudar uma configuração.

### Bom saber

- Feito para a versão **1.0.2.0** do jogo, Windows 64 bits. Em uma versão não suportada, o mod não faz nada e avisa no `wdfps.log`.
- Se o monitor não tem VRR, ou se o VRR está desligado, a imagem pode aparecer cortada (tearing). Nesse caso, use `VSync=1` e ligue o VSync no jogo.
- O limitador de FPS é novo e ainda não foi testado em um monitor com VRR.
- Corrigido em 23 de dezembro de 2026: o personagem podia continuar deslizando sem mexer as pernas depois de um dash. Se você baixou o mod antes disso, baixe de novo. A correção passou nos nossos testes, mas ainda está sendo confirmada em jogo normal.
- As partículas não são suavizadas e continuam a 60.
- Com `Physics=120` ou `240`, o personagem pode parar cerca de 8 pixels mais perto de uma parede do que no original.
- O jogo ainda não foi testado do começo ao fim com o mod. Se algo parecer errado, abra uma issue e diga em qual sala você estava.

### Compilar o código

Instale o MinGW-w64 (`apt install g++-mingw-w64-x86-64`) e rode `sh src/build.sh`.

---

<sub>Unofficial fan-made mod, not affiliated with the developers or publisher of Well Dweller. The cover art and the game belong to their owners. No game files are included. · Mod não oficial, feito por fã, sem ligação com os desenvolvedores ou a distribuidora de Well Dweller. A arte da capa e o jogo pertencem aos seus donos. Nenhum arquivo do jogo está incluído.</sub>
