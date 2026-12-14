#!/usr/bin/env python3
"""Aplica a launcher Battle Stadium D.O.N sobre um checkout do ARMSX2.

Uso: python3 launcher/apply.py <caminho-do-checkout-armsx2>

- copia launcher/overlay/ para platforms/android/app/src/main/
- torna DonLauncherActivity a Activity do ícone (tira LAUNCHER da BootSplashActivity)
- desliga o atualizador automático do ARMSX2 (senão ele ofereceria o APK do emulador puro)
- registra as skins de botões "Xbox" e "Nintendo" (overlay/assets/controller_skins)
- tira "Trocar disco" dos menus de pausa e aplica o tema D.O.N (vermelho escuro + dourado)

Cada troca precisa acontecer exatamente uma vez; se o ARMSX2 mudar, o script falha
com uma mensagem clara em vez de gerar um APK quebrado.
"""
import pathlib
import shutil
import sys

HERE = pathlib.Path(__file__).resolve().parent


def replace_once(path: pathlib.Path, old: str, new: str) -> None:
    text = path.read_text(encoding="utf-8")
    count = text.count(old)
    if count != 1:
        sys.exit(f"apply.py: esperado 1 trecho em {path}, encontrado {count}:\n{old}")
    path.write_text(text.replace(old, new), encoding="utf-8")


def main() -> None:
    if len(sys.argv) != 2:
        sys.exit(__doc__)
    root = pathlib.Path(sys.argv[1]).resolve()
    app = root / "platforms/android/app"
    main_dir = app / "src/main"
    if not (main_dir / "AndroidManifest.xml").is_file():
        sys.exit(f"apply.py: {root} não parece um checkout do ARMSX2")

    # 1. arquivos novos / ícone
    for src in (HERE / "overlay").rglob("*"):
        if src.is_file():
            dst = main_dir / src.relative_to(HERE / "overlay")
            dst.parent.mkdir(parents=True, exist_ok=True)
            shutil.copy2(src, dst)
            print("overlay:", dst.relative_to(root))

    # 2. manifesto
    manifest = main_dir / "AndroidManifest.xml"
    replace_once(
        manifest,
        """            android:theme="@style/Theme.ARMSX2.Boot">
            <intent-filter>
                <action android:name="android.intent.action.MAIN" />
                <category android:name="android.intent.category.LAUNCHER" />
                <category android:name="android.intent.category.GAME" />
            </intent-filter>""",
        """            android:theme="@style/Theme.ARMSX2.Boot">""",
    )
    replace_once(
        manifest,
        """        <activity
            android:name=".BootSplashActivity\"""",
        """        <!-- Battle Stadium D.O.N: tela de entrada do port (pede a ISO uma vez e abre o jogo). -->
        <activity
            android:name="com.armsx2.don.DonLauncherActivity"
            android:exported="true"
            android:screenOrientation="sensorLandscape"
            android:configChanges="keyboard|keyboardHidden|orientation|screenLayout|uiMode|screenSize|smallestScreenSize"
            android:theme="@android:style/Theme.Material.NoActionBar.Fullscreen">
            <intent-filter>
                <action android:name="android.intent.action.MAIN" />
                <category android:name="android.intent.category.LAUNCHER" />
                <category android:name="android.intent.category.GAME" />
            </intent-filter>
        </activity>

        <activity
            android:name=".BootSplashActivity\"""",
    )

    # 3. sem atualizador do emulador puro no flavor github
    replace_once(
        app / "build.gradle.kts",
        """            buildConfigField("boolean", "STORAGE_ALL_FILES", "true")
            // In-app GitHub-release updater.""",
        """            buildConfigField("boolean", "STORAGE_ALL_FILES", "true")
            // DON launcher: updater off (it would offer the plain ARMSX2 APK).
            // In-app GitHub-release updater.""",
    )
    replace_once(
        app / "build.gradle.kts",
        """            buildConfigField("boolean", "IN_APP_UPDATER", "true")""",
        """            buildConfigField("boolean", "IN_APP_UPDATER", "false")""",
    )
    # 4. estilos de botões da launcher (Xbox / Nintendo) como skins embutidas do ARMSX2
    replace_once(
        main_dir / "java/com/armsx2/ControllerSkinStore.kt",
        """        BuiltinSkin("builtin:nethersx2_old", "NetherSX2 Old", "controller_skins/nethersx2_old"),""",
        """        BuiltinSkin("builtin:nethersx2_old", "NetherSX2 Old", "controller_skins/nethersx2_old"),
        BuiltinSkin("builtin:don_xbox", "Estilo Xbox (A/B/X/Y)", "controller_skins/don_xbox"),
        BuiltinSkin("builtin:don_nintendo", "Estilo Nintendo (B/A/Y/X)", "controller_skins/don_nintendo"),""",
    )
    # 5. sem "Trocar disco" nos menus de pausa (o jogo tem um disco só)
    replace_once(
        main_dir / "java/com/armsx2/ui/emulation/EmulationMenuScreen.kt",
        """        MenuAction(str("action.swapDisc"), str("action.swapDisc.detail"), "⏏", null, key = "swapDisc", action = DiscSwap::open),\n""",
        """        // DON: "Trocar disco" removido (jogo de um disco só).\n""",
    )
    replace_once(
        main_dir / "java/com/armsx2/ui/ps2/Ps2InGame.kt",
        """        rows["swapDisc"] = listOf(Ps2Node.Action("ingame.disc", swapWord) { com.armsx2.ui.emulation.DiscSwap.open() })\n""",
        """        // DON: "Trocar disco" removido (jogo de um disco só).\n""",
    )

    # 6. tema D.O.N (vermelho escuro + dourado) no lugar do "Vermelho", e padrão do app
    theme = main_dir / "java/com/armsx2/ui/theme/Theme.kt"
    replace_once(
        theme,
        """private val RedScheme = tintedDark(
    accent = Color(0xFFFF9A90), accentContainer = Color(0xFF6B2B26), onAccentContainer = Color(0xFFFFDAD5),
    background = Color(0xFF190F0E), surface = Color(0xFF211513), surfaceRaised = Color(0xFF2F1E1B),
    outline = Color(0xFF503533),
)""",
        """// DON: cores da edição Battle Stadium D.O.N (mesma paleta da tela inicial e do ícone).
private val RedScheme = tintedDark(
    accent = Color(0xFFFFC94A), accentContainer = Color(0xFF8A2A10), onAccentContainer = Color(0xFFFFE7B0),
    background = Color(0xFF1A0505), surface = Color(0xFF2A0A08), surfaceRaised = Color(0xFF3A100C),
    outline = Color(0xFF6B2A1E),
)""",
    )
    replace_once(
        theme,
        """MainActivityRuntime.prefs.getString(PreferenceKey, ThemeMode.System.name)""",
        """MainActivityRuntime.prefs.getString(PreferenceKey, ThemeMode.Red.name)""",
    )
    replace_once(
        main_dir / "assets/i18n/pt-BR.json",
        """ "app.theme.red": "Vermelho",""",
        """ "app.theme.red": "D.O.N (vermelho e dourado)",""",
    )
    print("apply.py: launcher DON aplicada")


if __name__ == "__main__":
    main()
