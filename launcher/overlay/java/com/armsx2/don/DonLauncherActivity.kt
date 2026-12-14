// SPDX-License-Identifier: GPL-3.0+
// Battle Stadium D.O.N — launcher dedicada sobre o ARMSX2 (fork GPL-3.0 do PCSX2).
// Tela inicial do jogo: escolhe a ISO e a BIOS do console do próprio usuário, ajusta gráficos
// e o estilo dos botões na tela, e inicia o jogo pelo ARMSX2 sem passar pelas telas dele.
// A BIOS é copiada para a pasta interna de BIOS do ARMSX2; com BIOS + jogo no lugar, o ARMSX2
// pula o assistente de configuração (MainActivityRuntime.adoptPreparedSetup).
// Nenhum arquivo do jogo ou da BIOS é embutido no APK.

package com.armsx2.don

import android.app.Activity
import android.app.AlertDialog
import android.content.Context
import android.content.Intent
import android.graphics.Color
import android.graphics.Typeface
import android.graphics.drawable.GradientDrawable
import android.net.Uri
import android.os.Bundle
import android.provider.OpenableColumns
import android.view.Gravity
import android.view.View
import android.view.ViewGroup
import android.widget.Button
import android.widget.FrameLayout
import android.widget.ImageView
import android.widget.LinearLayout
import android.widget.ProgressBar
import android.widget.ScrollView
import android.widget.TextView
import androidx.core.content.pm.ShortcutInfoCompat
import androidx.core.content.pm.ShortcutManagerCompat
import androidx.core.graphics.drawable.IconCompat
import org.json.JSONObject
import java.io.File
import java.io.FileInputStream
import java.nio.ByteBuffer
import java.nio.ByteOrder
import java.nio.channels.FileChannel

class DonLauncherActivity : Activity() {

    companion object {
        const val EXTRA_RESET = "don.reset"
        private const val PREFS = "don_launcher"
        private const val KEY_ISO = "iso_uri"
        private const val KEY_DEFAULTS = "defaults_v1"
        private const val REQ_PICK_ISO = 4101
        private const val REQ_PICK_BIOS = 4102

        /** Serial do disco de referência (SYSTEM.CNF: BOOT2 = cdrom0:\SLPS_256.75;1). */
        const val EXPECTED_SERIAL = "SLPS_256.75"
        /** Serial no formato do ARMSX2 (chave das configurações por jogo). */
        const val GAME_SERIAL = "SLPS-25675"
        const val GAME_TITLE = "Battle Stadium D.O.N"

        /** Mesma pasta de MainActivityRuntime.internalBiosDir no ARMSX2. */
        fun biosDir(context: Context): File =
            File(context.getExternalFilesDir(null) ?: context.dataDir, "bios")

        fun installedBios(context: Context): File? =
            biosDir(context).listFiles()?.sortedBy { it.name.lowercase() }?.firstOrNull { BiosCheck.isPs2Bios(it) }

        /** Preferências do ARMSX2 (MainActivityRuntime.prefs). */
        fun armsx2Prefs(context: Context) = context.getSharedPreferences("ARMSX2", Context.MODE_PRIVATE)
    }

    /**
     * Uma opção de múltipla escolha gravada nas preferências do ARMSX2.
     * [key] null = chave direta; senão é um campo do JSON por jogo (ConfigStore: config.game.<serial>).
     */
    private class Choice(
        val label: String,
        val values: List<Pair<String, Any?>>, // texto mostrado → valor (null = padrão do emulador)
        val read: (Context) -> Any?,
        val write: (Context, Any?) -> Unit,
    )

    private fun gameKey() = "config.game.$GAME_SERIAL"

    private fun gameOverrides(ctx: Context): JSONObject =
        runCatching { JSONObject(armsx2Prefs(ctx).getString(gameKey(), null) ?: "{}") }.getOrElse { JSONObject() }

    private fun gameField(field: String) = { ctx: Context -> gameOverrides(ctx).opt(field) }

    private fun setGameField(field: String) = { ctx: Context, value: Any? ->
        val json = gameOverrides(ctx)
        if (value == null) json.remove(field) else json.put(field, value)
        armsx2Prefs(ctx).edit().putString(gameKey(), json.toString()).commit()
        Unit
    }

    private val choices: List<Choice> by lazy {
        listOf(
            Choice(
                "Renderizador",
                listOf("Vulkan" to "vulkan", "OpenGL" to "opengl", "Automático" to "auto"),
                gameField("renderer"), setGameField("renderer"),
            ),
            Choice(
                "Resolução",
                listOf(
                    "1x nativa (480p)" to 1.0, "2x (~720p)" to 2.0,
                    "3x (~1080p)" to 3.0, "4x (~1440p)" to 4.0,
                ),
                gameField("upscaleFloat"), setGameField("upscaleFloat"),
            ),
            Choice(
                "Proporção",
                listOf("4:3 original" to 1, "16:9 esticado" to 3, "Tela cheia" to 0),
                gameField("aspectRatio"), setGameField("aspectRatio"),
            ),
            Choice(
                "Pular quadros",
                listOf("Desligado" to 0, "1 quadro" to 1, "2 quadros" to 2),
                gameField("frameSkip"), setGameField("frameSkip"),
            ),
            Choice(
                "Mostrar FPS",
                listOf("Não" to false, "Sim" to true),
                gameField("osdShowFps"), setGameField("osdShowFps"),
            ),
            Choice(
                "Botões na tela",
                listOf("PlayStation" to null, "Xbox" to "builtin:don_xbox", "Nintendo" to "builtin:don_nintendo"),
                { ctx -> armsx2Prefs(ctx).getString("skin.active", null) },
                { ctx, v ->
                    armsx2Prefs(ctx).edit().apply {
                        if (v == null) remove("skin.active") else putString("skin.active", v as String)
                    }.commit()
                    Unit
                },
            ),
        )
    }

    private fun indexOf(choice: Choice): Int {
        val cur = choice.read(this)
        val i = choice.values.indexOfFirst { (_, v) ->
            when {
                v == null || cur == null -> v == cur
                v is Number && cur is Number -> v.toDouble() == cur.toDouble()
                else -> v.toString() == cur.toString()
            }
        }
        return if (i >= 0) i else 0
    }

    private lateinit var status: TextView
    private lateinit var isoButton: Button
    private lateinit var biosButton: Button
    private lateinit var playButton: Button
    private lateinit var progress: ProgressBar
    private val choiceButtons = mutableListOf<Pair<Choice, Button>>()

    override fun onCreate(savedInstanceState: Bundle?) {
        super.onCreate(savedInstanceState)
        val prefs = getSharedPreferences(PREFS, Context.MODE_PRIVATE)
        if (intent?.getBooleanExtra(EXTRA_RESET, false) == true) {
            prefs.edit().remove(KEY_ISO).apply()
        }
        applyFirstRunDefaults()
        publishShortcuts()
        val saved = savedIso()
        buildUi(if (saved != null && !canRead(saved)) "Não consegui abrir a ISO salva. Selecione-a novamente." else null)
    }

    /**
     * Padrões desta edição, aplicados uma vez (o jogador pode mudar depois):
     * aviso de software livre desligado (liberado pelos desenvolvedores do ARMSX2) e
     * 2x de resolução interna no lugar do 1x do emulador.
     */
    private fun applyFirstRunDefaults() {
        val mine = getSharedPreferences(PREFS, Context.MODE_PRIVATE)
        if (mine.getBoolean(KEY_DEFAULTS, false)) return
        val ax = armsx2Prefs(this)
        if (!ax.contains("ui.freeSoftwareNotice")) ax.edit().putBoolean("ui.freeSoftwareNotice", false).commit()
        if (gameOverrides(this).opt("upscaleFloat") == null) setGameField("upscaleFloat")(this, 2.0)
        mine.edit().putBoolean(KEY_DEFAULTS, true).apply()
    }

    private fun savedIso(): Uri? =
        getSharedPreferences(PREFS, Context.MODE_PRIVATE).getString(KEY_ISO, null)?.let(Uri::parse)

    // ---------------------------------------------------------------- UI

    private fun styled(button: Button, primary: Boolean = false): Button = button.apply {
        val dp = resources.displayMetrics.density
        setAllCaps(false)
        textSize = if (primary) 22f else 14f
        setTextColor(if (primary) Color.parseColor("#1A0505") else Color.WHITE)
        if (primary) setTypeface(typeface, Typeface.BOLD)
        background = GradientDrawable().apply {
            setCornerRadius(14 * dp)
            if (primary) {
                orientation = GradientDrawable.Orientation.TOP_BOTTOM
                setColors(intArrayOf(Color.parseColor("#F5C45F"), Color.parseColor("#FF9800")))
            } else {
                // Android Legacy: painel azul-marinho com borda ciano (cores do site da marca).
                setColor(Color.parseColor("#D914212C"))
                setStroke((1 * dp).toInt(), Color.parseColor("#8064E4DC"))
            }
        }
        setPadding((14 * dp).toInt(), (if (primary) 14 else 9).let { (it * dp).toInt() }, (14 * dp).toInt(), (if (primary) 14 else 9).let { (it * dp).toInt() })
    }

    private fun buildUi(warning: String?) {
        val dp = resources.displayMetrics.density
        val frame = FrameLayout(this).apply { setBackgroundColor(Color.BLACK) }
        frame.addView(ImageView(this).apply {
            setImageResource(com.armsx2.R.drawable.don_splash)
            scaleType = ImageView.ScaleType.CENTER_CROP
        }, FrameLayout.LayoutParams(-1, -1))

        val panel = LinearLayout(this).apply {
            orientation = LinearLayout.VERTICAL
            setPadding((18 * dp).toInt(), (16 * dp).toInt(), (18 * dp).toInt(), (16 * dp).toInt())
        }
        val scroll = ScrollView(this).apply { isFillViewport = true; addView(panel) }
        val width = (resources.displayMetrics.widthPixels * 0.40f).toInt().coerceAtLeast((300 * dp).toInt())
        frame.addView(scroll, FrameLayout.LayoutParams(width, -1, Gravity.END))

        val gap = { top: Int -> LinearLayout.LayoutParams(-1, -2).apply { topMargin = (top * dp).toInt() } }

        playButton = styled(Button(this).apply {
            text = "▶  JOGAR"
            setOnClickListener { savedIso()?.let(::boot) }
        }, primary = true)
        panel.addView(playButton, gap(0))

        progress = ProgressBar(this).apply { visibility = View.GONE }
        panel.addView(progress, LinearLayout.LayoutParams(-2, -2).apply { gravity = Gravity.CENTER_HORIZONTAL })
        status = TextView(this).apply {
            textSize = 13f
            setTextColor(Color.parseColor("#FFCC80"))
            text = warning ?: ""
        }
        panel.addView(status, gap(4))

        panel.addView(section("Arquivos do seu console"), gap(8))
        isoButton = styled(Button(this).apply { setOnClickListener { pick(REQ_PICK_ISO) } })
        panel.addView(isoButton, gap(6))
        biosButton = styled(Button(this).apply { setOnClickListener { pick(REQ_PICK_BIOS) } })
        panel.addView(biosButton, gap(6))

        panel.addView(section("Gráficos e controles"), gap(14))
        choiceButtons.clear()
        for (choice in choices) {
            val b = styled(Button(this).apply {
                setOnClickListener {
                    choice.write(this@DonLauncherActivity, choice.values[(indexOf(choice) + 1) % choice.values.size].second)
                    refresh()
                }
            })
            choiceButtons += choice to b
            panel.addView(b, gap(6))
        }

        panel.addView(TextView(this).apply {
            text = "Toque numa opção para mudar. Vale a partir do próximo início do jogo.\n\n" +
                "Emulação: ARMSX2 (GPL-3.0), baseado no PCSX2. Projeto não oficial, sem vínculo com os detentores dos direitos."
            textSize = 11f
            setTextColor(Color.parseColor("#A5B5C5"))
        }, gap(14))

        // Assinatura da marca Android Legacy (logo AL + nome + lema).
        val brand = LinearLayout(this).apply {
            orientation = LinearLayout.HORIZONTAL
            setGravity(Gravity.CENTER_VERTICAL)
        }
        brand.addView(ImageView(this).apply {
            setImageResource(com.armsx2.R.drawable.don_al_logo)
        }, LinearLayout.LayoutParams((34 * dp).toInt(), (34 * dp).toInt()))
        brand.addView(TextView(this).apply {
            text = "ANDROID LEGACY PROJECT\nO passado merece um futuro."
            textSize = 11f
            setTypeface(typeface, Typeface.BOLD)
            setTextColor(Color.parseColor("#AD8AFF"))
            setPadding((10 * dp).toInt(), 0, 0, 0)
        })
        panel.addView(brand, gap(10))

        setContentView(frame)
        refresh()
    }

    private fun section(title: String) = TextView(this).apply {
        text = title.uppercase()
        textSize = 12f
        letterSpacing = 0.12f
        setTypeface(typeface, Typeface.BOLD)
        setTextColor(Color.parseColor("#64E4DC"))
    }

    private fun refresh() {
        val iso = savedIso()?.takeIf(::canRead)
        val bios = installedBios(this)
        isoButton.text = if (iso != null) "✓ Jogo: ${displayName(iso)}" else "Selecionar ISO do jogo"
        biosButton.text = if (bios != null) "✓ BIOS: ${bios.name}" else "Selecionar BIOS do seu PS2"
        playButton.isEnabled = iso != null && bios != null
        playButton.alpha = if (playButton.isEnabled) 1f else 0.45f
        if (iso == null || bios == null) {
            if (status.text.isNullOrEmpty()) status.text = "Escolha a ISO e a BIOS para liberar o JOGAR."
        } else if (status.text.startsWith("Escolha")) {
            status.text = ""
        }
        for ((choice, b) in choiceButtons) b.text = "${choice.label}: ${choice.values[indexOf(choice)].first}"
    }

    private fun setBusy(busy: Boolean, message: String) {
        isoButton.isEnabled = !busy
        biosButton.isEnabled = !busy
        playButton.isEnabled = !busy && savedIso() != null && installedBios(this) != null
        progress.visibility = if (busy) View.VISIBLE else View.GONE
        status.text = message
    }

    // ---------------------------------------------------------------- escolha dos arquivos

    private fun pick(request: Int) {
        val i = Intent(Intent.ACTION_OPEN_DOCUMENT).apply {
            addCategory(Intent.CATEGORY_OPENABLE)
            type = "*/*"
            if (request == REQ_PICK_ISO) {
                addFlags(Intent.FLAG_GRANT_READ_URI_PERMISSION or Intent.FLAG_GRANT_PERSISTABLE_URI_PERMISSION)
            }
        }
        startActivityForResult(i, request)
    }

    @Deprecated("Activity result API")
    override fun onActivityResult(requestCode: Int, resultCode: Int, data: Intent?) {
        super.onActivityResult(requestCode, resultCode, data)
        if (resultCode != RESULT_OK) return
        val uri = data?.data ?: return
        when (requestCode) {
            REQ_PICK_ISO -> checkIso(uri)
            REQ_PICK_BIOS -> importBios(uri)
        }
    }

    private fun checkIso(uri: Uri) {
        runCatching { contentResolver.takePersistableUriPermission(uri, Intent.FLAG_GRANT_READ_URI_PERMISSION) }
        setBusy(true, "Verificando o disco…")
        Thread({
            val result = runCatching { DiscCheck.inspect(this, uri) }.getOrElse { DiscCheck.Result.Unknown }
            runOnUiThread {
                if (isFinishing) return@runOnUiThread
                setBusy(false, "")
                when (result) {
                    is DiscCheck.Result.Match -> acceptIso(uri)
                    is DiscCheck.Result.Other -> confirmIso(
                        "Esta imagem parece ser outro jogo (${result.serial}).\n\n" +
                            "Esta edição foi feita para $GAME_TITLE ($EXPECTED_SERIAL). Usar mesmo assim?",
                        uri,
                    )
                    DiscCheck.Result.Unknown -> confirmIso(
                        "Não consegui confirmar o disco (${displayName(uri)}). " +
                            "Isso é normal em CHD/CSO compactados. Usar este arquivo?",
                        uri,
                    )
                }
            }
        }, "don-disc-check").start()
    }

    private fun confirmIso(message: String, uri: Uri) {
        AlertDialog.Builder(this)
            .setTitle(GAME_TITLE)
            .setMessage(message)
            .setPositiveButton("Usar") { _, _ -> acceptIso(uri) }
            .setNegativeButton("Escolher outro") { _, _ -> pick(REQ_PICK_ISO) }
            .show()
    }

    private fun acceptIso(uri: Uri) {
        getSharedPreferences(PREFS, Context.MODE_PRIVATE).edit().putString(KEY_ISO, uri.toString()).apply()
        refresh()
    }

    /** Copia a BIOS escolhida para a pasta interna do ARMSX2 (só se parecer uma BIOS de PS2). */
    private fun importBios(uri: Uri) {
        setBusy(true, "Copiando a BIOS…")
        val name = displayName(uri)
        Thread({
            val ok = runCatching {
                val dir = biosDir(this).apply { mkdirs() }
                val tmp = File(dir, ".import.tmp")
                contentResolver.openInputStream(uri)!!.use { input ->
                    tmp.outputStream().use { input.copyTo(it) }
                }
                if (!BiosCheck.isPs2Bios(tmp)) {
                    tmp.delete()
                    false
                } else {
                    val safe = name.replace(Regex("[^A-Za-z0-9._-]"), "_").ifBlank { "ps2-bios.bin" }
                    val target = File(dir, if (safe.startsWith(".")) "ps2-bios.bin" else safe)
                    target.delete()
                    tmp.renameTo(target)
                }
            }.getOrDefault(false)
            runOnUiThread {
                if (isFinishing) return@runOnUiThread
                if (ok) {
                    setBusy(false, "")
                    refresh()
                } else {
                    setBusy(false, "Esse arquivo não parece uma BIOS de PS2. Use o dump do seu console (arquivo .bin de 4 MB).")
                }
            }
        }, "don-bios-import").start()
    }

    // ---------------------------------------------------------------- boot

    private fun boot(uri: Uri) {
        // Mesmo caminho dos atalhos de jogo do ARMSX2 (HomeShortcuts → Main, extra "path").
        // Com a BIOS na pasta interna e o jogo no intent, o ARMSX2 dispensa o assistente.
        val launch = Intent(this, com.armsx2.Main::class.java).apply {
            action = Intent.ACTION_VIEW
            data = uri
            putExtra("path", uri.toString())
            addFlags(
                Intent.FLAG_GRANT_READ_URI_PERMISSION or
                    Intent.FLAG_ACTIVITY_NEW_TASK or
                    Intent.FLAG_ACTIVITY_CLEAR_TOP,
            )
        }
        startActivity(launch)
        finish()
        overridePendingTransition(0, 0)
    }

    private fun canRead(uri: Uri): Boolean = runCatching {
        contentResolver.openFileDescriptor(uri, "r")?.use { true } ?: false
    }.getOrDefault(false)

    private fun displayName(uri: Uri): String = runCatching {
        contentResolver.query(uri, arrayOf(OpenableColumns.DISPLAY_NAME), null, null, null)?.use { c ->
            if (c.moveToFirst()) c.getString(0) else null
        }
    }.getOrNull() ?: (uri.lastPathSegment ?: "arquivo")

    /** Atalho ao segurar o ícone: abre a tela inicial já pedindo outra ISO. */
    private fun publishShortcuts() {
        runCatching {
            val reset = Intent(this, DonLauncherActivity::class.java).apply {
                action = Intent.ACTION_MAIN
                putExtra(EXTRA_RESET, true)
            }
            val shortcut = ShortcutInfoCompat.Builder(this, "don_change_iso")
                .setShortLabel("Trocar ISO")
                .setLongLabel("Escolher outra cópia do disco")
                .setIcon(IconCompat.createWithResource(this, applicationInfo.icon))
                .setIntent(reset)
                .build()
            ShortcutManagerCompat.setDynamicShortcuts(this, listOf(shortcut))
        }
    }
}

/**
 * Checagem leve de BIOS de PS2: tamanho de ROM (2–16 MB) e a tabela ROMDIR com a entrada
 * "RESET" no início. A palavra final é do ARMSX2 (getBiosInfoFromFd); se ele recusar, o
 * assistente dele aparece para o usuário corrigir.
 */
object BiosCheck {
    fun isPs2Bios(file: File): Boolean {
        if (!file.isFile || file.name.startsWith(".") && file.name != ".import.tmp") return false
        val len = file.length()
        if (len < 2L * 1024 * 1024 || len > 16L * 1024 * 1024) return false
        val head = ByteArray(256 * 1024)
        val n = runCatching {
            file.inputStream().use { input ->
                var total = 0
                while (total < head.size) {
                    val r = input.read(head, total, head.size - total)
                    if (r <= 0) break
                    total += r
                }
                total
            }
        }.getOrDefault(-1)
        if (n <= 0) return false
        val reset = "RESET".toByteArray(Charsets.US_ASCII) + ByteArray(5)
        val romdir = "ROMDIR".toByteArray(Charsets.US_ASCII)
        return indexOf(head, n, reset) >= 0 && indexOf(head, n, romdir) >= 0
    }

    private fun indexOf(data: ByteArray, len: Int, needle: ByteArray): Int {
        outer@ for (i in 0..(len - needle.size)) {
            for (j in needle.indices) if (data[i + j] != needle[j]) continue@outer
            return i
        }
        return -1
    }
}

/**
 * Leitura mínima de ISO9660 só para achar o SYSTEM.CNF e o serial do BOOT2.
 * Suporta imagens de 2048 bytes/setor (.iso) e 2352 (.bin Mode1/Mode2).
 */
object DiscCheck {
    sealed class Result {
        object Match : Result()
        data class Other(val serial: String) : Result()
        object Unknown : Result()
    }

    private val layouts = listOf(2048 to 0, 2352 to 24, 2352 to 16)

    fun inspect(ctx: Context, uri: Uri): Result {
        val pfd = ctx.contentResolver.openFileDescriptor(uri, "r") ?: return Result.Unknown
        pfd.use {
            FileInputStream(it.fileDescriptor).channel.use { ch ->
                for ((size, offset) in layouts) {
                    val cnf = readSystemCnf(ch, size, offset) ?: continue
                    val serial = Regex("""BOOT2\s*=\s*cdrom0:\\?\\?([A-Z]{4}_\d{3}\.\d{2})""", RegexOption.IGNORE_CASE)
                        .find(cnf)?.groupValues?.get(1)?.uppercase() ?: return Result.Unknown
                    return if (serial == DonLauncherActivity.EXPECTED_SERIAL) Result.Match else Result.Other(serial)
                }
            }
        }
        return Result.Unknown
    }

    private fun sector(ch: FileChannel, lba: Long, size: Int, offset: Int, count: Int = 1): ByteArray? {
        val out = ByteArray(2048 * count)
        for (i in 0 until count) {
            val buf = ByteBuffer.allocate(2048)
            var pos = (lba + i) * size + offset
            while (buf.hasRemaining()) {
                val n = ch.read(buf, pos)
                if (n <= 0) return null
                pos += n
            }
            System.arraycopy(buf.array(), 0, out, i * 2048, 2048)
        }
        return out
    }

    private fun readSystemCnf(ch: FileChannel, size: Int, offset: Int): String? {
        val pvd = sector(ch, 16, size, offset) ?: return null
        if (pvd[0].toInt() != 1 || String(pvd, 1, 5, Charsets.US_ASCII) != "CD001") return null
        val le = ByteBuffer.wrap(pvd).order(ByteOrder.LITTLE_ENDIAN)
        val rootLba = le.getInt(156 + 2).toLong() and 0xffffffffL
        val rootLen = le.getInt(156 + 10).toLong() and 0xffffffffL
        val sectors = ((rootLen + 2047) / 2048).toInt().coerceIn(1, 64)
        val dir = sector(ch, rootLba, size, offset, sectors) ?: return null
        val d = ByteBuffer.wrap(dir).order(ByteOrder.LITTLE_ENDIAN)
        var p = 0
        while (p < dir.size) {
            val len = dir[p].toInt() and 0xff
            if (len == 0) { p = (p / 2048 + 1) * 2048; continue }
            if (p + 33 > dir.size) break
            val nameLen = dir[p + 32].toInt() and 0xff
            if (p + 33 + nameLen > dir.size) break
            val name = String(dir, p + 33, nameLen, Charsets.US_ASCII).substringBefore(';')
            if (name.equals("SYSTEM.CNF", ignoreCase = true)) {
                val lba = d.getInt(p + 2).toLong() and 0xffffffffL
                val fileLen = (d.getInt(p + 10).toLong() and 0xffffffffL).coerceAtMost(4096).toInt()
                val data = sector(ch, lba, size, offset, (fileLen + 2047) / 2048) ?: return null
                return String(data, 0, fileLen, Charsets.US_ASCII)
            }
            p += len
        }
        return null
    }
}
