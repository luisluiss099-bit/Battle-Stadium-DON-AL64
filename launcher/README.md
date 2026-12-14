# Battle Stadium D.O.N — launcher Android (ARMSX2)

APK que roda a **cópia original** do jogo (ISO, BIN, CHD ou CSO) usando o ARMSX2, emulador de PS2 de código aberto (GPL-3.0) baseado no PCSX2. Nada do jogo vai no APK nem no repositório.

## Como funciona

O ícone **Battle Stadium D.O.N** abre a tela inicial do jogo (arte própria), não a do emulador:

- **JOGAR** inicia o jogo direto no ARMSX2, sem passar pelas telas dele.
- **Arquivos do seu console:** na primeira vez, escolha a **ISO** e a **BIOS do seu PS2**.
  - A ISO é conferida pelo `SYSTEM.CNF` (serial **SLPS_256.75**). Se for outro jogo ou um formato compactado, a tela pergunta antes de continuar.
  - A BIOS é conferida (tamanho e tabela ROMDIR) e copiada para a pasta interna de BIOS do ARMSX2. Com BIOS e jogo no lugar, o ARMSX2 pula o próprio assistente.
- **Gráficos e controles** (toque para alternar): renderizador (Vulkan/OpenGL/Automático), resolução (1x a 4x; padrão 2x), proporção (4:3, 16:9 esticado, tela cheia), pular quadros, mostrar FPS e botões na tela (PlayStation, Xbox, Nintendo). Os gráficos ficam nas configurações por jogo do ARMSX2 (`config.game.SLPS-25675`). Os botões ficam na skin ativa.
- O aviso "You are using ARMSX2…" começa desligado nesta edição, com autorização dos desenvolvedores do ARMSX2. Dá para religar em Pausa → Configurações → Overlay.

- **Menu de pausa:** usa o tema D.O.N (vermelho escuro e dourado, padrão do app, listado como "D.O.N" em Aparência) e não tem a opção "Trocar disco", porque o jogo é de um disco só.

A BIOS **não** vem embutida: é software da Sony e não pode ser distribuída no APK. Cada pessoa usa o dump do próprio console.

**Marca Android Legacy:** o logo hexagonal AL e as cores da marca (ciano `#64E4DC`, roxo `#AD8AFF`, azul-marinho `#14212C`, âmbar `#F5C45F`) vêm do site `android-legacy-site` do autor. Eles aparecem no fundo da tela inicial, no selo do ícone, nos painéis de opções e na assinatura "Android Legacy Project".

A arte (ícone e fundo) é original, feita por `tools/make_art.py`: arena, explosão de energia e o título em texto. Não usa a capa, o logotipo nem os personagens do jogo, que são protegidos. As skins de botões vêm de `tools/make_skins.py`.

## Arquivos

- `ARMSX2_REF` — versão do ARMSX2 usada (tag `3.0.3`).
- `apply.py` — aplica a launcher num checkout do ARMSX2. Falha com mensagem clara se o upstream mudar.
- `overlay/` — Activity da launcher (`DonLauncherActivity.kt`) e o ícone original.
- `../.github/workflows/launcher-apk.yml` — build no GitHub Actions.

## Gerar o APK

Suba esta pasta e o workflow para o repositório. Em **Actions → DON launcher APK (ARMSX2) → Run workflow**. Quando terminar (cerca de 1 a 2 horas na primeira vez), baixe o artefato `Battle-Stadium-DON-PS2-Android-arm64` e instale o APK.

Local (Linux com Android SDK, NDK 29.0.14206865, CMake 3.31.6 e Rust):

    git clone --depth 1 --branch 3.0.3 --recurse-submodules https://github.com/ARMSX2/ARMSX2 armsx2
    python3 launcher/apply.py armsx2
    cd armsx2/platforms/android
    python3 app/src/main/cpp/3rdparty/shaderc/utils/git-sync-deps
    rustup target add aarch64-linux-android
    ./gradlew :app:assembleGithubRelease -Parmsx2.applicationId=org.androidlegacy.don.ps2 "-Parmsx2.appLabel=Battle Stadium D.O.N"

## Licença

O APK é um trabalho derivado do ARMSX2/PCSX2, portanto é **GPL-3.0**: o código-fonte da launcher (esta pasta) deve continuar público junto com o APK. O APK sai assinado com chave de debug, para instalação manual. Projeto não oficial, sem vínculo com os detentores dos direitos do jogo.
