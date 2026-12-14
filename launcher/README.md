# Battle Stadium D.O.N — launcher Android (ARMSX2)

APK que roda a **cópia original** do jogo (ISO, BIN, CHD ou CSO) usando o ARMSX2, emulador de PS2 de código aberto (GPL-3.0) baseado no PCSX2. Nada do jogo vai no APK nem no repositório.

## Como funciona

1. O ícone **Battle Stadium D.O.N** abre a tela do jogo (não a do emulador).
2. Na primeira vez, você escolhe a **ISO** e a **BIOS do seu PS2** nessa mesma tela.
   - A ISO é conferida pelo `SYSTEM.CNF` (serial **SLPS_256.75**). Se for outro jogo ou um formato compactado, a tela pergunta antes de continuar.
   - A BIOS é conferida (tamanho e tabela ROMDIR) e copiada para a pasta interna de BIOS do ARMSX2. Com BIOS e jogo no lugar, o ARMSX2 pula o próprio assistente de configuração.
3. O jogo abre direto, e nas próximas vezes basta tocar no ícone.
4. Segure o ícone → **Trocar ISO/BIOS** para escolher outros arquivos.
5. **Botões na tela:** na tela do D.O.N, o botão "Botões na tela" alterna entre PlayStation (padrão), Xbox (A/B/X/Y) e Nintendo (B/A/Y/X). No jogo, também dá para trocar em Pausa → Configurações → Skins. As imagens são originais, geradas por `tools/make_skins.py`.

O aviso "You are using ARMSX2…" que aparece ao iniciar o jogo é mantido no build, a pedido dos desenvolvedores do ARMSX2. Cada jogador pode desligar em Pausa → Configurações → Overlay.

A BIOS **não** vem embutida: é software da Sony e não pode ser distribuída no APK. Cada pessoa usa o dump do próprio console.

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
