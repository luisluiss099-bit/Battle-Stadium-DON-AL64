// SPDX-License-Identifier: GPL-3.0+
// Battle Stadium D.O.N — launcher dedicada sobre o ARMSX2 (fork GPL-3.0 do PCSX2).
// Esta Activity substitui a tela inicial do emulador: pede a ISO original do usuário
// uma única vez, confere o disco (SLPS-25675) e depois abre o jogo direto.
// Nenhum arquivo do jogo é embutido no APK.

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
import android.widget.Button
import android.widget.LinearLayout
import android.widget.ProgressBar
import android.widget.TextView
import androidx.core.content.pm.ShortcutInfoCompat
import androidx.core.content.pm.ShortcutManagerCompat
import androidx.core.graphics.drawable.IconCompat
import java.io.FileInputStream
import java.nio.ByteBuffer
import java.nio.ByteOrder
import java.nio.channels.FileChannel

class DonLauncherActivity : Activity() {

    companion object {
        const val EXTRA_RESET = "don.reset"
        private const val PREFS = "don_launcher"
        private const val KEY_ISO = "iso_uri"
        private const val REQ_PICK = 4101

        /** Serial do disco de referência (SYSTEM.CNF: BOOT2 = cdrom0:\SLPS_256.75;1). */
        const val EXPECTED_SERIAL = "SLPS_256.75"
        const val GAME_TITLE = "Battle Stadium D.O.N"
    }

    private lateinit var status: TextView
    private lateinit var pick: Button
    private lateinit var progress: ProgressBar

    override fun onCreate(savedInstanceState: Bundle?) {
        super.onCreate(savedInstanceState)
        val prefs = getSharedPreferences(PREFS, Context.MODE_PRIVATE)
        if (intent?.getBooleanExtra(EXTRA_RESET, false) == true) {
            prefs.edit().remove(KEY_ISO).apply()
        }
        publishShortcuts()

        val saved = prefs.getString(KEY_ISO, null)?.let(Uri::parse)
        if (saved != null && canRead(saved)) {
            boot(saved)
            return
        }
        buildUi(if (saved != null) "Não consegui abrir a ISO salva. Selecione-a novamente." else null)
    }

    // ---------------------------------------------------------------- UI

    private fun buildUi(warning: String?) {
        val dp = resources.displayMetrics.density
        val root = LinearLayout(this).apply {
            orientation = LinearLayout.VERTICAL
            setGravity(Gravity.CENTER)
            setPadding((28 * dp).toInt(), (28 * dp).toInt(), (28 * dp).toInt(), (28 * dp).toInt())
            background = GradientDrawable(
                GradientDrawable.Orientation.TL_BR,
                intArrayOf(Color.parseColor("#1A0505"), Color.parseColor("#4A0E0E"), Color.parseColor("#120303")),
            )
        }
        root.addView(TextView(this).apply {
            text = GAME_TITLE
            textSize = 30f
            setTypeface(typeface, Typeface.BOLD)
            setTextColor(Color.parseColor("#FFD54F"))
            gravity = Gravity.CENTER
        })
        root.addView(TextView(this).apply {
            text = "Port Android • PS2 (SLPS-25675)"
            textSize = 14f
            setTextColor(Color.parseColor("#FFCCBC"))
            gravity = Gravity.CENTER
            setPadding(0, (4 * dp).toInt(), 0, (24 * dp).toInt())
        })
        root.addView(TextView(this).apply {
            text = "Selecione a cópia original do seu disco (ISO, BIN, CHD ou CSO).\n\n" +
                "Na primeira vez, o emulador também vai pedir a BIOS extraída do seu próprio PS2. " +
                "Depois disso, o jogo abre direto ao tocar no ícone.\n\n" +
                "Os arquivos ficam só neste aparelho."
            textSize = 15f
            setTextColor(Color.WHITE)
            gravity = Gravity.CENTER
        })
        pick = Button(this).apply {
            text = "Selecionar ISO do jogo"
            setOnClickListener { openPicker() }
        }
        root.addView(pick, LinearLayout.LayoutParams(-1, -2).apply { topMargin = (28 * dp).toInt() })
        progress = ProgressBar(this).apply { visibility = android.view.View.GONE }
        root.addView(progress, LinearLayout.LayoutParams(-2, -2).apply { topMargin = (16 * dp).toInt() })
        status = TextView(this).apply {
            textSize = 14f
            setTextColor(Color.parseColor("#FFAB91"))
            gravity = Gravity.CENTER
            text = warning ?: ""
            setPadding(0, (12 * dp).toInt(), 0, 0)
        }
        root.addView(status)
        root.addView(TextView(this).apply {
            text = "Emulação: ARMSX2 (GPL-3.0), baseado no PCSX2. Projeto não oficial, sem vínculo com os detentores dos direitos."
            textSize = 11f
            setTextColor(Color.parseColor("#BCAAA4"))
            gravity = Gravity.CENTER
            setPadding(0, (32 * dp).toInt(), 0, 0)
        })
        setContentView(root)
    }

    private fun setBusy(busy: Boolean, message: String) {
        pick.isEnabled = !busy
        progress.visibility = if (busy) android.view.View.VISIBLE else android.view.View.GONE
        status.text = message
    }

    // ---------------------------------------------------------------- escolha da ISO

    private fun openPicker() {
        val i = Intent(Intent.ACTION_OPEN_DOCUMENT).apply {
            addCategory(Intent.CATEGORY_OPENABLE)
            type = "*/*"
            addFlags(Intent.FLAG_GRANT_READ_URI_PERMISSION or Intent.FLAG_GRANT_PERSISTABLE_URI_PERMISSION)
        }
        startActivityForResult(i, REQ_PICK)
    }

    @Deprecated("Activity result API")
    override fun onActivityResult(requestCode: Int, resultCode: Int, data: Intent?) {
        super.onActivityResult(requestCode, resultCode, data)
        if (requestCode != REQ_PICK || resultCode != RESULT_OK) return
        val uri = data?.data ?: return
        runCatching { contentResolver.takePersistableUriPermission(uri, Intent.FLAG_GRANT_READ_URI_PERMISSION) }
        setBusy(true, "Verificando o disco…")
        Thread({
            val result = runCatching { DiscCheck.inspect(this, uri) }.getOrElse { DiscCheck.Result.Unknown }
            runOnUiThread {
                if (isFinishing) return@runOnUiThread
                setBusy(false, "")
                when (result) {
                    is DiscCheck.Result.Match -> accept(uri)
                    is DiscCheck.Result.Other -> confirm(
                        "Esta imagem parece ser outro jogo (${result.serial}).\n\n" +
                            "O port foi feito para $GAME_TITLE ($EXPECTED_SERIAL). Usar mesmo assim?",
                        uri,
                    )
                    DiscCheck.Result.Unknown -> confirm(
                        "Não consegui confirmar o disco (${displayName(uri)}). " +
                            "Isso é normal em CHD/CSO compactados. Usar este arquivo?",
                        uri,
                    )
                }
            }
        }, "don-disc-check").start()
    }

    private fun confirm(message: String, uri: Uri) {
        AlertDialog.Builder(this)
            .setTitle(GAME_TITLE)
            .setMessage(message)
            .setPositiveButton("Usar") { _, _ -> accept(uri) }
            .setNegativeButton("Escolher outro") { _, _ -> openPicker() }
            .show()
    }

    private fun accept(uri: Uri) {
        getSharedPreferences(PREFS, Context.MODE_PRIVATE).edit().putString(KEY_ISO, uri.toString()).apply()
        boot(uri)
    }

    // ---------------------------------------------------------------- boot

    private fun boot(uri: Uri) {
        // Mesmo caminho dos atalhos de jogo do ARMSX2 (HomeShortcuts → Main, extra "path"):
        // o emulador espera a configuração inicial (BIOS) terminar e então inicia o disco.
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

    /** Atalho "Trocar ISO" ao segurar o ícone. */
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
